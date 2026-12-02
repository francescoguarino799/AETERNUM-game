#include "sim/policy.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>

#include <nlohmann/json.hpp>

#include "sim/numbers.hpp"
#include "sim/currency.hpp"
#include "sim/date.hpp"
#include "sim/diplomacy.hpp"
#include "sim/military.hpp"

namespace aeternum::sim {

using json = nlohmann::json;

namespace {

int permille(double v) { return scaled_rule_int(v, 1000.0); }

int add_months(int day, int months) {
    const Date d = from_serial(day);
    const int m = d.month - 1 + months;
    return to_serial(Date{d.year + m / 12, m % 12 + 1, std::min(d.day, 28)});
}

std::string name_of(const GameState& s, const std::string& tag) {
    const world::Nation* n = s.campaign.nation(tag);
    return n ? n->name : tag;
}

std::string percent(int permille) {
    std::string out = std::to_string(permille / 10);
    if (permille % 10) out += "," + std::to_string(permille % 10);
    return out + "%";
}

Money in_fee(const PolicyRules& r, int months) { return r.concession_fee_per_year * months / 12; }

const TradePolicy* policy_of(const GameState& s, const std::string& tag) {
    const auto it = s.trade_policies.find(tag);
    return it == s.trade_policies.end() ? nullptr : &it->second;
}

}  // namespace

std::optional<PolicyRules> load_policy_rules(const std::filesystem::path& path, geo::IssueLog& log) {
    try {
        std::ifstream in(path, std::ios::binary);
        if (!in) throw std::runtime_error("file non leggibile");
        const json j = json::parse(in);
        PolicyRules r;
        const json& t = j.at("tariffs");
        r.max_tariff_permille = permille(t.at("max").get<double>());
        r.tariff_levels.clear();
        for (const json& v : t.at("levels")) r.tariff_levels.push_back(permille(v.get<double>()));
        const json& k = j.at("treaties");
        r.reduction_permille = permille(k.at("reduction").get<double>());
        r.treaty_months = k.at("months").get<std::vector<int>>();
        const json& c = j.at("concessions");
        r.concession_months = c.at("months");
        r.concession_months_max = c.at("months_max");
        r.concession_fee_per_year = static_cast<Money>(std::llround(c.at("fee_per_year").get<double>() * 1000.0));
        const json& a = j.at("ai");
        r.ai_low_treasury_months = a.at("low_treasury_months");
        r.ai_high_treasury_months = a.at("high_treasury_months");
        r.ai_revenue_tariff_permille = permille(a.at("revenue_tariff").get<double>());
        r.ai_protective_tariff_permille = permille(a.value("protective_tariff", 0.1));
        r.ai_deficit_ratio_permille = permille(a.value("deficit_ratio", 1.5));
        r.ai_minimum_imports = static_cast<Money>(std::llround(a.value("minimum_imports_dc", 1.0) * 1000.0));
        if (r.ai_protective_tariff_permille > r.max_tariff_permille || r.ai_deficit_ratio_permille < 1000) throw std::runtime_error("ai: protezione non valida");
        if (r.max_tariff_permille < 0 || r.max_tariff_permille > 1000) throw std::runtime_error("tariffs.max tra 0 e 1");
        for (const int v : r.tariff_levels)
            if (v < 0 || v > r.max_tariff_permille) throw std::runtime_error("un livello supera il massimo dei dazi");
        if (r.ai_revenue_tariff_permille > r.max_tariff_permille) throw std::runtime_error("ai.revenue_tariff supera il massimo");
        if (r.reduction_permille < 0 || r.reduction_permille > 1000) throw std::runtime_error("treaties.reduction tra 0 e 1");
        if (r.concession_months <= 0 || r.concession_months > r.concession_months_max || r.treaty_months.empty()) throw std::runtime_error("durate non valide");
        return r;
    } catch (const std::exception& e) {
        log.error("policy.rules", path.generic_string() + ": " + e.what());
        return std::nullopt;
    }
}

const Treaty* trade_treaty(const GameState& s, const std::string& a, const std::string& b) {
    for (const Treaty& t : s.treaties)
        if ((t.type == "trade_exemption" || t.type == "tariff_reduction") && ((t.a == a && t.b == b) || (t.a == b && t.b == a)) && (t.until == 0 || t.until > s.today))
            return &t;
    return nullptr;
}

DutyRates duty_rates(const GameState& s, const PolicyRules& r, const std::string& exporter, const std::string& importer, const std::string& good) {
    DutyRates d;
    if (exporter.empty() || importer.empty() || exporter == importer) return d;  // inside a state: no border
    if (const TradePolicy* p = policy_of(s, exporter)) {
        const auto g = p->goods.find(good);
        d.export_permille = g != p->goods.end() ? g->second.second : p->export_permille;
    }
    if (const TradePolicy* p = policy_of(s, importer)) {
        const auto g = p->goods.find(good);
        d.import_permille = g != p->goods.end() ? g->second.first : p->import_permille;
    }
    if (const Treaty* t = trade_treaty(s, exporter, importer)) {
        if (t->type == "trade_exemption") return {};
        d.export_permille = d.export_permille * (1000 - r.reduction_permille) / 1000;
        d.import_permille = d.import_permille * (1000 - r.reduction_permille) / 1000;
    }
    return d;
}

const Concession* concession_for(const GameState& s, const std::string& market, const std::string& good, const std::string& grantor) {
    for (const auto& [id, c] : s.concessions)
        if (c.status == "active" && c.market == market && c.good == good && c.grantor == grantor && c.until > s.today) return &c;
    return nullptr;
}

ActionResult can_set_tariff(const GameState& s, const PolicyRules& r, const std::string& tag, const std::string& kind, int value, const std::string& good) {
    if (tag.empty() || !s.countries.count(tag)) return {false, "nessuno Stato governato"};
    if (kind != "import" && kind != "export") return {false, "dazio d'importazione o d'esportazione"};
    if (value < 0 || value > r.max_tariff_permille) return {false, "aliquota tra 0 e " + percent(r.max_tariff_permille)};
    const TradePolicy* p = policy_of(s, tag);
    int now = 0;
    if (p) {
        const auto g = good.empty() ? p->goods.end() : p->goods.find(good);
        now = g != p->goods.end() ? (kind == "import" ? g->second.first : g->second.second) : (kind == "import" ? p->import_permille : p->export_permille);
    }
    if (now == value && (good.empty() || (p && p->goods.count(good)))) return {false, "l'aliquota è già " + percent(value)};
    return {true, {}};
}

ActionResult set_tariff(GameState& s, const PolicyRules& r, const std::string& tag, const std::string& kind, int value, const std::string& good, bool record) {
    if (auto c = can_set_tariff(s, r, tag, kind, value, good); !c.ok) return c;
    TradePolicy& p = s.trade_policies[tag];
    if (good.empty()) {
        (kind == "import" ? p.import_permille : p.export_permille) = value;
    } else {
        auto& g = p.goods.try_emplace(good, p.import_permille, p.export_permille).first->second;
        (kind == "import" ? g.first : g.second) = value;
    }
    p.since = s.today;
    if (record)
        s.log.push_back({s.today, "tariff", tag,
                         name_of(s, tag) + ": dazio d'" + (kind == "import" ? "importazione" : "esportazione") + (good.empty() ? "" : " su " + good) + " al " + percent(value)});
    return {true, {}};
}

ActionResult can_grant_concession(const GameState& s, const PolicyRules& r, const std::string& grantor, std::uint64_t merchant, const std::string& market,
                                  const std::string& good, int months) {
    if (grantor.empty() || !s.countries.count(grantor)) return {false, "nessuno Stato governato"};
    const auto m = s.merchants.find(merchant);
    if (m == s.merchants.end() || m->second.status != "active") return {false, "beneficiario inesistente"};
    if (m->second.kind != "company" && m->second.kind != "guild") return {false, "si concede solo a una compagnia o a una gilda"};
    const auto mk = s.markets.find(market);
    if (mk == s.markets.end()) return {false, "mercato sconosciuto"};
    bool held = false;
    for (const std::string& p : mk->second.provinces)
        if (const world::ProvinceState* ps = s.campaign.state(p); ps && ps->owner == grantor) held = true;
    if (!held) return {false, "lo Stato non ha province in questo mercato: non può concedervi nulla"};
    if (!mk->second.goods.count(good)) return {false, "merce sconosciuta"};
    if (months <= 0 || months > r.concession_months_max) return {false, "durata tra 1 e " + std::to_string(r.concession_months_max) + " mesi"};
    if (const Concession* c = concession_for(s, market, good, grantor)) return {false, "c'è già una concessione su questa merce e questo mercato (n. " + std::to_string(c->id) + ")"};
    for (const Treaty& t : s.treaties)
        if (t.type == "embargo" && ((t.a == grantor && t.b == m->second.state) || (t.a == m->second.state && t.b == grantor)))
            return {false, "embargo tra lo Stato e il beneficiario"};
    const Money fee = in_fee(r, months);
    const auto fee_national = convert(s, {fee, ""}, m->second.currency);
    if (!fee_national || m->second.capital < fee_national->value) return {false, "il beneficiario non può pagare il canone di " + format_money(fee) + " d.c."};
    return {true, {}};
}

ActionResult grant_concession(GameState& s, const PolicyRules& r, const std::string& grantor, std::uint64_t merchant, const std::string& market, const std::string& good,
                              int months, std::uint64_t* id, bool record) {
    if (auto c = can_grant_concession(s, r, grantor, merchant, market, good, months); !c.ok) return c;
    Merchant& m = s.merchants.at(merchant);
    CountryEconomy& g = s.countries.at(grantor);
    const Money fee = in_fee(r, months);
    // The fee: from the beneficiary's capital into the grantor's treasury, once.
    m.capital -= convert(s, {fee, ""}, m.currency)->value;
    trace_capital(s, m, "concession_fee_paid", -convert(s, {fee, ""}, m.currency)->value);
    const Money to_treasury = convert(s, {fee, ""}, g.currency)->value;
    g.treasury += to_treasury;
    trace_treasury(s, g, "concession_fee", to_treasury);
    Concession c;
    c.id = s.next_concession_id++;
    c.grantor = grantor;
    c.beneficiary = merchant;
    c.market = market;
    c.good = good;
    c.since = s.today;
    c.until = add_months(s.today, months);
    c.fee = to_treasury;
    if (id) *id = c.id;
    if (record)
        s.log.push_back({s.today, "concession", grantor,
                         name_of(s, grantor) + " concede a " + m.name + " il privilegio di " + good + " nel " + s.markets.at(market).name + " fino al " +
                             format_it(from_serial(c.until))});
    s.concessions[c.id] = std::move(c);
    return {true, {}};
}

ActionResult can_revoke_concession(const GameState& s, const std::string& grantor, std::uint64_t id) {
    const auto it = s.concessions.find(id);
    if (it == s.concessions.end()) return {false, "concessione inesistente"};
    if (it->second.grantor != grantor) return {false, "solo lo Stato che l'ha concessa può revocarla"};
    if (it->second.status != "active") return {false, "la concessione non è più in vigore"};
    return {true, {}};
}

ActionResult revoke_concession(GameState& s, const std::string& grantor, std::uint64_t id, bool record) {
    if (auto c = can_revoke_concession(s, grantor, id); !c.ok) return c;
    Concession& c = s.concessions.at(id);
    c.status = "revoked";  // no refund: the fee paid for the time it held; nothing done is undone
    if (record) s.log.push_back({s.today, "concession_revoked", grantor, name_of(s, grantor) + " revoca la concessione n. " + std::to_string(id)});
    return {true, {}};
}

ActionResult would_accept_trade_treaty(const GameState& s, const PolicyRules& r, const std::string& from, const std::string& to, const std::string& kind) {
    if (at_war(s, from, to)) return {false, "in guerra"};
    if (embargoed(s, from, to)) return {false, "un embargo divide i due Stati"};
    const auto c = s.countries.find(to);
    if (c == s.countries.end()) return {false, "Stato sconosciuto"};
    // The rule: an exemption costs the state its import duties on the partner's goods, so
    // it agrees only when it levies none; a reduction, only when its treasury does not need them.
    const TradePolicy* p = policy_of(s, to);
    const int levies = p ? p->import_permille : 0;
    if (kind == "trade_exemption" && levies > 0) return {false, name_of(s, to) + " riscuote dazi d'importazione del " + percent(levies) + " e non vi rinuncia"};
    const Money income = c->second.last_month.income();
    if (kind == "tariff_reduction" && levies > 0 && income > 0 && treasury_account(s, to) < income * r.ai_low_treasury_months)
        return {false, name_of(s, to) + " ha bisogno delle entrate doganali"};
    return {true, {}};
}

ActionResult can_propose_trade_treaty(const GameState& s, const PolicyRules& r, const std::string& from, const std::string& to, const std::string& kind, int months) {
    if (from.empty() || to.empty() || from == to || !s.countries.count(from) || !s.countries.count(to)) return {false, "serve un altro Stato"};
    if (kind != "trade_exemption" && kind != "tariff_reduction") return {false, "accordo sconosciuto"};
    if (std::find(r.treaty_months.begin(), r.treaty_months.end(), months) == r.treaty_months.end()) return {false, "durata non prevista"};
    if (const Treaty* t = trade_treaty(s, from, to)) return {false, "c'è già un accordo commerciale fino al " + format_it(from_serial(t->until))};
    if (to == s.player) return {false, "lo Stato governato risponde dalla propria scheda"};
    return would_accept_trade_treaty(s, r, from, to, kind);
}

ActionResult propose_trade_treaty(GameState& s, const PolicyRules& r, const std::string& from, const std::string& to, const std::string& kind, int months, bool record) {
    if (auto c = can_propose_trade_treaty(s, r, from, to, kind, months); !c.ok) return c;
    s.treaties.push_back({s.next_treaty_id++, kind, from, to, s.today, add_months(s.today, months)});
    const std::string what = kind == "trade_exemption" ? "un'esenzione dai dazi" : "una riduzione dei dazi";
    if (record) {
        s.log.push_back({s.today, "trade_treaty", from, name_of(s, from) + " e " + name_of(s, to) + " firmano " + what + " per " + std::to_string(months / 12) + " anni"});
        s.diplomatic_history.push_back({s.today, "trade_treaty", from, to, name_of(s, from) + " e " + name_of(s, to) + " firmano " + what});
    }
    return {true, {}};
}

ActionResult can_end_trade_treaty(const GameState& s, const std::string& by, const std::string& other) {
    if (!trade_treaty(s, by, other)) return {false, "nessun accordo commerciale in vigore"};
    return {true, {}};
}

ActionResult end_trade_treaty(GameState& s, const std::string& by, const std::string& other, bool record) {
    if (auto c = can_end_trade_treaty(s, by, other); !c.ok) return c;
    // Ends now; the exchanges already made keep the duties they paid.
    s.treaties.erase(std::remove_if(s.treaties.begin(), s.treaties.end(),
                                    [&](const Treaty& t) {
                                        return (t.type == "trade_exemption" || t.type == "tariff_reduction") && ((t.a == by && t.b == other) || (t.a == other && t.b == by));
                                    }),
                     s.treaties.end());
    if (record) {
        s.log.push_back({s.today, "trade_treaty_ended", by, name_of(s, by) + " pone fine all'accordo commerciale con " + name_of(s, other)});
        s.diplomatic_history.push_back({s.today, "trade_treaty_ended", by, other, name_of(s, by) + " pone fine all'accordo commerciale con " + name_of(s, other)});
    }
    return {true, {}};
}

void policy_month(GameState& s, const PolicyRules& r, const GoodsRules& goods) {
    for (auto& [id, c] : s.concessions)
        if (c.status == "active" && c.until <= s.today) c.status = "expired";
    // Trade treaties at their term: ended, and said so (the diplomacy system does the same
    // when it runs first; either way once).
    for (const Treaty& t : s.treaties)
        if ((t.type == "trade_exemption" || t.type == "tariff_reduction") && t.until != 0 && t.until <= s.today) {
            const std::string text = std::string("scade ") + (t.type == "trade_exemption" ? "l'esenzione dai dazi" : "la riduzione dei dazi") + " tra " + name_of(s, t.a) +
                                     " e " + name_of(s, t.b);
            if (!s.player.empty() && (t.a == s.player || t.b == s.player)) s.log.push_back({s.today, "trade_treaty_expired", s.player, text});
            s.diplomatic_history.push_back({s.today, "trade_treaty_expired", t.a, t.b, text});
        }
    s.treaties.erase(std::remove_if(s.treaties.begin(), s.treaties.end(),
                                    [&](const Treaty& t) { return (t.type == "trade_exemption" || t.type == "tariff_reduction") && t.until != 0 && t.until <= s.today; }),
                     s.treaties.end());
    // The year's trade of each state with other markets, non-essential goods at base prices.
    for (const auto& [pid, pg] : s.province_goods) {
        const world::ProvinceState* ps = s.campaign.state(pid);
        if (!ps || ps->owner.empty()) continue;
        const auto c = s.countries.find(ps->owner);
        if (c == s.countries.end()) continue;
        for (const auto& g : goods.catalog) {
            if (g.essential) continue;
            const auto f = pg.goods.find(g.id);
            if (f == pg.goods.end()) continue;
            c->second.imports_year += value_of(f->second.imported, g.base_price_micro);
            c->second.exports_year += value_of(f->second.exported, g.base_price_micro);
        }
    }
    if (s.date().month != 1) return;
    // In January the AI reviews its duties, by two motives:
    //   revenue:    a duty when the treasury is low, none when it is ample;
    //   protection: a duty when it imported far more than it exported last year (and enough to
    //               matter), none once its exports caught up with its imports;
    // between the thresholds it keeps what it has. Essential goods (bread) are never taxed at
    // the border by it: a duty there would raise a shortage.
    for (auto& [tag, c] : s.countries) {
        const Money imports = c.imports_year, exports = c.exports_year;
        c.imports_year = c.exports_year = 0;
        if (tag == s.player || provinces_held(s, tag) == 0) continue;
        const Money income = c.last_month.income();
        if (income <= 0) continue;
        const Money treasury = treasury_account(s, tag);
        const TradePolicy* p = policy_of(s, tag);
        const int now = p ? p->import_permille : 0;
        int want = now;
        const bool deficit = imports >= r.ai_minimum_imports && imports * 1000 > exports * r.ai_deficit_ratio_permille;
        const bool balanced = imports <= exports;
        if (treasury < income * r.ai_low_treasury_months) want = std::max(r.ai_revenue_tariff_permille, deficit ? r.ai_protective_tariff_permille : 0);
        else if (deficit) want = r.ai_protective_tariff_permille;
        else if (treasury > income * r.ai_high_treasury_months && balanced) want = 0;
        if (want == now) continue;
        (void)set_tariff(s, r, tag, "import", want, {}, false);
        for (const auto& g : goods.catalog)
            if (g.essential && want > 0) (void)set_tariff(s, r, tag, "import", 0, g.id, false);
    }
}

void install_policy(Simulation& simulation, const PolicyRules& rules, const GoodsRules& goods) {
    simulation.add_system("trade_policy", Phase::Monthly, [rules, goods](GameState& st, Rng&) { policy_month(st, rules, goods); });
}

}  // namespace aeternum::sim
