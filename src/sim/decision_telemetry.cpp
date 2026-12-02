#include "sim/decision_telemetry.hpp"

#include <algorithm>
#include <set>

#include <nlohmann/json.hpp>

#include "sim/currency.hpp"
#include "sim/date.hpp"
#include "sim/simulation.hpp"

namespace aeternum::sim {

using json = nlohmann::json;

void DecisionTelemetry::add(const GameState& s, const Key& key, std::string_view subject, Values values) {
    Tally& t = tallies_[key];
    if (t.count++ == 0) {
        t.first_date = format_iso(s.date());
        t.first_subject = std::string(subject);
        for (const auto& [name, v] : values) t.first.emplace_back(name, v);
        for (const auto& [name, v] : values) t.min[name] = t.max[name] = v;
    } else {
        for (const auto& [name, v] : values) {
            auto lo = t.min.find(name);
            if (lo == t.min.end()) t.min[name] = t.max[name] = v;
            else {
                lo->second = std::min(lo->second, v);
                t.max[name] = std::max(t.max[name], v);
            }
        }
    }
    for (const auto& [name, v] : values) t.sum[name] += v;
}

void DecisionTelemetry::note(const GameState& s, std::string_view tag, std::string_view subsystem, std::string_view decision, std::string_view outcome,
                             std::string_view reason, std::string_view subject, Values values) {
    add(s, Key{std::string(tag), std::string(subsystem), std::string(decision), std::string(outcome), std::string(reason)}, subject, values);
}

void DecisionTelemetry::event(const GameState& s, std::string_view tag, std::string_view subsystem, std::string_view decision, std::string_view outcome,
                              std::string_view reason, std::string_view subject, Values values) {
    note(s, tag, subsystem, decision, outcome, reason, subject, values);
    json v = json::object();
    for (const auto& [name, x] : values) v[name] = x;
    events_.push_back(json{{"kind", "event"}, {"date", format_iso(s.date())}, {"tag", tag}, {"subsystem", subsystem}, {"decision", decision}, {"outcome", outcome},
                           {"reason", reason}, {"subject", subject}, {"values", std::move(v)}}
                          .dump());
}

void DecisionTelemetry::observe(const GameState& s) {
    if (seen_month_ && s.months_run == last_month_) return;
    const bool first = !seen_month_;
    seen_month_ = true;
    last_month_ = s.months_run;
    if (first) return;  // the accounts of a month are known only once it has closed
    std::set<std::string> landed;
    for (const auto& [id, p] : s.campaign.provinces)
        if (!p.owner.empty()) landed.insert(p.owner);
    for (const auto& [tag, c] : s.countries) {
        if (!landed.count(tag)) continue;
        LedgerYear& y = ledgers_[tag];
        const Ledger& l = c.last_month;
        const std::pair<const char*, Money> items[] = {{"tax", l.tax}, {"production", l.production}, {"uncollected", l.uncollected}, {"court", l.court}, {"administration", l.administration},
                                                       {"interest", l.interest}, {"military", l.military}, {"reinforcement", l.reinforcement}, {"collection", l.collection},
                                                       {"upkeep", l.upkeep}, {"campaign", l.campaign}, {"war", l.war}};
        for (const auto& [name, v] : items) y.items[name] += v;
        const Money treasury = treasury_account(s, tag);
        if (!y.started) {
            // The treasury before this month's balance: what it was when the year's first month opened.
            y.treasury_start = treasury - l.balance();
            y.started = true;
        }
        y.treasury_end = treasury;
        ++y.months;
    }
    for (const world::Relation& r : s.campaign.relations)
        if (r.type == "alliance") ++alliance_months_[r.a < r.b ? r.a + "|" + r.b : r.b + "|" + r.a];
}

std::vector<std::string> DecisionTelemetry::close_year(const GameState& s, int year, bool partial) {
    (void)s;
    std::vector<std::string> out;
    for (const auto& [key, t] : tallies_) {
        const auto& [tag, subsystem, decision, outcome, reason] = key;
        json first = json::object();
        for (const auto& [name, v] : t.first) first[name] = v;
        out.push_back(json{{"kind", "tally"}, {"year", year}, {"partial", partial}, {"tag", tag}, {"subsystem", subsystem}, {"decision", decision}, {"outcome", outcome},
                           {"reason", reason}, {"count", t.count}, {"first", {{"date", t.first_date}, {"subject", t.first_subject}, {"values", std::move(first)}}},
                           {"min", t.min}, {"max", t.max}, {"sum", t.sum}}
                          .dump());
    }
    for (std::string& e : events_) out.push_back(std::move(e));
    for (const auto& [tag, y] : ledgers_) {
        const Money income = y.items.at("tax") + y.items.at("production") - y.items.at("uncollected");
        Money expenses = 0;
        for (const char* k : {"court", "administration", "interest", "military", "reinforcement", "collection", "upkeep", "campaign", "war"}) expenses += y.items.at(k);
        out.push_back(json{{"kind", "ledger"}, {"year", year}, {"partial", partial}, {"tag", tag}, {"months", y.months}, {"items", y.items}, {"income", income},
                           {"expenses", expenses}, {"balance", income - expenses}, {"treasury_start", y.treasury_start}, {"treasury_end", y.treasury_end}}
                          .dump());
    }
    for (const auto& [pair, months] : alliance_months_) {
        const auto bar = pair.find('|');
        out.push_back(json{{"kind", "alliance"}, {"year", year}, {"partial", partial}, {"a", pair.substr(0, bar)}, {"b", pair.substr(bar + 1)}, {"months_in_force", months},
                           {"dissolution", {{"outcome", "not_considered"}, {"reason", "no_ai_procedure"}, {"months", months}}}}
                          .dump());
    }
    tallies_.clear();
    events_.clear();
    ledgers_.clear();
    alliance_months_.clear();
    return out;
}

std::string DecisionTelemetry::header(const std::string& experiment_id, const std::string& seed, int investment_payback_months, const std::string& economic_policy) {
    return json{{"schema", kSchema},
                {"configuration", {{"investment_payback_months", investment_payback_months}, {"economic_policy", economic_policy}}},
                {"experiment_id", experiment_id},
                {"seed", seed},
                {"outcomes", {"selected", "rejected", "not_considered", "unavailable", "deferred", "blocked", "executed", "failed", "census"}},
                {"census", "not a decision: in the December before each decennial snapshot and in the first year, what every province of a state would cost and return (investment_census)"},
                {"year", "a block holds the twelve monthly turns that close in it: from the second of the year to the first of January after"},
                {"money", "thousandths of a ducato di conto, as income_dc in states.jsonl"},
                {"kinds", {{"tally", "count of one (tag, subsystem, decision, outcome, reason) in the year, first case in full, min/max/sum of each value"},
                           {"event", "one decision that changed the world"},
                           {"ledger", "the accounts of the year of a state with land, item by item (Ledger of sim/simulation.hpp), and its treasury"},
                           {"alliance", "an alliance in force in the year: months, and whether any AI procedure looked at ending it"}}},
                {"not_recorded", {"investments of the player (the laboratory has none)", "treasury movements outside the monthly ledger, one by one (loans, gifts, reparations, ransoms): only their sum, derived as treasury change minus balance minus investments",
                                  "why an alliance was formed beyond the score of the two opinions", "the clauses a human player would ask"}}}
        .dump();
}

std::string relation_types_between(const GameState& s, const std::vector<std::string>& types, const std::string& a, const std::string& b) {
    std::set<std::string> found;
    for (const world::Relation& r : s.campaign.relations)
        if (std::find(types.begin(), types.end(), r.type) != types.end() && ((r.a == a && r.b == b) || (r.a == b && r.b == a))) found.insert(r.type);
    std::string out;
    for (const std::string& t : found) out += (out.empty() ? "" : "+") + t;
    return out;
}

}  // namespace aeternum::sim
