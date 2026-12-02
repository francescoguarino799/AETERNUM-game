#include "sim/world_activity.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <nlohmann/json.hpp>
#include <unordered_map>

#include "sim/currency.hpp"
#include "sim/economy.hpp"
#include "sim/goods.hpp"
#include "sim/military.hpp"
#include "sim/war_stats.hpp"

namespace aeternum::sim {

namespace {

using json = nlohmann::json;

std::int64_t all_treasuries(const GameState& s) {
    std::int64_t sum = 0;
    for (const auto& [tag, c] : s.countries) sum += treasury_account(s, tag);
    return sum;
}

std::int64_t all_men(const GameState& s) {
    std::int64_t men = 0;
    for (const auto& [id, a] : s.armies) men += a.men();
    return men;
}

std::string hex64(std::uint64_t v) {
    char text[17];
    std::snprintf(text, sizeof text, "%016llx", static_cast<unsigned long long>(v));
    return text;
}

// A sum in a currency, in thousandths of a ducato di conto; 0 when it cannot be converted (never invented).
std::int64_t in_dc(const GameState& s, Money value, const std::string& currency) {
    if (value == 0) return 0;
    const auto a = convert(s, Amount{value, currency}, "");
    return a ? a->value : 0;
}

std::string iso_or_empty(int serial) { return serial == 0 ? std::string{} : format_iso(from_serial(serial)); }

json as_json(const std::map<std::string, std::int64_t>& counters) {
    json out = json::object();
    for (const auto& [k, v] : counters)
        if (v != 0) out[k] = v;
    return out;
}

}  // namespace

const char* WorldActivity::category_of_log_kind(const std::string& kind) {
    // The other side of something already told: the same fact must not count twice.
    static const std::unordered_map<std::string, const char*> table{
        {"battle_lost", "mirror"}, {"war_declared_on", "mirror"}, {"province_occupied", "mirror"}, {"capital_occupied", "mirror"}, {"siege_against", "mirror"},
        {"succession", "political"}, {"succession_crisis", "political"}, {"election", "political"}, {"reign_end", "political"}, {"regency", "political"}, {"regency_over", "political"},
        {"abdication", "political"}, {"throne_contested", "political"}, {"contest_ended", "political"}, {"crown_union", "political"}, {"crown_returns", "political"},
        {"union_follows", "political"}, {"crown_captured", "political"}, {"crown_escaped", "political"}, {"crown_died", "political"}, {"prisoner_freed", "political"},
        {"revolution", "political"}, {"coup", "political"}, {"regime_change", "political"}, {"political_crisis", "political"}, {"heir_born", "political"}, {"heir_died", "political"}, {"court_event", "political"},
        {"battle_started", "military"}, {"battle_won", "military"}, {"army_destroyed", "military"}, {"siege_started", "military"}, {"siege_won", "military"}, {"siege_lifted", "military"},
        {"recruit_done", "military"}, {"scorched", "military"}, {"army_arrived", "military"},
        {"occupied", "territorial"}, {"liberated", "territorial"},
        {"war_declared", "diplomatic"}, {"alliance", "diplomatic"}, {"alliance_broken", "diplomatic"}, {"ally_joins", "diplomatic"}, {"ally_peace", "diplomatic"}, {"pact", "diplomatic"},
        {"marriage", "diplomatic"}, {"treaty", "diplomatic"}, {"peace", "diplomatic"},
        {"dividend", "economic"}, {"crisis", "economic"}, {"bankruptcy", "economic"},
    };
    const auto it = table.find(kind);
    return it == table.end() ? "" : it->second;
}

std::string WorldActivity::world_line(const GameState& s) {
    int with_land = 0, wars = 0, alliances = 0;
    std::map<std::string, int> held;
    for (const auto& [id, p] : s.campaign.provinces)
        if (!p.owner.empty()) ++held[p.owner];
    with_land = static_cast<int>(held.size());
    std::map<std::string, int> relations;
    for (const world::Relation& r : s.campaign.relations) {
        ++relations[r.type];
        wars += r.type == "war" ? 1 : 0;
        alliances += r.type == "alliance" ? 1 : 0;
    }
    std::int64_t development = 0;
    for (const auto& [id, p] : s.provinces) development += p.development;
    int largest = 0;
    for (const auto& [tag, n] : held) largest = std::max(largest, n);
    int controlled_by_others = 0;
    for (const auto& [id, p] : s.campaign.provinces) controlled_by_others += !p.controller.empty() && p.controller != p.owner ? 1 : 0;
    json j{{"date", format_iso(s.date())}, {"states_with_land", with_land}, {"largest_state_provinces", largest}, {"wars", wars}, {"alliances", alliances}, {"relations", relations},
           {"development", development}, {"men", all_men(s)}, {"armies", s.armies.size()}, {"treasuries_dc", all_treasuries(s)}, {"occupied", controlled_by_others}, {"log", s.log.size()}, {"characters", s.characters.size()},
           {"contracts", s.contracts.size()}, {"merchants", s.merchants.size()}};
    std::int64_t debt = 0;  // phase 1.4: the bankers' loans of all the states, d.c.
    for (const auto& [tag, c] : s.countries) debt += to_account(s, tag, c.debt());
    j["debt_dc"] = debt;
    return j.dump();
}

WorldActivity::WorldActivity(const GameState& s, Sink sink, Checksum checksum, const MilitaryRules* rules) : sink_(std::move(sink)), checksum_(std::move(checksum)), rules_(rules) { take_baseline(s); }

void WorldActivity::take_baseline(const GameState& s) {
    last_month_ = s.months_run;
    year_ = s.date().year;
    log_seen_ = s.log.size();
    owner_controller_.clear();
    held_.clear();
    for (const auto& [id, p] : s.campaign.provinces) {
        owner_controller_.emplace_back(p.owner, p.controller);
        if (!p.owner.empty()) ++held_[p.owner];
    }
    development_.clear();
    for (const auto& [id, p] : s.provinces) development_.push_back(p.development);
    bonds_.clear();
    for (const world::Relation& r : s.campaign.relations) bonds_.emplace(r.type, r.a, r.b);
    unions_.clear();
    for (const CrownUnion& u : s.crown_unions) unions_.emplace(u.junior, u.senior);
    regimes_.clear();
    for (const auto& [tag, p] : s.polities) regimes_[tag] = p.regime;
    rulers_.clear();
    for (const auto& [tag, c] : s.courts) rulers_[tag] = c.ruler;
    capitals_.clear();
    for (const world::Nation& n : s.campaign.nations) capitals_[n.tag] = n.capital;
    bankruptcies_.clear();
    for (const auto& [tag, c] : s.countries) bankruptcies_[tag] = c.bankruptcies;
    army_at_.clear();
    for (const auto& [id, a] : s.armies) army_at_[id] = a.province;
    ai_seen_ = s.ai_diagnostics;
    ai_total_seen_ = 0;
    for (const auto& [key, value] : s.ai_diagnostics) ai_total_seen_ += value;
    next_treaty_ = s.next_treaty_id;
    next_battle_ = s.next_battle_id;
    next_regiment_ = s.next_regiment_id;
    next_army_ = s.next_army_id;
    next_crisis_ = s.next_crisis_id;
    next_contract_ = s.next_contract_id;
    battle_ = supply_ = cold_ = heat_ = 0;
    for (const auto& [tag, l] : s.losses_by_cause) {
        battle_ += l.battle;
        supply_ += l.supply;
        cold_ += l.cold;
        heat_ += l.heat;
    }
    treasuries_ = all_treasuries(s);
    ceded_ = s.ceded_from.size();
    // Phase 1.4: what is open when the record begins. A reign that began before the run has no known start.
    reigns_.clear();
    heirs_.clear();
    claimants_.clear();
    for (const auto& [tag, c] : s.courts) {
        if (c.ruler != 0) reigns_[tag] = {c.ruler, c.reign_start != 0 ? c.reign_start : s.today, c.reign_start == 0};
        heirs_[tag] = c.heir;
    }
    for (const auto& [tag, x] : s.contests) claimants_[tag] = x.claimant;
    sieges_.clear();
    war_records_.clear();
    for (const WarRecord& w : s.war_records) war_records_[w.a + "|" + w.b] = w;
    wars_written_.clear();
    logistics_.clear();
    fatigue_max_ = 0;
}

void WorldActivity::event(const GameState& s, const std::string& kind, const std::string& fields) {
    sink_(Channel::Events, "{\"date\":\"" + format_iso(s.date()) + "\",\"kind\":\"" + kind + "\"," + fields + "}");
}

void WorldActivity::compare_month(const GameState& s, bool accounts_closed) {
    const auto quoted = [](const std::string& text) { return json(text).dump(); };
    // The log: it has no limit, and only the kind is read, never its words.
    for (; log_seen_ < s.log.size(); ++log_seen_) {
        const std::string& kind = s.log[log_seen_].kind;
        const std::string category = category_of_log_kind(kind);
        if (category == "political") ++political_[kind];
        else if (category == "military") ++military_[kind];
        else if (category == "economic") ++economic_[kind];
        else if (category == "territorial") ++territorial_[kind];
        else if (category == "diplomatic") ++diplomatic_[kind];
        else if (category.empty()) ++other_kinds_[kind];
    }
    // Land.
    std::size_t i = 0;
    std::map<std::string, int> held;
    for (const auto& [id, p] : s.campaign.provinces) {
        auto& [owner, controller] = owner_controller_[i++];
        if (!p.owner.empty()) ++held[p.owner];
        if (p.owner != owner) {
            ++territorial_["owner_changes"];
            event(s, "province_owner", "\"province\":" + quoted(id) + ",\"from\":" + quoted(owner) + ",\"to\":" + quoted(p.owner));
            owner = p.owner;
        }
        if (p.controller != controller) {
            ++territorial_["controller_changes"];
            controller = p.controller;
        }
    }
    for (const auto& [tag, n] : held)
        if (!held_.count(tag)) {
            ++territorial_["states_new"];
            event(s, "state_new", "\"tag\":" + quoted(tag));
        }
    for (const auto& [tag, n] : held_)
        if (!held.count(tag)) {
            ++territorial_["states_gone"];
            event(s, "state_gone", "\"tag\":" + quoted(tag));
        }
    held_ = std::move(held);
    if (s.ceded_from.size() != ceded_) {
        territorial_["cessions_recorded"] += static_cast<std::int64_t>(s.ceded_from.size()) - static_cast<std::int64_t>(ceded_);
        ceded_ = s.ceded_from.size();
    }
    // Bonds between states: wars are military, the rest diplomatic; the subordinate ones that end are a political fact too.
    std::set<Bond> bonds;
    for (const world::Relation& r : s.campaign.relations) bonds.emplace(r.type, r.a, r.b);
    for (const Bond& b : bonds)
        if (!bonds_.count(b)) {
            const auto& [type, a, other] = b;
            if (type == "war") ++military_["wars_started"];
            else ++diplomatic_[type + "_new"];
            event(s, "bond_new", "\"type\":" + quoted(type) + ",\"a\":" + quoted(a) + ",\"b\":" + quoted(other));
        }
    for (const Bond& b : bonds_)
        if (!bonds.count(b)) {
            const auto& [type, a, other] = b;
            if (type == "war") ++military_["wars_ended"];
            else ++diplomatic_[type + "_ended"];
            if (type == "vassal" || type == "tributary") ++political_["subordinates_separated"];
            event(s, "bond_ended", "\"type\":" + quoted(type) + ",\"a\":" + quoted(a) + ",\"b\":" + quoted(other));
        }
    bonds_ = std::move(bonds);
    std::set<std::pair<std::string, std::string>> unions;
    for (const CrownUnion& u : s.crown_unions) unions.emplace(u.junior, u.senior);
    for (const auto& u : unions) diplomatic_["crown_unions_new"] += unions_.count(u) ? 0 : 1;
    for (const auto& u : unions_) diplomatic_["crown_unions_ended"] += unions.count(u) ? 0 : 1;
    unions_ = std::move(unions);
    for (const Treaty& t : s.treaties)
        if (t.id >= next_treaty_) ++diplomatic_["treaty_" + t.type];
    next_treaty_ = s.next_treaty_id;
    // Capitals: a treaty can move one (war_peace.cpp).
    for (const world::Nation& n : s.campaign.nations) {
        std::string& capital = capitals_[n.tag];
        if (capital != n.capital) {
            ++territorial_["capital_changes"];
            event(s, "capital_changed", "\"tag\":" + quoted(n.tag) + ",\"from\":" + quoted(capital) + ",\"to\":" + quoted(n.capital));
            capital = n.capital;
        }
    }
    // Rulers and regimes, from the state: what a log might not tell.
    for (const auto& [tag, c] : s.courts) {
        std::uint64_t& ruler = rulers_[tag];
        if (ruler != c.ruler) {
            ++political_["ruler_changes"];
            ruler = c.ruler;
        }
    }
    for (const auto& [tag, p] : s.polities) {
        std::string& regime = regimes_[tag];
        if (regime != p.regime) {
            ++political_["regime_changes"];
            regime = p.regime;
        }
    }
    // Armies.
    military_["battles_begun"] += static_cast<std::int64_t>(s.next_battle_id - next_battle_);
    military_["regiments_raised"] += static_cast<std::int64_t>(s.next_regiment_id - next_regiment_);
    military_["armies_formed"] += static_cast<std::int64_t>(s.next_army_id - next_army_);
    next_battle_ = s.next_battle_id;
    next_regiment_ = s.next_regiment_id;
    next_army_ = s.next_army_id;
    std::map<std::uint64_t, std::string> army_at;
    for (const auto& [id, a] : s.armies) {
        if (const auto was = army_at_.find(id); was != army_at_.end() && was->second != a.province) ++military_["armies_moved_month"];
        army_at[id] = a.province;
    }
    army_at_ = std::move(army_at);
    std::int64_t battle = 0, supply = 0, cold = 0, heat = 0;
    for (const auto& [tag, l] : s.losses_by_cause) {
        battle += l.battle;
        supply += l.supply;
        cold += l.cold;
        heat += l.heat;
    }
    military_["lost_battle"] += battle - battle_;
    military_["lost_hunger"] += supply - supply_;
    military_["lost_climate"] += (cold + heat) - (cold_ + heat_);
    battle_ = battle;
    supply_ = supply;
    cold_ = cold;
    heat_ = heat;
    peak_men_ = std::max(peak_men_, all_men(s));
    // Money and goods. The accounts of the month and the flows of the goods are read the day they are closed, once.
    for (const auto& [tag, c] : s.countries) {
        if (accounts_closed) {
            income_ += c.last_month.income();
            expenses_ += c.last_month.expenses();
            military_spending_ += c.last_month.military + c.last_month.reinforcement + c.last_month.campaign + c.last_month.war;
            deficit_state_months_ += c.last_month.balance() < 0 ? 1 : 0;
        }
        int& seen = bankruptcies_[tag];
        if (c.bankruptcies != seen) {
            economic_["bankruptcies"] += c.bankruptcies - seen;
            event(s, "bankruptcy", "\"tag\":" + quoted(tag));
            seen = c.bankruptcies;
        }
    }
    std::size_t k = 0;
    for (const auto& [id, p] : s.provinces) {
        const int change = p.development - development_[k];
        if (change > 0) economic_["development_gained"] += change;
        if (change < 0) economic_["development_lost"] -= change;
        development_[k++] = p.development;
    }
    if (accounts_closed)
        for (const auto& [id, pg] : s.province_goods)
            for (const auto& [good, f] : pg.goods) {
                auto& g = goods_[good];
                g["produced"] += f.produced;
                g["consumed"] += f.consumed;
                g["unmet"] += f.unmet;
                g["demand"] += f.demand;
                g["sold"] += f.sold;
                g["bought"] += f.bought;
                g["imported"] += f.imported;
                g["exported"] += f.exported;
                g["spoiled"] += f.spoiled;
                g["requisitioned"] += f.requisitioned;
                g["foraged"] += f.foraged;
            }
    economic_["crises_opened"] += static_cast<std::int64_t>(s.next_crisis_id - next_crisis_);
    economic_["contracts_signed"] += static_cast<std::int64_t>(s.next_contract_id - next_contract_);
    next_crisis_ = s.next_crisis_id;
    next_contract_ = s.next_contract_id;
    const std::int64_t treasuries = all_treasuries(s);
    economic_["treasury_abs_change_dc"] += std::abs(treasuries - treasuries_);
    treasuries_ = treasuries;
    if (!accounts_closed) return;
    // Phase 1.4: the armies at the close of the month, weighted by their men; and what their supply found, from the
    // diagnostics the supply writes that same day (military.cpp, requisition_and_supply).
    for (const auto& [id, a] : s.armies) {
        const std::int64_t men = a.men();
        if (men <= 0) continue;
        logistics_["army_months"] += 1;
        logistics_["men_months"] += men;
        logistics_["fatigue_x_men"] += men * a.fatigue.level;
        fatigue_max_ = std::max<std::int64_t>(fatigue_max_, a.fatigue.level);
        if (a.fatigue.level >= 25000) logistics_["men_months_fatigue_over_25"] += men;
        if (a.fatigue.level >= 50000) logistics_["men_months_fatigue_over_50"] += men;
        if (a.fatigue.level >= 75000) logistics_["men_months_fatigue_over_75"] += men;
        logistics_["supply_x_men"] += men * a.supply_permille;
        if (a.supply_permille < 1000) {
            logistics_["army_months_short"] += 1;
            logistics_["men_months_short"] += men;
        }
        if (a.supply_permille == 0) logistics_["army_months_without_supply"] += 1;
        if (a.order.pace == MarchPace::Forced && a.moving()) logistics_["army_months_forced_march"] += 1;
        if (a.campaign.quarters) logistics_["army_months_in_quarters"] += 1;
        logistics_["provisions_carried"] += a.campaign.provisions;
    }
    for (const auto& [key, value] : s.supply_diagnostics)
        if (key.rfind("asked:", 0) == 0 || key.rfind("local:", 0) == 0 || key.rfind("regional:", 0) == 0 || key.rfind("carried:", 0) == 0 || key.rfind("unmet:", 0) == 0 || key == "armies_foraging" || key == "armies_supplied_by_the_market" || key == "armies_short_where_they_stand")
            logistics_["supply:" + key] += value;
}

void WorldActivity::close_year(const GameState& s, bool partial) {
    json goods = json::object();
    for (const auto& [good, values] : goods_) goods[good] = as_json(values);
    std::int64_t ai_total = 0;
    for (const auto& [key, value] : s.ai_diagnostics) ai_total += value;
    const std::int64_t ai_added = ai_total - ai_total_seen_;
    ai_total_seen_ = ai_total;
    double stability = 0;
    int counted = 0, in_crisis = 0, revolutions = 0;
    for (const auto& [tag, c] : s.countries)
        if (held_.count(tag)) {
            stability += static_cast<double>(c.stability);
            ++counted;
        }
    for (const auto& [tag, p] : s.polities) {
        in_crisis += p.crisis.level > 0 ? 1 : 0;
        revolutions += p.revolution.active ? 1 : 0;
    }
    json row{{"year", year_},
             {"partial", partial},
             {"checksum", hex64(checksum_())},
             {"political", as_json(political_)},
             {"military", as_json(military_)},
             {"economic", as_json(economic_)},
             {"territorial", as_json(territorial_)},
             {"diplomatic", as_json(diplomatic_)},
             {"other_log_kinds", as_json(other_kinds_)},
             {"goods", goods},
             {"income_dc", income_},
             {"expenses_dc", expenses_},
             {"military_spending_dc", military_spending_},
             {"deficit_state_months", deficit_state_months_},
             {"peak_men", peak_men_},
             {"mean_stability", counted > 0 ? static_cast<std::int64_t>(stability / counted) : 0},
             {"states_in_crisis", in_crisis},
             {"revolutions_active", revolutions},
             {"contests", s.contests.size()},
             {"logistics", [&] { json l = as_json(logistics_); l["fatigue_max"] = fatigue_max_; return l; }()},
             {"ai_counters_added", ai_added},
             {"world", json::parse(world_line(s))}};
    sink_(Channel::Activity, row.dump());
    political_.clear();
    military_.clear();
    economic_.clear();
    territorial_.clear();
    diplomatic_.clear();
    other_kinds_.clear();
    goods_.clear();
    income_ = expenses_ = military_spending_ = deficit_state_months_ = peak_men_ = 0;
    logistics_.clear();
    fatigue_max_ = 0;
    ++years_closed_;
}

void WorldActivity::close_decade(const GameState& s) {
    write_states(s, "decade");
    write_markets(s, "decade");
    write_armies(s, "decade");
    json delta = json::object();
    for (const auto& [key, value] : s.ai_diagnostics) {
        const auto seen = ai_seen_.find(key);
        const std::int64_t added = value - (seen == ai_seen_.end() ? 0 : seen->second);
        if (added != 0) delta[key] = added;
    }
    sink_(Channel::Ai, json{{"date", format_iso(s.date())}, {"added", delta}}.dump());
    ai_seen_ = s.ai_diagnostics;
}

void WorldActivity::initial(const GameState& s) {
    write_states(s, "initial");
    write_markets(s, "initial");
    write_armies(s, "initial");
}

void WorldActivity::write_states(const GameState& s, const char* snapshot) {
    std::map<std::string, std::tuple<int, int, std::int64_t>> land;  // owned, controlled, development
    for (const auto& [id, p] : s.campaign.provinces) {
        if (!p.owner.empty()) ++std::get<0>(land[p.owner]);
        const std::string& holder = p.controller.empty() ? p.owner : p.controller;
        if (!holder.empty()) ++std::get<1>(land[holder]);
        if (const auto pe = s.provinces.find(id); pe != s.provinces.end() && !p.owner.empty()) std::get<2>(land[p.owner]) += pe->second.development;
    }
    std::map<std::string, std::int64_t> men, armies, provisions;
    for (const auto& [id, a] : s.armies) {
        men[a.owner] += a.men();
        ++armies[a.owner];
        provisions[a.owner] += a.campaign.provisions;
    }
    // Phase 1.4: the goods in the provinces a state owns (no state stores exist in the model), and the loans between parties.
    std::map<std::string, std::map<std::string, std::int64_t>> stocks;
    for (const auto& [id, pg] : s.province_goods) {
        const world::ProvinceState* p = s.campaign.state(id);
        if (!p || p->owner.empty()) continue;
        for (const auto& [good, f] : pg.goods) stocks[p->owner][good] += f.stock;
    }
    std::map<std::string, std::int64_t> owed, lent, owed_interest_paid, finance_count;
    for (const auto& [id, l] : s.finance_loans) {
        if (l.status != "active") continue;
        const std::int64_t value = in_dc(s, l.outstanding, l.currency);
        if (l.borrower.rfind("state:", 0) == 0) {
            owed[l.borrower.substr(6)] += value;
            owed_interest_paid[l.borrower.substr(6)] += in_dc(s, l.paid_interest, l.currency);
            ++finance_count[l.borrower.substr(6)];
        }
        if (l.lender.rfind("state:", 0) == 0) lent[l.lender.substr(6)] += value;
    }
    std::set<std::string> captive;
    for (const auto& [id, p] : s.prisoners) captive.insert(p.nation);
    std::map<std::string, std::vector<std::string>> held_not_owned;  // controlled by a state that does not own them
    for (const auto& [id, p] : s.campaign.provinces)
        if (!p.controller.empty() && p.controller != p.owner) held_not_owned[p.controller].push_back(id);
    for (const auto& [tag, values] : land) {
        const auto c = s.countries.find(tag);
        const auto polity = s.polities.find(tag);
        json row{{"date", format_iso(s.date())}, {"snapshot", snapshot}, {"tag", tag}, {"provinces", std::get<0>(values)}, {"controlled", std::get<1>(values)}, {"development", std::get<2>(values)}, {"men", men[tag]}, {"armies", armies[tag]}};
        if (const world::Nation* n = s.campaign.nation(tag)) row["capital"] = n->capital;
        if (c != s.countries.end()) {
            row["treasury_dc"] = treasury_account(s, tag);
            row["income_dc"] = c->second.last_month.income();
            row["expenses_dc"] = c->second.last_month.expenses();
            row["stability"] = c->second.stability;
            row["bankruptcies"] = c->second.bankruptcies;
            row["loans"] = c->second.loans.size();
            row["debt_dc"] = to_account(s, tag, c->second.debt());
            row["interest_dc_month"] = c->second.last_month.interest;
            row["credit_until"] = iso_or_empty(c->second.credit_until);
        }
        row["finance_loans_owed"] = finance_count[tag];
        row["finance_owed_dc"] = owed[tag];
        row["finance_interest_paid_dc"] = owed_interest_paid[tag];
        row["finance_lent_dc"] = lent[tag];
        row["stocks"] = as_json(stocks[tag]);
        row["army_provisions"] = provisions[tag];
        row["held_not_owned"] = held_not_owned[tag];
        if (polity != s.polities.end()) row["regime"] = polity->second.regime;
        if (const auto court = s.courts.find(tag); court != s.courts.end()) {
            row["ruler"] = court->second.ruler;
            row["heir"] = court->second.heir;
            if (const auto ch = s.characters.find(court->second.ruler); ch != s.characters.end()) {
                row["ruler_name"] = ch->second.name;
                row["dynasty"] = ch->second.dynasty;
            }
        }
        if (const auto crown = s.crowns.find(tag); crown != s.crowns.end()) row["regency"] = crown->second.regency;
        row["ruler_captive"] = captive.count(tag) > 0;
        if (const auto x = s.contests.find(tag); x != s.contests.end()) row["contest"] = {{"claimant", x->second.claimant}, {"backer", x->second.backer}, {"support", x->second.support}, {"civil_war", x->second.civil_war}};
        sink_(Channel::States, row.dump());
    }
}

bool WorldActivity::observe(const GameState& s) {
    daily(s);
    if (s.months_run == last_month_) return false;
    last_month_ = s.months_run;
    compare_month(s, true);
    const Date d = s.date();
    if (d.month != 1) return false;
    close_year(s, false);
    year_ = d.year;
    if (d.year % 10 == 4) close_decade(s);
    return true;
}

void WorldActivity::finish(const GameState& s) {
    const Date d = s.date();
    close_open(s);
    if (d.month == 1 && d.day == 1) {  // observe has just closed the year, and perhaps the decade
        if (d.year % 10 != 4) close_decade(s);
        return;
    }
    compare_month(s, false);  // what moved since the last close; the accounts of a month not closed are not there yet
    close_year(s, true);
    close_decade(s);
}

// --- phase 1.4: what is followed day by day ------------------------------------------------------------------------------

void WorldActivity::write_markets(const GameState& s, const char* snapshot) {
    for (const auto& [id, m] : s.markets) {
        json goods = json::object();
        for (const auto& [good, g] : m.goods)
            goods[good] = {{"price_real_micro", g.price_micro}, {"price_nominal_micro", nominal_price(s, m, good).value}, {"supply", g.supply}, {"demand", g.demand}, {"traded", g.traded}, {"imported", g.imported}, {"exported", g.exported}};
        sink_(Channel::Markets, json{{"date", format_iso(s.date())}, {"snapshot", snapshot}, {"market", id}, {"currency", m.currency}, {"provinces", m.provinces.size()}, {"goods", goods}}.dump());
    }
}

void WorldActivity::write_armies(const GameState& s, const char* snapshot) {
    for (const auto& [id, a] : s.armies)
        sink_(Channel::Armies, json{{"date", format_iso(s.date())}, {"snapshot", snapshot}, {"army", id}, {"owner", a.owner}, {"province", a.province}, {"men", a.men()}, {"regiments", a.regiments.size()},
                                    {"fatigue", a.fatigue.level}, {"march_days", a.fatigue.march_days}, {"rest_days", a.fatigue.rest_days}, {"pace", static_cast<int>(a.order.pace)}, {"moving", a.moving()},
                                    {"supply", a.supply_permille}, {"provisions", a.campaign.provisions}, {"quarters", a.campaign.quarters}, {"in_battle", a.battle != 0}, {"retreating", a.retreating}}.dump());
}

void WorldActivity::end_reign(const GameState& s, const std::string& tag, std::uint64_t successor, bool open) {
    const auto it = reigns_.find(tag);
    if (it == reigns_.end()) return;
    const Reign r = it->second;
    const auto who = s.characters.find(r.ruler);
    json row{{"tag", tag}, {"ruler", r.ruler}, {"start", r.before_the_run ? std::string{} : format_iso(from_serial(r.start))}, {"start_known", !r.before_the_run}, {"ongoing", open}};
    if (who != s.characters.end()) {
        const Character& c = who->second;
        row["name"] = c.name;
        row["dynasty"] = c.dynasty;
        if (const auto d = s.dynasties.find(c.dynasty); d != s.dynasties.end()) row["dynasty_name"] = d->second.name;
        row["historical"] = c.historical;
        row["birth"] = c.birth == 0 ? std::string{} : format_iso(from_serial(c.birth));
        row["birth_estimated"] = c.birth_estimated;
    }
    if (!open) {
        row["end"] = format_iso(s.date());
        // How it ended, from what the state says: a death the court recorded, a ruler who outlived the throne, or neither.
        std::string how = "replaced";
        if (who != s.characters.end() && who->second.death != 0 && who->second.death <= s.today) {
            how = "death";
            row["death"] = format_iso(from_serial(who->second.death));
        } else if (const auto f = s.former_rulers.find(r.ruler); f != s.former_rulers.end()) {
            how = f->second.how;  // abdication | captivity | deposed | union
        } else if (successor == 0) {
            how = "vacant";
        }
        row["how_ended"] = how;
        row["successor"] = successor;
        if (const auto next = s.characters.find(successor); next != s.characters.end()) row["successor_name"] = next->second.name;
        row["successor_was_heir"] = successor != 0 && heirs_[tag] == successor;
        row["successor_was_claimant"] = successor != 0 && claimants_[tag] == successor;
        if (who != s.characters.end() && who->second.birth != 0) row["age_at_end"] = (s.today - who->second.birth) / 365.2425;
    } else {
        if (who != s.characters.end() && who->second.birth != 0) row["age_now"] = (s.today - who->second.birth) / 365.2425;
    }
    sink_(Channel::Reigns, row.dump());
}

void WorldActivity::end_siege(const GameState& s, const std::string& province, bool open) {
    const auto it = sieges_.find(province);
    if (it == sieges_.end()) return;
    const SiegeTrack t = it->second;
    json row{{"province", province}, {"besieger", t.tag}, {"holder", t.holder}, {"owner", t.owner}, {"start", format_iso(from_serial(t.start))}, {"days", s.today - t.start},
             {"progress_max", t.progress_max}, {"garrison_start", t.garrison_start}, {"garrison_full", t.garrison_full}, {"garrison_losses", t.garrison_losses}, {"blockade_days", t.blockade_days},
             {"relief_battle_days", t.relief_days}, {"ongoing", open}};
    if (!open) {
        row["end"] = format_iso(s.date());
        const world::ProvinceState* p = s.campaign.state(province);
        const std::string holder = p ? (p->controller.empty() ? p->owner : p->controller) : std::string{};
        // Won when the besieger holds it; ended by a peace when the two are no longer at war; broken by a relief when
        // a battle was fought there in its last ten days; otherwise the besiegers left: abandoned, not beaten.
        std::string outcome = "abandoned";
        if (holder == t.tag) outcome = "won";
        else if (!at_war(s, t.tag, t.holder)) outcome = "ended_by_peace";
        else if (t.last_relief != 0 && s.today - t.last_relief <= 10) outcome = "broken_by_relief";
        row["outcome"] = outcome;
        if (rules_) row["garrison_end"] = garrison_of(s, *rules_, province);
    }
    sink_(Channel::Sieges, row.dump());
}

void WorldActivity::end_war(const GameState& s, std::size_t entry, bool open) {
    const WarStats::Entry& e = s.war_stats->entries()[entry];
    json row{{"id", e.a + "|" + e.b + "|" + format_iso(from_serial(e.start))}, {"a", e.a}, {"b", e.b}, {"attacker", e.a}, {"defender", e.b}, {"conflict", e.conflict}, {"start", format_iso(from_serial(e.start))},
             {"from_scenario", e.from_scenario}, {"goal", e.goal}, {"dev_a", e.dev_a}, {"dev_b", e.dev_b}, {"men_a", e.men_a}, {"men_b", e.men_b}, {"ongoing", open}};
    if (const auto w = war_records_.find(e.a + "|" + e.b); w != war_records_.end()) {
        row["for_state"] = w->second.for_state;
        row["goal_provinces"] = w->second.provinces;
        row["battles_won_a"] = w->second.battles_a;
        row["battles_won_b"] = w->second.battles_b;
        row["losses_a"] = w->second.losses_a;
        row["losses_b"] = w->second.losses_b;
        row["bond_suspended"] = w->second.bond;
    }
    if (open) {
        row["accrued_days"] = s.today - e.start;
    } else {
        row["end"] = format_iso(from_serial(e.end));
        row["duration_days"] = e.end - e.start;
        row["reason"] = e.reason;  // capitulation | decisive | negotiated | status_quo | exhaustion | coalition | idle | other
        row["winner"] = e.winner;
        row["score"] = e.score;
        row["ceded"] = e.ceded;
        row["detail"] = e.detail;
        row["goal_met"] = e.goal_met;
        row["clauses"] = e.clauses;
    }
    sink_(Channel::Wars, row.dump());
}

void WorldActivity::daily(const GameState& s) {
    // Reigns: every day, so that a reign of a few weeks is not lost between two months.
    for (const auto& [tag, c] : s.courts) {
        const auto it = reigns_.find(tag);
        if (it != reigns_.end() && it->second.ruler == c.ruler) continue;
        if (it != reigns_.end()) {
            end_reign(s, tag, c.ruler, false);
            reigns_.erase(tag);
        }
        if (c.ruler != 0) reigns_[tag] = {c.ruler, s.today, false};
    }
    for (auto it = reigns_.begin(); it != reigns_.end();) {
        if (s.courts.count(it->first)) {
            ++it;
            continue;
        }
        const std::string tag = it->first;
        ++it;
        end_reign(s, tag, 0, false);
        reigns_.erase(tag);
    }
    for (const auto& [tag, c] : s.courts) heirs_[tag] = c.heir;
    claimants_.clear();
    for (const auto& [tag, x] : s.contests) claimants_[tag] = x.claimant;
    // Sieges.
    std::set<std::string> under_siege;
    for (const auto& [province, o] : s.occupations) {
        if (!o.fortified) continue;
        under_siege.insert(province);
        auto it = sieges_.find(province);
        if (it != sieges_.end() && it->second.tag != o.tag) {
            end_siege(s, province, false);
            sieges_.erase(it);
            it = sieges_.end();
        }
        if (it == sieges_.end()) {
            SiegeTrack t;
            t.tag = o.tag;
            const world::ProvinceState* p = s.campaign.state(province);
            t.owner = p ? p->owner : std::string{};
            t.holder = p ? (p->controller.empty() ? p->owner : p->controller) : std::string{};
            t.start = s.today;
            if (rules_) {
                t.garrison_start = garrison_of(s, *rules_, province);
                t.garrison_full = full_garrison_of(s, *rules_, province);
            }
            it = sieges_.emplace(province, t).first;
        }
        SiegeTrack& t = it->second;
        t.progress_max = std::max(t.progress_max, o.progress);
        t.garrison_losses = o.garrison_losses;
        t.blockade_days = o.blockade_days;
        for (const auto& [bid, b] : s.battles)
            if (b.province == province) {
                ++t.relief_days;
                t.last_relief = s.today;
                break;
            }
    }
    for (auto it = sieges_.begin(); it != sieges_.end();) {
        if (under_siege.count(it->first)) {
            ++it;
            continue;
        }
        const std::string province = it->first;
        ++it;
        end_siege(s, province, false);
        sieges_.erase(province);
    }
    // Wars: the record of the war while it lasts, and its end as the war statistics tell it.
    for (const WarRecord& w : s.war_records) war_records_[w.a + "|" + w.b] = w;
    if (s.war_stats) {
        const auto& entries = s.war_stats->entries();
        if (wars_written_.size() < entries.size()) wars_written_.resize(entries.size(), false);
        for (std::size_t i = 0; i < entries.size(); ++i)
            if (entries[i].ended && !wars_written_[i]) {
                end_war(s, i, false);
                wars_written_[i] = true;
            }
    }
}

void WorldActivity::close_open(const GameState& s) {
    daily(s);
    for (const auto& [tag, r] : reigns_) end_reign(s, tag, 0, true);
    for (const auto& [province, t] : sieges_) end_siege(s, province, true);
    if (s.war_stats) {
        const auto& entries = s.war_stats->entries();
        for (std::size_t i = 0; i < entries.size(); ++i)
            if (!entries[i].ended) end_war(s, i, true);
    }
}

}  // namespace aeternum::sim
