#include "sim/crises.hpp"
#include "sim/chronicle.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <numeric>

#include <nlohmann/json.hpp>

#include "sim/numbers.hpp"
#include "sim/currency.hpp"
#include "sim/diplomacy.hpp"
#include "sim/merchants.hpp"
#include "sim/military.hpp"

namespace aeternum::sim {

using json = nlohmann::json;

namespace {

int permille(double v) { return scaled_rule_int(v, 1000.0); }

std::string name_of(const GameState& s, const std::string& tag) {
    const world::Nation* n = s.campaign.nation(tag);
    return n ? n->name : tag;
}

std::string percent(std::int64_t permille_value) { return std::to_string(permille_value / 10) + "%"; }

Crisis* find_active(GameState& s, const std::string& kind, const std::string& subject) {
    for (auto& [id, c] : s.crises)
        if (c.status == "active" && c.kind == kind && c.subject == subject) return &c;
    return nullptr;
}

Crisis& open(GameState& s, const std::string& kind, const std::string& subject, const std::string& stage, const std::string& cause, std::int64_t measure) {
    Crisis c;
    c.id = s.next_crisis_id++;
    c.kind = kind;
    c.subject = subject;
    c.stage = stage;
    c.cause = cause;
    c.started = s.today;
    c.measure = measure;
    s.log.push_back({s.today, "crisis", subject.rfind("state:", 0) == 0 ? subject.substr(6) : std::string{}, "crisi (" + kind + "): " + cause});
    Crisis& opened = s.crises[c.id] = std::move(c);
    chronicle_crisis(s, opened, false);  // ED-3.7
    return opened;
}

// Follows an active crisis: a month more, its measure, and the end after enough calm months.
void follow(GameState& s, Crisis& c, bool calm, std::int64_t measure, int recovery) {
    ++c.months;
    c.measure = measure;
    c.calm = calm ? c.calm + 1 : 0;
    if (c.calm >= recovery) {
        c.status = "recovered";
        c.ended = s.today;
        chronicle_crisis(s, c, true);  // ED-3.7
    }
}

}  // namespace

std::optional<CrisisRules> load_crisis_rules(const std::filesystem::path& path, geo::IssueLog& log) {
    try {
        std::ifstream in(path, std::ios::binary);
        if (!in) throw std::runtime_error("file non leggibile");
        const json j = json::parse(in);
        CrisisRules r;
        const json& su = j.at("supply");
        r.supply_share_permille = permille(su.at("unmet_share").get<double>());
        r.supply_months = su.at("months");
        r.recovery_months = j.at("recovery_months");
        const json& t = j.at("commercial");
        r.trade_window_months = t.at("window_months");
        r.trade_drop_permille = permille(t.at("drop").get<double>());
        r.trade_recover_permille = permille(t.at("recover").get<double>());
        r.trade_minimum = static_cast<Money>(std::llround(t.at("minimum_dc").get<double>() * 1000.0));
        const json& m = j.at("monetary");
        r.monetary_credibility = permille(m.at("credibility_below").get<double>());
        r.monetary_price_level = permille(m.at("price_level_above").get<double>());
        r.monetary_recover_credibility = permille(m.at("recover_credibility").get<double>());
        r.monetary_recover_price_level = permille(m.at("recover_price_level").get<double>());
        if (r.supply_months <= 0 || r.recovery_months <= 0 || r.trade_window_months < 2) throw std::runtime_error("mesi non validi");
        if (r.trade_drop_permille <= 0 || r.trade_drop_permille >= 1000 || r.trade_recover_permille <= 1000 - r.trade_drop_permille)
            throw std::runtime_error("commercial: recover deve superare 1 - drop");
        if (r.monetary_recover_credibility <= r.monetary_credibility || r.monetary_recover_price_level >= r.monetary_price_level)
            throw std::runtime_error("monetary: le soglie di recupero devono stare dentro quelle di crisi");
        return r;
    } catch (const std::exception& e) {
        log.error("crises.rules", path.generic_string() + ": " + e.what());
        return std::nullopt;
    }
}

const Crisis* active_crisis(const GameState& s, const std::string& kind, const std::string& subject) {
    for (const auto& [id, c] : s.crises)
        if (c.status == "active" && c.kind == kind && c.subject == subject) return &c;
    return nullptr;
}

void crises_month(GameState& s, const CrisisRules& r, const GoodsRules& goods) {
    // What each state's people lack of the essential goods, and its trade with other markets,
    // by value at base prices (the same yardstick for every state and every month).
    struct Measures {
        Money essential = 0, lacking = 0, trade = 0;
        std::map<std::string, Money> lacking_by_good;
    };
    std::map<std::string, Measures> by_state;
    for (const auto& [pid, pg] : s.province_goods) {
        const world::ProvinceState* ps = s.campaign.state(pid);
        if (!ps || ps->owner.empty() || !s.countries.count(ps->owner)) continue;
        Measures& m = by_state[ps->owner];
        for (const auto& g : goods.catalog) {
            const auto f = pg.goods.find(g.id);
            if (f == pg.goods.end()) continue;
            m.trade += value_of(f->second.imported + f->second.exported, g.base_price_micro);
            if (!g.essential) continue;
            const Quantity people = demand_of(s, goods, g, pid);
            const Quantity lack = std::max<Quantity>(0, people - (f->second.consumed - f->second.requisitioned));
            m.essential += value_of(people, g.base_price_micro);
            m.lacking += value_of(lack, g.base_price_micro);
            m.lacking_by_good[g.name] += value_of(lack, g.base_price_micro);
        }
    }

    for (auto& [tag, m] : by_state) {
        CrisisWatch& w = s.crisis_watch[tag];
        const std::string subject = party_state(tag);
        // Supply.
        const std::int64_t share = m.essential > 0 ? m.lacking * 1000 / m.essential : 0;
        w.supply_months = share >= r.supply_share_permille ? w.supply_months + 1 : 0;
        if (Crisis* c = find_active(s, "supply", subject)) {
            follow(s, *c, share < r.supply_share_permille, share, r.recovery_months);
        } else if (w.supply_months >= r.supply_months) {
            std::string what;
            for (const auto& [good, v] : m.lacking_by_good)
                if (v > 0) what += (what.empty() ? "" : ", ") + good;
            open(s, "supply", subject, "active",
                 name_of(s, tag) + ": manca " + percent(share) + " dei beni essenziali (" + what + ") da " + std::to_string(w.supply_months) +
                     " mesi; le entrate delle province colpite scendono",
                 share);
        }
        // Commercial: against the mean of the previous months.
        const Money mean = w.trade.empty() ? 0 : std::accumulate(w.trade.begin(), w.trade.end(), Money{0}) / static_cast<Money>(w.trade.size());
        if (Crisis* c = find_active(s, "commercial", subject)) {
            // c->baseline: the mean when it began.
            follow(s, *c, m.trade * 1000 >= c->baseline * r.trade_recover_permille, m.trade, r.recovery_months);
        } else if (static_cast<int>(w.trade.size()) >= r.trade_window_months / 2 && mean >= r.trade_minimum &&
                   m.trade * 1000 < mean * (1000 - r.trade_drop_permille)) {
            // Only with a cause the systems know.
            std::vector<std::string> causes;
            for (const std::string& e : enemies_of(s, tag)) causes.push_back("guerra con " + name_of(s, e));
            for (const std::string& e : embargoes_by(s, tag)) causes.push_back("embargo contro " + name_of(s, e));
            for (const std::string& e : embargoes_against(s, tag)) causes.push_back("embargo di " + name_of(s, e));
            for (const auto& [zone, by] : s.naval_blockades)
                if (by != tag && at_war(s, by, tag)) causes.push_back("blocco navale di " + name_of(s, by));
            for (const auto& [other, p] : s.trade_policies)
                if (p.since > s.today - 62 && (p.import_permille > 0 || p.export_permille > 0))
                    causes.push_back(other == tag ? "nuovi dazi propri" : "nuovi dazi di " + name_of(s, other));
            if (!causes.empty()) {
                std::string why;
                for (std::size_t i = 0; i < causes.size() && i < 4; ++i) why += (i ? ", " : "") + causes[i];
                Crisis& opened = open(s, "commercial", subject, "active",
                                 name_of(s, tag) + ": commercio con altri mercati sceso a " + percent(m.trade * 1000 / std::max<Money>(1, mean)) +
                                     " della media dell'anno; cause: " + why,
                                 m.trade);
                opened.baseline = mean;
            }
        }
        w.trade.push_back(m.trade);
        if (static_cast<int>(w.trade.size()) > r.trade_window_months) w.trade.erase(w.trade.begin());
    }

    // Financial: every merchant that owes.
    for (const auto& [id, mer] : s.merchants) {
        const std::string subject = party_merchant(id);
        bool late = false, insolvent = mer.credit_until != 0 && mer.credit_until > s.today;  // 0: never banned
        Money arrears = 0;
        for (const auto& [lid, l] : s.finance_loans) {
            if (l.borrower != subject) continue;
            if (l.status == "active" && l.missed > 0) {
                late = true;
                arrears += convert(s, {l.arrears_interest + l.arrears_principal, l.currency}, "")->value;
            }
        }
        const std::string stage = insolvent ? "insolvent" : (late ? "late" : "");
        if (Crisis* c = find_active(s, "financial", subject)) {
            if (!stage.empty() && stage != c->stage) c->stage = stage;
            follow(s, *c, stage.empty(), arrears, r.recovery_months);
        } else if (!stage.empty()) {
            open(s, "financial", subject, stage,
                 mer.name + (insolvent ? ": insolvente, nessun prestito fino al " + format_it(from_serial(mer.credit_until))
                                       : ": rate non pagate, arretrati " + format_money(arrears) + " d.c."),
                 arrears);
        }
    }

    // Monetary: every currency.
    for (const auto& [id, cur] : s.currencies) {
        const bool bad = cur.credibility <= r.monetary_credibility || cur.price_level >= r.monetary_price_level;
        const bool calm = cur.credibility >= r.monetary_recover_credibility && cur.price_level <= r.monetary_recover_price_level;
        if (Crisis* c = find_active(s, "monetary", id)) {
            follow(s, *c, calm, cur.price_level, r.recovery_months);
        } else if (bad) {
            const auto ce = s.countries.find(cur.issuer);
            std::string why = "credibilità " + percent(cur.credibility) + ", livello dei prezzi " + std::to_string(cur.price_level) + "‰";
            if (ce != s.countries.end()) {
                if (!ce->second.credit_open(s.today)) why += "; bancarotta: credito chiuso";
                if (ce->second.debt() > 0) why += "; debito " + format_money(to_account(s, cur.issuer, ce->second.debt())) + " d.c.";
                if (ce->second.stability < 0) why += "; stabilità negativa";
            }
            open(s, "monetary", id, "active", cur.name + " di " + name_of(s, cur.issuer) + ": " + why, cur.price_level);
        }
    }
}

void install_crises(Simulation& simulation, const CrisisRules& rules, const GoodsRules& goods) {
    simulation.add_system("crises", Phase::Monthly, [rules, goods](GameState& st, Rng&) { crises_month(st, rules, goods); });
}

}  // namespace aeternum::sim
