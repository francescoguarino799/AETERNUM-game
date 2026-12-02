// E4.5: everything of sim/war_state.hpp in a save. One object, "war"; absent in the saves before format 25.

#include "sim/war_save.hpp"

#include <nlohmann/json.hpp>

#include "sim/simulation.hpp"

namespace aeternum::sim {

using nlohmann::json;

namespace {
json clauses_json(const std::vector<PeaceClause>& all) {
    json out = json::array();
    for (const PeaceClause& c : all) out.push_back({{"kind", c.kind}, {"province", c.province}, {"tag", c.tag}, {"money", c.money}, {"months", c.months}, {"character", c.character}});
    return out;
}
std::vector<PeaceClause> clauses_of(const json& j) {
    std::vector<PeaceClause> out;
    for (const json& c : j)
        out.push_back({c.value("kind", std::string{}), c.value("province", std::string{}), c.value("tag", std::string{}), c.value("money", std::int64_t{0}), c.value("months", 0), c.value("character", std::uint64_t{0})});
    return out;
}
}  // namespace

std::string war_state_dump(const GameState& s) {
    json out = json::object();
    json records = json::array();
    for (const WarRecord& w : s.war_records)
        records.push_back({{"a", w.a}, {"b", w.b}, {"goal", w.goal}, {"provinces", w.provinces}, {"for_state", w.for_state}, {"start", w.start}, {"battles_a", w.battles_a}, {"battles_b", w.battles_b}, {"losses_a", w.losses_a}, {"losses_b", w.losses_b}, {"weariness_a", w.weariness_a}, {"weariness_b", w.weariness_b}, {"capacity_a", w.capacity_a}, {"capacity_b", w.capacity_b}, {"counted_a", w.counted_a}, {"counted_b", w.counted_b}, {"score_sample", w.score_sample}, {"score_then", w.score_then}, {"last_action", w.last_action}, {"bond", w.bond}});
    out["records"] = std::move(records);
    json offers = json::array();
    for (const PeaceOffer& o : s.peace_offers) offers.push_back({{"id", o.id}, {"from", o.from}, {"to", o.to}, {"clauses", clauses_json(o.clauses)}, {"day", o.day}, {"expires", o.expires}, {"counter_of", o.counter_of}, {"note", o.note}});
    out["offers"] = std::move(offers);
    out["next_offer_id"] = s.next_peace_offer_id;
    json reparations = json::array();
    for (const Reparation& r : s.reparations) reparations.push_back({{"payer", r.payer}, {"payee", r.payee}, {"monthly", r.monthly}, {"months_left", r.months_left}});
    out["reparations"] = std::move(reparations);
    json establishments = json::object();
    for (const auto& [tag, e] : s.establishments) establishments[tag] = {{"target", e.target}, {"peace_since", e.peace_since}, {"threat", e.threat}, {"at_war", e.at_war}};
    out["establishments"] = std::move(establishments);
    out["ceded_from"] = s.ceded_from;
    json cities = json::object();
    for (const auto& [id, c] : s.cities)
        cities[id] = {{"integrity", c.integrity}, {"development_lost", c.development_lost}, {"level", c.level}, {"devastated_on", c.devastated_on}, {"devastated_by", c.devastated_by}, {"order_level", c.order_level}, {"order_ready", c.order_ready}, {"order_by", c.order_by}, {"invest", c.invest}, {"spent_rebuilding", c.spent_rebuilding}, {"destroyed_stock", c.destroyed_stock}, {"evacuated_stock", c.evacuated_stock}};
    out["cities"] = std::move(cities);
    json crowns = json::object();
    for (const auto& [tag, c] : s.crowns)
        crowns[tag] = {{"decision", c.decision}, {"decided_on", c.decided_on}, {"stay_until", c.stay_until}, {"seat", c.seat}, {"seat_arrival", c.seat_arrival}, {"regent", c.regent}, {"regency", c.regency}, {"coordination_until", c.coordination_until}};
    out["crowns"] = std::move(crowns);
    json prisoners = json::array();
    for (const auto& [id, p] : s.prisoners) prisoners.push_back({{"character", p.character}, {"nation", p.nation}, {"holder", p.holder}, {"since", p.since}, {"ransom", p.ransom}});
    out["prisoners"] = std::move(prisoners);
    json due = json::object();
    for (const auto& [tag, money] : s.war_due) due[tag] = money;
    out["due"] = std::move(due);
    json unions = json::array();
    for (const CrownUnion& u : s.crown_unions) unions.push_back({{"junior", u.junior}, {"senior", u.senior}, {"kind", u.kind}, {"since", u.since}});
    out["unions"] = std::move(unions);
    json contests = json::object();
    for (const auto& [tag, c] : s.contests) contests[tag] = {{"claimant", c.claimant}, {"backer", c.backer}, {"cause", c.cause}, {"since", c.since}, {"support", c.support}, {"civil_war", c.civil_war}, {"war_since", c.war_since}};
    out["contests"] = std::move(contests);
    json former = json::array();
    for (const auto& [id, f] : s.former_rulers) former.push_back({{"character", id}, {"nation", f.nation}, {"how", f.how}, {"since", f.since}});
    out["former_rulers"] = std::move(former);
    return out.dump();
}

void war_state_load(const std::string& text, GameState& s) {
    const json j = json::parse(text);
    s.war_records.clear();
    for (const json& w : j.value("records", json::array())) {
        WarRecord r;
        r.a = w.value("a", std::string{});
        r.b = w.value("b", std::string{});
        r.goal = w.value("goal", std::string{"unstated"});
        r.provinces = w.value("provinces", std::vector<std::string>{});
        r.for_state = w.value("for_state", std::string{});
        r.start = w.value("start", 0);
        r.battles_a = w.value("battles_a", 0);
        r.battles_b = w.value("battles_b", 0);
        r.losses_a = w.value("losses_a", std::int64_t{0});
        r.losses_b = w.value("losses_b", std::int64_t{0});
        r.weariness_a = w.value("weariness_a", 0);
        r.weariness_b = w.value("weariness_b", 0);
        r.capacity_a = w.value("capacity_a", 0);
        r.capacity_b = w.value("capacity_b", 0);
        r.counted_a = w.value("counted_a", std::int64_t{0});
        r.counted_b = w.value("counted_b", std::int64_t{0});
        r.score_sample = w.value("score_sample", 0);
        r.score_then = w.value("score_then", 0);
        r.last_action = w.value("last_action", 0);
        r.bond = w.value("bond", std::string{});
        s.war_records.push_back(std::move(r));
    }
    s.peace_offers.clear();
    for (const json& o : j.value("offers", json::array()))
        s.peace_offers.push_back({o.value("id", std::uint64_t{0}), o.value("from", std::string{}), o.value("to", std::string{}), clauses_of(o.value("clauses", json::array())), o.value("day", 0), o.value("expires", 0), o.value("counter_of", std::uint64_t{0}), o.value("note", std::string{})});
    s.next_peace_offer_id = j.value("next_offer_id", std::uint64_t{1});
    s.reparations.clear();
    for (const json& r : j.value("reparations", json::array())) s.reparations.push_back({r.value("payer", std::string{}), r.value("payee", std::string{}), r.value("monthly", std::int64_t{0}), r.value("months_left", 0)});
    s.establishments.clear();
    const json establishments = j.value("establishments", json::object());  // kept: items() only looks at it
    for (const auto& [tag, e] : establishments.items()) {
        Establishment x;
        x.target = e.value("target", -1);
        x.peace_since = e.value("peace_since", 0);
        x.threat = e.value("threat", 0);
        x.at_war = e.value("at_war", false);
        s.establishments[tag] = x;
    }
    s.ceded_from = j.value("ceded_from", std::map<std::string, std::string>{});
    s.cities.clear();
    const json cities = j.value("cities", json::object());
    for (const auto& [id, c] : cities.items()) {
        CityState x;
        x.integrity = c.value("integrity", 1000);
        x.development_lost = c.value("development_lost", 0);
        x.level = c.value("level", 0);
        x.devastated_on = c.value("devastated_on", 0);
        x.devastated_by = c.value("devastated_by", std::string{});
        x.order_level = c.value("order_level", 0);
        x.order_ready = c.value("order_ready", 0);
        x.order_by = c.value("order_by", std::string{});
        x.invest = c.value("invest", false);
        x.spent_rebuilding = c.value("spent_rebuilding", std::int64_t{0});
        x.destroyed_stock = c.value("destroyed_stock", std::int64_t{0});
        x.evacuated_stock = c.value("evacuated_stock", std::int64_t{0});
        s.cities[id] = x;
    }
    s.crowns.clear();
    const json crowns = j.value("crowns", json::object());
    for (const auto& [tag, c] : crowns.items()) {
        CrownState x;
        x.decision = c.value("decision", std::string{});
        x.decided_on = c.value("decided_on", 0);
        x.stay_until = c.value("stay_until", 0);
        x.seat = c.value("seat", std::string{});
        x.seat_arrival = c.value("seat_arrival", 0);
        x.regent = c.value("regent", std::uint64_t{0});
        x.regency = c.value("regency", false);
        x.coordination_until = c.value("coordination_until", 0);
        s.crowns[tag] = x;
    }
    s.prisoners.clear();
    for (const json& p : j.value("prisoners", json::array())) {
        Prisoner x;
        x.character = p.value("character", std::uint64_t{0});
        x.nation = p.value("nation", std::string{});
        x.holder = p.value("holder", std::string{});
        x.since = p.value("since", 0);
        x.ransom = p.value("ransom", std::int64_t{0});
        s.prisoners[x.character] = x;
    }
    s.war_due.clear();
    const json due = j.value("due", json::object());
    for (const auto& [tag, money] : due.items()) s.war_due[tag] = money.get<std::int64_t>();
    s.crown_unions.clear();
    for (const json& u : j.value("unions", json::array())) {
        CrownUnion x;
        x.junior = u.value("junior", std::string{});
        x.senior = u.value("senior", std::string{});
        x.kind = u.value("kind", std::string{"personal"});
        x.since = u.value("since", 0);
        s.crown_unions.push_back(std::move(x));
    }
    s.contests.clear();
    const json contests = j.value("contests", json::object());
    for (const auto& [tag, c] : contests.items()) {
        SuccessionContest x;
        x.claimant = c.value("claimant", std::uint64_t{0});
        x.backer = c.value("backer", std::string{});
        x.cause = c.value("cause", std::string{});
        x.since = c.value("since", 0);
        x.support = c.value("support", 0);
        x.civil_war = c.value("civil_war", false);
        x.war_since = c.value("war_since", 0);
        s.contests[tag] = std::move(x);
    }
    s.former_rulers.clear();
    for (const json& f : j.value("former_rulers", json::array())) {
        FormerRuler x;
        x.nation = f.value("nation", std::string{});
        x.how = f.value("how", std::string{});
        x.since = f.value("since", 0);
        s.former_rulers[f.value("character", std::uint64_t{0})] = std::move(x);
    }
}

}  // namespace aeternum::sim
