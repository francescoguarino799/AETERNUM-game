#include "game/trade_policy_card.hpp"

#include <algorithm>
#include <map>

#include "sim/currency.hpp"
#include "sim/diplomacy.hpp"

namespace aeternum::game {

namespace {

std::string percent(int permille) {
    std::string out = std::to_string(permille / 10);
    if (permille % 10) out += "," + std::to_string(permille % 10);
    return out + "%";
}

std::string name_of(const sim::GameState& s, const std::string& tag) {
    const world::Nation* n = s.campaign.nation(tag);
    return n ? n->name : tag;
}

std::string good_name(const sim::GoodsRules* goods, const std::string& id) {
    const sim::GoodsRules::Good* g = goods ? goods->good(id) : nullptr;
    return g ? g->name : id;
}

}  // namespace

bool has_trade_policy_tab(const StateCard& card, const sim::GameState& s) { return card.is_state && s.countries.count(card.tag) > 0; }

void add_trade_policy_tab(StateCard& card, const sim::GameState& s, const sim::PolicyRules& r, const sim::GoodsRules* goods, const std::string& player,
                          const std::string& province) {
    if (!has_trade_policy_tab(card, s)) return;
    const sim::CountryEconomy& c = s.countries.at(card.tag);
    CardTab tab{"Commercio", {}, {}};
    const bool mine = !player.empty() && player == card.tag;
    const bool other = !player.empty() && player != card.tag && s.countries.count(player);

    // The duties and what they collected.
    const auto policy = s.trade_policies.find(card.tag);
    const int import_rate = policy == s.trade_policies.end() ? 0 : policy->second.import_permille;
    const int export_rate = policy == s.trade_policies.end() ? 0 : policy->second.export_permille;
    CardSection duties{"Dazi", {}};
    duties.rows.push_back({"Importazione", percent(import_rate),
                           "i mercanti pagano " + percent(import_rate) + " del valore d'arrivo sulle merci che entrano da altri Stati", false});
    duties.rows.push_back({"Esportazione", percent(export_rate),
                           "i mercanti pagano " + percent(export_rate) + " del valore alla partenza sulle merci che escono verso altri Stati", false});
    if (policy != s.trade_policies.end())
        for (const auto& [g, rate] : policy->second.goods)
            duties.rows.push_back({good_name(goods, g), "importazione " + percent(rate.first) + ", esportazione " + percent(rate.second), "aliquota propria della merce", false});
    duties.rows.push_back({"Entrate doganali del mese", sim::format_national(s, card.tag, c.customs),
                           "su merci per " + sim::format_money(c.customs_base) + " d.c. (ducati di conto)", false});
    duties.rows.push_back({"Regola", "solo sul commercio dei mercanti tra Stati diversi",
                           "gli scambi tra province dello stesso mercato li pagano i tesori stessi: nessun dazio; nemmeno tra province dello stesso Stato", false});
    tab.sections.push_back(std::move(duties));

    // Main goods in and out last month, by value at their base price.
    if (goods) {
        std::map<std::string, std::pair<sim::Quantity, sim::Quantity>> moved;  // good -> imported, exported
        for (const auto& [pid, pg] : s.province_goods) {
            const world::ProvinceState* ps = s.campaign.state(pid);
            if (!ps || ps->owner != card.tag) continue;
            for (const auto& [g, f] : pg.goods) {
                moved[g].first += f.imported;
                moved[g].second += f.exported;
            }
        }
        std::vector<std::pair<sim::Money, std::string>> in, out;
        for (const auto& [g, q] : moved) {
            const sim::GoodsRules::Good* gd = goods->good(g);
            if (!gd) continue;
            if (q.first > 0) in.push_back({sim::value_of(q.first, gd->base_price_micro), g});
            if (q.second > 0) out.push_back({sim::value_of(q.second, gd->base_price_micro), g});
        }
        std::sort(in.rbegin(), in.rend());
        std::sort(out.rbegin(), out.rend());
        CardSection trade{"Merci del mese", {}};
        for (std::size_t i = 0; i < std::min<std::size_t>(3, in.size()); ++i)
            trade.rows.push_back({"Importa", good_name(goods, in[i].second) + ": " + sim::format_quantity(moved[in[i].second].first) + " " +
                                                 goods->good(in[i].second)->unit_plural,
                                  "da altri mercati, valore " + sim::format_money(in[i].first) + " d.c. ai prezzi base", false});
        for (std::size_t i = 0; i < std::min<std::size_t>(3, out.size()); ++i)
            trade.rows.push_back({"Esporta", good_name(goods, out[i].second) + ": " + sim::format_quantity(moved[out[i].second].second) + " " +
                                                 goods->good(out[i].second)->unit_plural,
                                  "verso altri mercati, valore " + sim::format_money(out[i].first) + " d.c. ai prezzi base", false});
        if (trade.rows.empty()) trade.rows.push_back({"Scambi", "nessuna merce con altri mercati il mese scorso", "", true});
        tab.sections.push_back(std::move(trade));
    }

    // Treaties, concessions, embargoes.
    CardSection ties{"Accordi, concessioni, embarghi", {}};
    for (const sim::Treaty& t : s.treaties) {
        if ((t.type != "trade_exemption" && t.type != "tariff_reduction") || (t.a != card.tag && t.b != card.tag)) continue;
        if (t.until != 0 && t.until <= s.today) continue;
        const std::string partner = t.a == card.tag ? t.b : t.a;
        ties.rows.push_back({t.type == "trade_exemption" ? "Esenzione dai dazi" : "Riduzione dei dazi", name_of(s, partner),
                             (t.type == "trade_exemption" ? std::string("nessun dazio tra i due Stati")
                                                          : "dazi ridotti del " + percent(r.reduction_permille) + " tra i due Stati") +
                                 ", fino al " + sim::format_it(sim::from_serial(t.until)),
                             false});
    }
    for (const auto& [id, k] : s.concessions) {
        if (k.status != "active") continue;
        const auto m = s.merchants.find(k.beneficiary);
        const bool received = m != s.merchants.end() && m->second.state == card.tag;
        if (k.grantor != card.tag && !received) continue;
        ties.rows.push_back({k.grantor == card.tag ? "Concessione n. " + std::to_string(id) : "Concessione ricevuta n. " + std::to_string(id),
                             good_name(goods, k.good) + " nel " + (s.markets.count(k.market) ? s.markets.at(k.market).name : k.market),
                             (m != s.merchants.end() ? m->second.name : std::string("?")) + ": solo lui commercia questa merce con le province di " + name_of(s, k.grantor) +
                                 " di quel mercato, senza i suoi dazi; fino al " + sim::format_it(sim::from_serial(k.until)),
                             false});
        if (mine && k.grantor == card.tag)
            tab.actions.push_back({"revoke_concession:" + std::to_string(id), "Revoca la concessione n. " + std::to_string(id) + " (nessun rimborso del canone)", true, ""});
    }
    for (const std::string& t : sim::embargoes_by(s, card.tag)) ties.rows.push_back({"Embargo proclamato contro", name_of(s, t), "", false});
    for (const std::string& t : sim::embargoes_against(s, card.tag)) ties.rows.push_back({"Embargo subito da", name_of(s, t), "", false});
    if (ties.rows.empty()) ties.rows.push_back({"Accordi", "nessun accordo commerciale, concessione o embargo", "", true});
    tab.sections.push_back(std::move(ties));

    if (mine) {
        for (const int level : r.tariff_levels) {
            for (const char* kind : {"import", "export"}) {
                const auto check = sim::can_set_tariff(s, r, card.tag, kind, level);
                const std::string what = std::string(kind) == "import" ? "d'importazione" : "d'esportazione";
                tab.actions.push_back({"tariff:" + std::string(kind) + ":" + std::to_string(level), "Dazio " + what + " al " + percent(level), check.ok, check.reason});
            }
        }
        // A concession to one of our companies or guilds on the goods of the selected province's market.
        const auto pg = province.empty() ? s.province_goods.end() : s.province_goods.find(province);
        const sim::Merchant* holder = nullptr;
        for (const auto& [id, m] : s.merchants)
            if (m.state == card.tag && m.status == "active" && (m.kind == "company" || m.kind == "guild") && (!holder || m.capital > holder->capital)) holder = &m;
        if (pg != s.province_goods.end() && goods) {
            int offered = 0;
            for (const auto& g : goods->catalog) {
                const auto f = pg->second.goods.find(g.id);
                if (f == pg->second.goods.end() || (f->second.produced == 0 && f->second.imported == 0) || offered >= 3) continue;
                ++offered;
                const std::string label = "Concessione su " + g.name + " nel " + (s.markets.count(pg->second.market) ? s.markets.at(pg->second.market).name : "") + ", " +
                                          std::to_string(r.concession_months / 12) + " anni, canone " +
                                          sim::format_money(r.concession_fee_per_year * r.concession_months / 12) + " d.c.";
                if (!holder) {
                    tab.actions.push_back({"concession::" + g.id, label, false, "nessuna compagnia o gilda del nostro Stato"});
                    continue;
                }
                const auto check = sim::can_grant_concession(s, r, card.tag, holder->id, pg->second.market, g.id, r.concession_months);
                tab.actions.push_back({"concession:" + std::to_string(holder->id) + ":" + pg->second.market + ":" + g.id, label + " a " + holder->name, check.ok, check.reason});
            }
        }
    }
    if (other) {
        if (sim::trade_treaty(s, player, card.tag)) {
            const auto e = sim::can_end_trade_treaty(s, player, card.tag);
            tab.actions.push_back({"end_trade_treaty:" + card.tag, "Poni fine all'accordo commerciale", e.ok, e.reason});
        } else {
            for (const char* kind : {"trade_exemption", "tariff_reduction"})
                for (const int months : r.treaty_months) {
                    const auto check = sim::can_propose_trade_treaty(s, r, player, card.tag, kind, months);
                    const std::string what = std::string(kind) == "trade_exemption" ? "Proponi l'esenzione dai dazi" : "Proponi la riduzione dei dazi";
                    tab.actions.push_back({"trade_treaty:" + std::string(kind) + ":" + std::to_string(months) + ":" + card.tag, what + ", " + std::to_string(months / 12) + " anni",
                                           check.ok, check.reason});
                }
        }
    }
    card.tabs.push_back(std::move(tab));
}

sim::ActionResult run_trade_policy_action(sim::GameState& s, const sim::PolicyRules& r, const std::string& player, const std::string& id, bool& handled) {
    handled = true;
    const auto parts = [&](std::size_t from) {
        std::vector<std::string> out;
        std::size_t at = from;
        while (true) {
            const std::size_t colon = id.find(':', at);
            out.push_back(id.substr(at, colon == std::string::npos ? std::string::npos : colon - at));
            if (colon == std::string::npos) break;
            at = colon + 1;
        }
        return out;
    };
    if (id.rfind("tariff:", 0) == 0) {
        const auto p = parts(7);
        if (p.size() != 2) return {false, "azione non valida"};
        return sim::set_tariff(s, r, player, p[0], std::stoi(p[1]));
    }
    if (id.rfind("concession:", 0) == 0) {
        const auto p = parts(11);
        if (p.size() != 3 || p[0].empty()) return {false, "nessuna compagnia o gilda del nostro Stato"};
        return sim::grant_concession(s, r, player, std::stoull(p[0]), p[1], p[2], r.concession_months);
    }
    if (id.rfind("revoke_concession:", 0) == 0) return sim::revoke_concession(s, player, std::stoull(id.substr(18)));
    if (id.rfind("trade_treaty:", 0) == 0) {
        const auto p = parts(13);
        if (p.size() != 3) return {false, "azione non valida"};
        return sim::propose_trade_treaty(s, r, player, p[2], p[0], std::stoi(p[1]));
    }
    if (id.rfind("end_trade_treaty:", 0) == 0) return sim::end_trade_treaty(s, player, id.substr(17));
    handled = false;
    return {false, {}};
}

}  // namespace aeternum::game
