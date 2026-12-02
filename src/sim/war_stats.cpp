#include "sim/war_stats.hpp"

#include <algorithm>
#include <set>

#include <nlohmann/json.hpp>

#include "sim/date.hpp"
#include "sim/military.hpp"
#include "sim/simulation.hpp"
#include "sim/war_peace.hpp"

namespace aeternum::sim {

namespace {

// A state's place in the world by development, today (1 = the largest).
std::map<std::string, int> world_ranks(const GameState& s) {
    std::map<std::string, int> dev;
    for (const auto& [id, p] : s.campaign.provinces) {
        if (p.owner.empty()) continue;
        const auto pe = s.provinces.find(id);
        dev[p.owner] += pe == s.provinces.end() ? 0 : pe->second.development;
    }
    std::vector<std::pair<int, std::string>> order;
    for (const auto& [tag, d] : dev) order.emplace_back(-d, tag);
    std::sort(order.begin(), order.end());
    std::map<std::string, int> ranks;
    int rank = 0;
    for (const auto& [d, tag] : order) ranks[tag] = ++rank;
    return ranks;
}

int since_of(const GameState& s, const world::Relation& r) {
    if (const auto d = parse_date(r.since)) return to_serial(*d);
    return s.start_day;
}

}  // namespace

void WarStats::observe(const GameState& s) {
    std::set<std::string> now;
    std::map<std::string, const world::Relation*> relations;
    for (const world::Relation& r : s.campaign.relations)
        if (r.type == "war") {
            const std::string k = key(r.a, r.b);
            now.insert(k);
            relations[k] = &r;
        }
    // Ended since yesterday.
    for (auto it = open_.begin(); it != open_.end();) {
        if (now.count(it->first)) {
            ++it;
            continue;
        }
        Entry& e = entries_[it->second];
        e.ended = true;
        e.end = s.today;
        if (const auto note = notes_.find(it->first); note != notes_.end()) {
            e.reason = note->second.reason;
            e.winner = note->second.winner;
            e.score = note->second.score;
            e.ceded = note->second.ceded;
            e.detail = note->second.detail;
            e.goal_met = note->second.goal_met;
            e.clauses = note->second.clauses;
            notes_.erase(note);
        } else {
            e.reason = "other";
        }
        it = open_.erase(it);
    }
    // Begun since yesterday.
    std::map<std::string, int> ranks;
    for (const std::string& k : now) {
        if (open_.count(k)) continue;
        const world::Relation& r = *relations.at(k);
        if (ranks.empty()) ranks = world_ranks(s);
        Entry e;
        e.a = r.a;
        e.b = r.b;
        e.start = since_of(s, r);
        e.from_scenario = r.status != "game";
        if (const auto* w = war_record(s, r.a, r.b)) e.goal = w->goal;
        for (const auto& [id, p] : s.campaign.provinces) {
            if (p.owner != r.a && p.owner != r.b) continue;
            const auto pe = s.provinces.find(id);
            (p.owner == r.a ? e.dev_a : e.dev_b) += pe == s.provinces.end() ? 0 : pe->second.development;
        }
        if (const auto x = ranks.find(r.a); x != ranks.end()) e.rank_a = x->second;
        if (const auto x = ranks.find(r.b); x != ranks.end()) e.rank_b = x->second;
        for (const auto& [id, army] : s.armies) {
            if (army.owner == r.a) e.men_a += army.men();
            else if (army.owner == r.b) e.men_b += army.men();
        }
        if (const auto c = s.countries.find(r.a); c != s.countries.end()) e.income_a = static_cast<int>(c->second.last_month.income() / 1000);
        if (const auto c = s.countries.find(r.b); c != s.countries.end()) e.income_b = static_cast<int>(c->second.last_month.income() / 1000);
        // The same conflict: a war begun within the month with a state already in it, as allies called in are.
        for (auto x = entries_.rbegin(); x != entries_.rend() && e.conflict == 0; ++x) {
            if (x->ended || s.today - x->start > 31) continue;
            if (x->a == r.a || x->a == r.b || x->b == r.a || x->b == r.b) e.conflict = x->conflict;
        }
        if (e.conflict == 0) e.conflict = next_conflict_++;
        open_[k] = entries_.size();
        entries_.push_back(std::move(e));
    }
}

std::string WarStats::to_json(const GameState& s) const {
    using nlohmann::json;
    json wars = json::array();
    for (const Entry& e : entries_)
        wars.push_back({{"a", e.a},           {"b", e.b},           {"goal", e.goal},     {"start", e.start},   {"end", e.ended ? e.end : s.today}, {"ended", e.ended},
                        {"scenario", e.from_scenario}, {"conflict", e.conflict}, {"dev_a", e.dev_a}, {"dev_b", e.dev_b}, {"rank_a", e.rank_a}, {"rank_b", e.rank_b},
                        {"men_a", e.men_a},   {"men_b", e.men_b},   {"income_a", e.income_a}, {"income_b", e.income_b}, {"reason", e.reason}, {"winner", e.winner},
                        {"score", e.score},   {"ceded", e.ceded}, {"detail", e.detail}, {"goal_met", e.goal_met}, {"clauses", e.clauses}});
    return json{{"seed", s.seed}, {"first_day", s.start_day}, {"last_day", s.today}, {"wars", std::move(wars)}}.dump();
}

}  // namespace aeternum::sim
