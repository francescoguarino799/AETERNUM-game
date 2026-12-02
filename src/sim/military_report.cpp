#include "sim/military_report.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <set>
#include <sstream>

#include <nlohmann/json.hpp>

#include "sim/currency.hpp"
#include "sim/economy.hpp"

namespace aeternum::sim {

namespace {

using Json = nlohmann::json;

std::int64_t now_us() {
    return std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

const std::string& holder_of(const world::ProvinceState& p) { return p.controller.empty() ? p.owner : p.controller; }
bool access_relation_for_report(const GameState& s, const MilitaryRules& r, const std::string& a, const std::string& b) {
    for (const world::Relation& rel : s.campaign.relations) {
        if (std::find(r.access_relations.begin(), r.access_relations.end(), rel.type) == r.access_relations.end()) continue;
        if ((rel.a == a && rel.b == b) || (rel.a == b && rel.b == a)) return true;
    }
    return false;
}

std::string pair_key(const std::string& a, const std::string& b) { return a < b ? a + "|" + b : b + "|" + a; }

bool access(const GameState& s, const MilitaryRules& r, const std::string& a, const std::string& b) {
    for (const world::Relation& rel : s.campaign.relations) {
        if (std::find(r.access_relations.begin(), r.access_relations.end(), rel.type) == r.access_relations.end()) continue;
        if ((rel.a == a && rel.b == b) || (rel.a == b && rel.b == a)) return true;
    }
    return false;
}

std::set<std::string> capitals_of(const GameState& s) {
    std::set<std::string> out;
    for (const world::Nation& n : s.campaign.nations)
        if (!n.capital.empty()) out.insert(n.capital);
    return out;
}

int place_of(const GameState& s, const MilitaryRules& r, const std::string& owner, const std::string& province) {
    const world::ProvinceState* p = s.campaign.state(province);
    if (!p) return 3;
    const std::string& holder = holder_of(*p);
    if (holder == owner) return 0;
    if (access(s, r, holder, owner)) return 1;
    if (at_war(s, holder, owner)) return 2;
    return 3;
}

// P1.2.7: the supply an army's attrition used at the close (GameState::supply_diagnostics), else `fallback`.
int supply_used(const GameState& s, std::uint64_t army, int fallback) {
    const auto it = s.supply_diagnostics.find("army:" + std::to_string(army));
    return it == s.supply_diagnostics.end() ? fallback : static_cast<int>(it->second);
}

int bucket_of(int supply) {
    if (supply >= 1000) return 0;
    if (supply >= 750) return 1;
    if (supply >= 500) return 2;
    if (supply >= 250) return 3;
    return 4;
}

Json counters_json(const MilitaryCounters& c) {
    Json j;
    j["men"] = {{"combat_loss", c.combat_loss},     {"attrition_loss", c.attrition_loss}, {"exposure_loss", c.exposure_loss}, {"reinforced", c.reinforced},
                {"recruited", c.recruited},         {"disbanded", c.disbanded},           {"unexplained_loss", c.unexplained_loss},
                {"unexplained_gain", c.unexplained_gain}};
    j["regiments"] = {{"raised", c.regiments_raised}, {"lost", c.regiments_lost}, {"disbanded", c.regiments_disbanded}};
    j["armies"] = {{"created", c.armies_created},
                   {"merged", c.armies_merged},
                   {"destroyed_battle", c.armies_destroyed_battle},
                   {"destroyed_attrition", c.armies_destroyed_attrition},
                   {"destroyed_exposure", c.armies_destroyed_exposure},
                   {"disbanded", c.armies_disbanded}};
    j["battles"] = {{"started", c.battles_started}, {"ended", c.battles_ended}, {"losses_counted", c.battle_losses}};
    j["sieges"] = {{"started", c.sieges_started},
                   {"by_owner_of_the_capital", c.sieges_by_owner},
                   {"won", c.sieges_won},
                   {"lifted", c.sieges_lifted},
                   {"ended_by_peace", c.sieges_ended_by_peace},
                   {"ended_other", c.sieges_ended_other},
                   {"days", c.siege_days},
                   {"days_suspended_battle", c.siege_days_suspended},
                   {"days_stalled", c.siege_days_stalled},
                   {"days_stalled_besiegers_below_garrison", c.siege_days_stalled_weak},
                   {"besieger_attrition_men", c.besieger_attrition},
                   {"besieger_combat_men", c.besieger_combat}};
    j["occupation"] = {{"dataset_controls_ended", c.dataset_controls_ended},
                       {"capitals_taken", c.capitals_taken},
                       {"capitals_freed_by_arms", c.capitals_freed_by_arms},
                       {"capitals_freed_by_peace", c.capitals_freed_by_peace},
                       {"provinces_occupied", c.provinces_occupied},
                       {"provinces_freed_by_arms", c.provinces_freed_by_arms},
                       {"provinces_freed_by_peace", c.provinces_freed_by_peace}};
    j["supply"] = {{"army_months", c.army_months},
                   {"army_months_short", c.army_months_short},
                   {"buckets_army_months", {c.supply_bucket[0], c.supply_bucket[1], c.supply_bucket[2], c.supply_bucket[3], c.supply_bucket[4]}},
                   {"buckets_men_months",
                    {c.supply_bucket_men[0], c.supply_bucket_men[1], c.supply_bucket_men[2], c.supply_bucket_men[3], c.supply_bucket_men[4]}},
                   {"army_months_enemy_land", c.army_months_enemy_land},
                   {"army_months_enemy_land_full_supply", c.army_months_enemy_land_full}};
    j["attrition_checks"] = {{"formula_mismatch", c.attrition_mismatch},
                             {"loss_at_full_supply", c.attrition_at_full_supply},
                             {"loss_off_close_of_month", c.attrition_off_close},
                             {"short_in_friendly_land", c.short_in_friendly_land}};
    j["by_place"] = {{"places", {"own", "access", "enemy", "other"}},
                     {"short_army_months", {c.short_by_place[0], c.short_by_place[1], c.short_by_place[2], c.short_by_place[3]}},
                     {"attrition_men", {c.attrition_by_place[0], c.attrition_by_place[1], c.attrition_by_place[2], c.attrition_by_place[3]}}};
    j["wars"] = {{"started", c.wars_started}, {"ended", c.wars_ended}};
    j["ai"] = {{"marches_on_enemy_capitals", c.capital_marches},
               {"of_which_below_garrison", c.capital_marches_weak},
               {"offensive_marches", c.offensive_marches},
               {"offensive_army_below_garrison", c.offensive_weak},
               {"offensive_together_below_garrison", c.offensive_weak_together},
               {"offensive_against_stronger_defenders", c.offensive_outmatched},
               {"sieges_started_below_garrison", c.sieges_started_weak},
               {"capital_advised", c.ai_advised},
               {"capital_deferred", c.ai_deferred},
               {"capital_discouraged", c.ai_discouraged},
               {"capital_gather_orders", c.ai_gather_orders}};
    j["forced_return"] = {{"started", c.returns_started},
                          {"ended", c.returns_ended},
                          {"army_days", c.return_days},
                          {"army_days_without_a_way", c.return_wait_days},
                          {"attrition_men", c.attrition_returning},
                          {"illegal_moves", c.illegal_moves},
                          {"moves_into_a_province_whose_holder_changed_that_day", c.moves_before_holder_changed}};
    j["third_party_control_days"] = c.third_party_control_days;
    j["never"] = {{"incoherent_occupation", c.incoherent_occupation},
                  {"incoherent_controller", c.incoherent_controller},
                  {"siege_without_besiegers", c.siege_without_besiegers},
                  {"teleports", c.teleports},
                  {"commander_errors", c.commander_errors},
                  {"army_errors", c.army_errors}};
    return j;
}

Json distribution(std::vector<int> v) {
    Json j;
    j["n"] = v.size();
    if (v.empty()) return j;
    std::sort(v.begin(), v.end());
    std::int64_t sum = 0;
    for (const int x : v) sum += x;
    const auto at = [&](double q) { return v[std::min(v.size() - 1, static_cast<std::size_t>(q * static_cast<double>(v.size())))]; };
    j["mean"] = static_cast<double>(sum) / static_cast<double>(v.size());
    j["min"] = v.front();
    j["p25"] = at(0.25);
    j["median"] = at(0.5);
    j["p75"] = at(0.75);
    j["p90"] = at(0.9);
    j["max"] = v.back();
    return j;
}

}  // namespace

void MilitaryCounters::add(const MilitaryCounters& o) {
    combat_loss += o.combat_loss;
    attrition_loss += o.attrition_loss;
    exposure_loss += o.exposure_loss;
    reinforced += o.reinforced;
    recruited += o.recruited;
    disbanded += o.disbanded;
    unexplained_loss += o.unexplained_loss;
    unexplained_gain += o.unexplained_gain;
    regiments_raised += o.regiments_raised;
    regiments_lost += o.regiments_lost;
    regiments_disbanded += o.regiments_disbanded;
    armies_created += o.armies_created;
    armies_merged += o.armies_merged;
    armies_destroyed_battle += o.armies_destroyed_battle;
    armies_destroyed_attrition += o.armies_destroyed_attrition;
    armies_destroyed_exposure += o.armies_destroyed_exposure;
    armies_disbanded += o.armies_disbanded;
    battles_started += o.battles_started;
    battles_ended += o.battles_ended;
    battle_losses += o.battle_losses;
    sieges_by_owner += o.sieges_by_owner;
    dataset_controls_ended += o.dataset_controls_ended;
    sieges_started += o.sieges_started;
    sieges_won += o.sieges_won;
    sieges_lifted += o.sieges_lifted;
    sieges_ended_by_peace += o.sieges_ended_by_peace;
    sieges_ended_other += o.sieges_ended_other;
    siege_days += o.siege_days;
    besieger_attrition += o.besieger_attrition;
    besieger_combat += o.besieger_combat;
    siege_days_suspended += o.siege_days_suspended;
    siege_days_stalled += o.siege_days_stalled;
    siege_days_stalled_weak += o.siege_days_stalled_weak;
    capitals_taken += o.capitals_taken;
    capitals_freed_by_arms += o.capitals_freed_by_arms;
    capitals_freed_by_peace += o.capitals_freed_by_peace;
    provinces_occupied += o.provinces_occupied;
    provinces_freed_by_arms += o.provinces_freed_by_arms;
    provinces_freed_by_peace += o.provinces_freed_by_peace;
    army_months += o.army_months;
    army_months_short += o.army_months_short;
    for (int i = 0; i < 5; ++i) {
        supply_bucket[i] += o.supply_bucket[i];
        supply_bucket_men[i] += o.supply_bucket_men[i];
    }
    army_months_enemy_land += o.army_months_enemy_land;
    army_months_enemy_land_full += o.army_months_enemy_land_full;
    attrition_mismatch += o.attrition_mismatch;
    attrition_at_full_supply += o.attrition_at_full_supply;
    attrition_off_close += o.attrition_off_close;
    short_in_friendly_land += o.short_in_friendly_land;
    for (int i = 0; i < 4; ++i) {
        short_by_place[i] += o.short_by_place[i];
        attrition_by_place[i] += o.attrition_by_place[i];
    }
    wars_started += o.wars_started;
    wars_ended += o.wars_ended;
    capital_marches += o.capital_marches;
    offensive_marches += o.offensive_marches;
    offensive_weak += o.offensive_weak;
    offensive_weak_together += o.offensive_weak_together;
    offensive_outmatched += o.offensive_outmatched;
    sieges_started_weak += o.sieges_started_weak;
    ai_advised += o.ai_advised;
    ai_deferred += o.ai_deferred;
    ai_discouraged += o.ai_discouraged;
    ai_gather_orders += o.ai_gather_orders;
    returns_started += o.returns_started;
    returns_ended += o.returns_ended;
    return_days += o.return_days;
    return_wait_days += o.return_wait_days;
    illegal_moves += o.illegal_moves;
    moves_before_holder_changed += o.moves_before_holder_changed;
    attrition_returning += o.attrition_returning;
    capital_marches_weak += o.capital_marches_weak;
    incoherent_occupation += o.incoherent_occupation;
    incoherent_controller += o.incoherent_controller;
    third_party_control_days += o.third_party_control_days;
    siege_without_besiegers += o.siege_without_besiegers;
    teleports += o.teleports;
    commander_errors += o.commander_errors;
    army_errors += o.army_errors;
}

MilitaryReport::MilitaryReport(const Simulation& sim, const MilitaryRules& rules, const EconomyRules* economy, const MovementGraph* graph)
    : rules_(rules), graph_(graph), economy_(economy) {
    const GameState& s = sim.state();
    months_ = s.months_run;
    years_ = s.years_run;
    start_day_ = s.today;
    clock_ = now_us();
    for (const auto& [id, a] : s.armies) {
        armies_[id] = {a.owner, a.province, a.order.destination, a.order.next, a.battle, a.commander, a.supply_permille, a.order.days_marched, a.men(), a.retreating,
                       in_forced_return(s, rules_, a), a.order.pace == MarchPace::Rest};
        tracks_[id].born = s.today;
        for (const Regiment& r : a.regiments) regiments_[r.id] = {r.men, r.max_men, id};
        ++start_armies_;
        start_regiments_ += static_cast<int>(a.regiments.size());
        start_men_ += a.men();
        had_army_[a.owner] = true;
    }
    for (const auto& [id, b] : s.battles) battles_[id] = {b.province, b.attacker, b.defender, b.start_day, b.attacker_losses + b.defender_losses};
    for (const auto& [id, p] : s.campaign.provinces) {
        controllers_[id] = p.controller == p.owner ? "" : p.controller;
        if (!controllers_[id].empty() && !at_war(s, p.controller, p.owner)) dataset_controllers_[id] = p.controller;
    }
    for (const auto& [id, o] : s.occupations)
        if (o.fortified)
            if (const world::ProvinceState* p = s.campaign.state(id)) sieges_[id] = {o.tag, holder_of(*p), s.today, o.progress};
    for (const world::Relation& r : s.campaign.relations)
        if (r.type == "war") wars_.emplace(pair_key(r.a, r.b), War{s.today, s.today, 0});
    capitals_ = capitals_of(s);
    states_snapshot(s, 0);
}

void MilitaryReport::example(const std::string& kind, const std::string& what) {
    if (++example_counts_[kind] <= 12) examples_[kind].push_back(what);
}

void MilitaryReport::note(std::vector<std::string>& list, const std::string& what) const {
    if (list.size() < 40) list.push_back(what);
}

void MilitaryReport::end_army(std::uint64_t id, const char* how) {
    ++armies_end_[how];
    if (const auto t = tracks_.find(id); t != tracks_.end()) {
        if (t->second.state == "forced_return_no_way") ++waiting_[std::string("ended_while_waiting:") + how];  // P1.2.8
        if (!t->second.state.empty()) {
            ClassTally& k = classes_[t->second.state];
            k.longest = std::max(k.longest, t->second.state_run);
            ++k.runs;
        }
        idle_max_.push_back(std::max(t->second.max_idle_run, t->second.idle_run));
        short_max_.push_back(std::max(t->second.max_short_run, t->second.short_run));
        enemy_max_.push_back(std::max(t->second.max_enemy_run, t->second.enemy_run));
        stuck_max_.push_back(std::max(t->second.max_stuck_run, t->second.stuck_run));
        tracks_.erase(t);
    }
}

void MilitaryReport::observe(const Simulation& sim) {
    const GameState& s = sim.state();
    const int day = s.today;
    const bool close = s.months_run != months_;
    const std::string date = format_iso(s.date());
    MilitaryCounters& c = now();

    // --- today's picture --------------------------------------------------------------------
    std::map<std::uint64_t, RegimentPicture> regs;
    std::map<std::uint64_t, ArmyPicture> arms;
    std::map<std::string, int> regiments_by_owner;
    for (const auto& [id, a] : s.armies) {
        arms[id] = {a.owner, a.province, a.order.destination, a.order.next, a.battle, a.commander, a.supply_permille, a.order.days_marched, a.men(), a.retreating,
                    in_forced_return(s, rules_, a), a.order.pace == MarchPace::Rest};
        regiments_by_owner[a.owner] += static_cast<int>(a.regiments.size());
        bool bad = a.regiments.empty() || !s.campaign.nation(a.owner) || !s.campaign.state(a.province) || a.supply_permille < 0 || a.supply_permille > 1000;
        for (const Regiment& r : a.regiments) {
            regs[r.id] = {r.men, r.max_men, id};
            bad = bad || r.men < 0 || r.men > r.max_men;
        }
        if (bad) {
            ++c.army_errors;
            example("army_invalid", date + " army " + std::to_string(id) + " of " + a.owner + ": invalid (no regiments, owner, province, supply or men)");
        }
    }

    // --- P1.3.3: no army moves but along a land border, one province a day -----------------------
    if (graph_)
        for (const auto& [id, a] : arms) {
            const auto was = armies_.find(id);
            if (was == armies_.end() || was->second.province == a.province) continue;
            const int from = graph_->index(was->second.province), to = graph_->index(a.province);
            const auto next = from >= 0 ? graph_->neighbours(from) : std::vector<int>{};
            if (from < 0 || to < 0 || std::find(next.begin(), next.end(), to) == next.end()) {
                ++c.teleports;
                example("teleport", date + " army " + std::to_string(id) + " of " + a.owner + " from " + was->second.province + " to " + a.province);
            }
        }

    // --- armies that went, and how ----------------------------------------------------------
    std::map<std::uint64_t, std::string> fate;  // battle | attrition | disbanded | merged
    std::set<std::uint64_t> starved;            // destroyed by attrition today (its log)
    std::set<std::uint64_t> froze;  // E4.3
    // Battles of the day from the log: a battle can begin and end within one day, unseen in s.battles.
    std::set<std::string> fought_in;
    const auto word_after = [](const std::string& text, const std::string& lead) {
        const auto from = text.find(lead);
        if (from == std::string::npos) return std::string{};
        const auto start = from + lead.size();
        return text.substr(start, text.find_first_of(" :(", start) - start);
    };
    for (auto it = s.log.rbegin(); it != s.log.rend() && it->day == day; ++it) {
        if (it->kind == "army_destroyed" && it->text.find("consumato dal freddo o dal caldo") != std::string::npos) {
            const auto from = it->text.find("esercito ") + 9;
            froze.insert(std::stoull(it->text.substr(from, it->text.find(' ', from) - from)));  // E4.3
        }
        if (it->kind == "army_destroyed" && it->text.find("consumato dal logoramento") != std::string::npos) {
            const auto from = it->text.find("esercito ") + 9;
            starved.insert(std::stoull(it->text.substr(from, it->text.find(' ', from) - from)));
        } else if (it->kind == "army_destroyed") {
            fought_in.insert(word_after(it->text, " distrutto a "));
        } else if (it->kind == "battle_started") {
            fought_in.insert(word_after(it->text, "battaglia a "));
        } else if (it->kind == "battle_won") {
            fought_in.insert(word_after(it->text, "battaglia di "));
            ++c.battles_ended;
            // "battaglia di P (N giorni): ...": how long it lasted.
            if (const auto open = it->text.find(" ("); open != std::string::npos && open + 2 < it->text.size() &&
                                                       std::isdigit(static_cast<unsigned char>(it->text[open + 2])))
                battle_days_.push_back(std::stoi(it->text.substr(open + 2)));
            const auto at = it->text.find("perdite ");
            if (at != std::string::npos) {
                const std::string rest = it->text.substr(at + 8);
                const auto against = rest.find(" contro ");
                if (against != std::string::npos) c.battle_losses += std::stoll(rest.substr(0, against)) + std::stoll(rest.substr(against + 8));
            }
        }
    }
    for (const auto& [id, pa] : armies_) {
        if (arms.count(id)) continue;
        bool merged = false;
        for (const auto& [rid, rp] : regiments_)
            if (rp.army == id && regs.count(rid)) merged = true;
        std::string how = merged ? "merged" : pa.battle != 0 || fought_in.count(pa.province) ? "battle" : starved.count(id) ? "attrition" : froze.count(id) ? "exposure" : "disbanded";
        fate[id] = how;
        if (how == "merged") ++c.armies_merged;
        else if (how == "battle") ++c.armies_destroyed_battle;
        else if (how == "attrition") ++c.armies_destroyed_attrition;
        else if (how == "exposure") ++c.armies_destroyed_exposure;
        else ++c.armies_disbanded;
        end_army(id, how.c_str());
    }
    for (const auto& [id, a] : arms)
        if (!armies_.count(id)) {
            ++c.armies_created;
            tracks_[id].born = day;
        }

    // --- men, regiment by regiment -----------------------------------------------------------
    const std::int64_t attrition = rules_.supply.attrition_monthly;
    for (const auto& [rid, p] : regiments_) {
        const auto pa = armies_.find(p.army);
        const std::string owner = pa != armies_.end() ? pa->second.owner : "";
        bool fought = pa != armies_.end() && (pa->second.battle != 0 || fought_in.count(pa->second.province));
        const auto now_r = regs.find(rid);
        if (now_r != regs.end()) {
            const ArmyPicture& ca = arms.at(now_r->second.army);
            fought = fought || ca.battle != 0 || fought_in.count(ca.province);
            const int d = now_r->second.men - p.men;
            if (d < 0) {
                const int loss = -d;
                // P1.3.2: standing in a capital its state besieges.
                const auto siege = s.occupations.find(ca.province);
                const bool besieging = siege != s.occupations.end() && siege->second.fortified && siege->second.tag == ca.owner;
                if (fought) {
                    c.combat_loss += loss;
                    if (besieging) c.besieger_combat += loss;
                    losses_by_state_[owner].first += loss;
                } else if (const int used = close ? supply_used(s, p.army, ca.supply) : 1000; close && used < 1000) {
                    // P1.2.7: the supply its attrition used (that of the army it was in at the close; a
                    // merge or a peace later that day changes what the end of the day shows).
                    c.attrition_loss += loss;
                    if (besieging) c.besieger_attrition += loss;
                    c.attrition_by_place[place_of(s, rules_, ca.owner, ca.province)] += loss;
                    attrition_today_[now_r->second.army] += loss;  // P1.2.6
                    if (const auto tr = tracks_.find(p.army); tr != tracks_.end() && tr->second.state == "forced_return_no_way") waiting_["attrition_while_waiting"] += loss;
                    if (ca.returning) c.attrition_returning += loss;
                    losses_by_state_[owner].second += loss;
                    const std::int64_t share = attrition * (1000 - used) / 1000;
                    if (loss != static_cast<int>(static_cast<std::int64_t>(p.men) * share / 1000)) {
                        ++c.attrition_mismatch;
                        example("attrition_mismatch", date + " regiment " + std::to_string(rid) + ": attrition " + std::to_string(loss) + " of " + std::to_string(p.men) +
                                            " men at supply " + std::to_string(used));
                    }
                } else if (const auto x = s.armies.find(now_r->second.army); x != s.armies.end() && x->second.exposure.last_loss_day == s.today) {
                    c.exposure_loss += loss;  // E4.3: a cause of its own, in the journal of its army
                } else {
                    c.unexplained_loss += loss;
                    if (close) ++c.attrition_at_full_supply;
                    else ++c.attrition_off_close;
                    example("unexplained_loss", date + " regiment " + std::to_string(rid) + " of army " + std::to_string(now_r->second.army) + " (" + owner + "), in " + ca.province +
                                                     ", supply " + std::to_string(ca.supply) + (ca.retreating ? ", retreating" : "") + (ca.destination.empty() ? "" : ", marching") +
                                                     (pa != armies_.end() && pa->second.retreating ? ", was retreating" : "") + ": " + std::to_string(loss) + " of " +
                                                     std::to_string(p.men) + " men lost with no battle" +
                                        (close ? " at full supply" : " outside the close of the month"));
                }
            } else if (d > 0) {
                if (close) c.reinforced += d;
                else {
                    c.unexplained_gain += d;
                    example("unexplained_gain", date + " regiment " + std::to_string(rid) + ": " + std::to_string(d) + " men gained outside the close of the month");
                }
            }
        } else {
            const auto f = fate.find(p.army);
            const std::string how = f != fate.end() ? f->second : fought ? "battle" : "regiment";
            if (how == "battle" || fought) {
                c.combat_loss += p.men;
                losses_by_state_[owner].first += p.men;
                ++c.regiments_lost;
            } else if (how == "attrition") {
                c.attrition_loss += p.men;
                losses_by_state_[owner].second += p.men;
                ++c.regiments_lost;
            } else if (const auto x = s.armies.find(p.army); how == "exposure" || (how == "regiment" && x != s.armies.end() && x->second.exposure.last_loss_day == s.today)) {
                c.exposure_loss += p.men;  // E4.3: its last men went to the cold or the heat
                ++c.regiments_lost;
            } else if (how == "disbanded") {
                c.disbanded += p.men;
                ++c.regiments_disbanded;
            } else {  // a regiment gone from an army still there, not fighting
                c.unexplained_loss += p.men;
                example("regiment_gone", date + " regiment " + std::to_string(rid) + " gone from army " + std::to_string(p.army) + " with " + std::to_string(p.men) + " men");
            }
        }
    }
    for (const auto& [rid, r] : regs)
        if (!regiments_.count(rid)) {
            c.recruited += r.men;
            ++c.regiments_raised;
        }

    // --- states that lost their last regiment --------------------------------------------------
    for (auto& [tag, had] : had_army_) {
        const bool has = regiments_by_owner.count(tag) > 0;
        if (had && !has) ++lost_all_[tag];
        had = has;
    }
    for (const auto& [tag, n] : regiments_by_owner) had_army_[tag] = n > 0;

    // --- wars ------------------------------------------------------------------------------------
    std::set<std::string> at_war_now, warring;
    for (const world::Relation& r : s.campaign.relations)
        if (r.type == "war") {
            const std::string key = pair_key(r.a, r.b);
            at_war_now.insert(key);
            warring.insert(r.a);
            warring.insert(r.b);
            if (!wars_.count(key)) {
                wars_.emplace(key, War{day, day, 0});
                ++c.wars_started;
            }
        }
    for (auto it = wars_.begin(); it != wars_.end();) {
        if (at_war_now.count(it->first)) {
            ++it;
            continue;
        }
        ++c.wars_ended;
        war_days_.push_back(day - it->second.start);
        war_gaps_.push_back(std::max(it->second.max_gap, day - it->second.last_activity));
        it = wars_.erase(it);
    }
    const auto active = [&](const std::string& a, const std::string& b) {
        const auto w = wars_.find(pair_key(a, b));
        if (w == wars_.end()) return;
        w->second.max_gap = std::max(w->second.max_gap, day - w->second.last_activity);
        w->second.last_activity = day;
    };
    const auto war_between = [&](const std::string& a, const std::string& b) { return at_war_now.count(pair_key(a, b)) > 0; };

    // --- battles -----------------------------------------------------------------------------
    std::set<std::string> battle_provinces;
    for (const auto& [id, b] : s.battles) {
        battle_provinces.insert(b.province);
        if (!battles_.count(id)) ++c.battles_started;
        battles_[id] = {b.province, b.attacker, b.defender, b.start_day, b.attacker_losses + b.defender_losses};
        active(b.attacker, b.defender);
    }
    for (auto it = battles_.begin(); it != battles_.end();) {
        if (s.battles.count(it->first)) {
            ++it;
            continue;
        }
        it = battles_.erase(it);
    }
    for (const std::string& province : fought_in) {  // the sides of the day's battles: activity of their war
        std::set<std::string> owners;
        for (const auto& [aid, a] : arms)
            if (a.province == province) owners.insert(a.owner);
        for (const auto& [aid, a] : armies_)
            if (a.province == province) owners.insert(a.owner);
        for (const std::string& x : owners)
            for (const std::string& y : owners)
                if (x < y) active(x, y);
    }

    // --- control of the provinces ----------------------------------------------------------------
    if (close) capitals_ = capitals_of(s);
    const std::set<std::string>& capitals = capitals_;
    for (const auto& [id, p] : s.campaign.provinces) {
        const std::string ctrl = p.controller == p.owner ? "" : p.controller;
        std::string& before = controllers_[id];
        const bool capital = capitals.count(id) > 0;
        if (ctrl != before) {
            if (!before.empty()) {
                const bool by_arms = war_between(before, p.owner);
                if (capital) ++(by_arms ? c.capitals_freed_by_arms : c.capitals_freed_by_peace);
                else ++(by_arms ? c.provinces_freed_by_arms : c.provinces_freed_by_peace);
                active(before, p.owner);
            }
            if (!ctrl.empty()) {
                ++(capital ? c.capitals_taken : c.provinces_occupied);
                active(ctrl, p.owner);
            }
            before = ctrl;
        }
        if (const auto d = dataset_controllers_.find(id); d != dataset_controllers_.end() && d->second != ctrl) {
            ++c.dataset_controls_ended;
            example("dataset_control_ended", date + " " + id + " (" + p.owner + "): the control of " + d->second + " from the data ends, now " + (ctrl.empty() ? "the owner" : ctrl));
            dataset_controllers_.erase(d);
        }
        const bool third_party = !ctrl.empty() && !war_between(ctrl, p.owner) && !dataset_controllers_.count(id);
        if (const auto t = third_party_.find(id); t != third_party_.end() && (!third_party || t->second.first != ctrl)) {
            third_party_days_.push_back(day - t->second.second);
            third_party_.erase(t);
        }
        if (third_party && !third_party_.count(id)) third_party_[id] = {ctrl, day};
        // The same province, by the rules and with its history (a diagnostic: it changes nothing).
        const auto open = control_open_.find(id);
        if (open != control_open_.end() && open->second.controller != ctrl) {
            control_closed_.push_back(open->second);
            control_open_.erase(open);
        }
        if (!ctrl.empty()) {
            const ControlClass k = classify_control(s, id, p, dataset_controllers_.count(id) > 0);
            if (k == ControlClass::ThirdPartyInWar) ++c.third_party_control_days;
            if (k == ControlClass::StaleAfterPeace || k == ControlClass::Incoherent || k == ControlClass::Unclassified) {
                ++c.incoherent_controller;
                example("incoherent_controller", date + " " + id + " held by " + ctrl + ", owned by " + p.owner + ": " + to_string(k));
            }
            auto [it, fresh] = control_open_.try_emplace(id);
            ControlSpan& span = it->second;
            if (fresh) {
                span.province = id;
                span.owner = p.owner;
                span.controller = ctrl;
                span.first_day = day;
                if (const auto from = s.taken_from.find(id); from != s.taken_from.end()) span.from = from->second;
                if (const auto h = s.province_history.find(id); h != s.province_history.end() && !h->second.changes.empty()) {
                    const ProvinceChange& last = h->second.changes.back();
                    span.started_by = last.kind + " " + last.from + " -> " + last.to + " on day " + std::to_string(last.day);
                }
                span.owner_ally = access_relation_for_report(s, rules_, ctrl, p.owner);
                for (const world::Relation& w : s.campaign.relations) span.wars_at_start += w.type == "war" ? 1 : 0;
            }
            span.last_day = day;
            const auto index = static_cast<std::size_t>(k);
            ++span.days[index];
            ++control_days_[index];
            if (control_first_day_[index] == 0) control_first_day_[index] = day;
        }
    }
    for (const world::Relation& w : s.campaign.relations) control_war_days_ += w.type == "war" ? 1 : 0;

    // --- sieges and occupations going on ---------------------------------------------------------
    for (const auto& [id, o] : s.occupations) {
        const world::ProvinceState* p = s.campaign.state(id);
        if (!p) continue;
        const std::string& holder = holder_of(*p);
        if (!war_between(o.tag, holder)) {
            ++c.incoherent_occupation;
            example("incoherent_occupation", date + " " + id + ": occupation by " + o.tag + " of a province of " + holder + ", not at war");
        }
        if (!o.fortified) continue;
        auto sg = sieges_.find(id);
        if (sg == sieges_.end() || sg->second.tag != o.tag) {
            ++c.sieges_started;
            {  // P1.2.5: begun with enough besiegers for the garrison?
                std::int64_t besiegers = 0;
                for (const auto& [aid, x] : arms)
                    if (x.province == id && !x.retreating && war_between(x.owner, holder)) besiegers += x.men;
                if (besiegers < garrison_of(s, rules_, id)) ++c.sieges_started_weak;
            }
            if (o.tag == p->owner) {
                ++c.sieges_by_owner;
                example("siege_by_owner", date + " " + id + ": " + o.tag + " besieges its own capital, held by " + holder);
            }
            Siege fresh{o.tag, holder, day, o.progress};
            fresh.level = fortification_level(s, rules_, id);
            for (const auto& [aid, x] : arms)
                if (x.province == id && x.owner == o.tag && !x.retreating) fresh.men_start += x.men;
            fresh.men_last = fresh.men_start;
            fresh.garrison_start = fresh.garrison_last = garrison_of(s, rules_, id);
            fresh.garrison_full = full_garrison_of(s, rules_, id);
            sieges_[id] = fresh;
            active(o.tag, holder);
            continue;
        }
        Siege& g = sg->second;
        ++c.siege_days;
        {  // P1.3.3: the besiegers of its state, their supply, enemies and battles there, the garrison left.
            std::int64_t men = 0, supply_weighted = 0;
            bool enemy = false;
            for (const auto& [aid, a] : arms) {
                if (a.province != id || a.retreating) continue;
                if (a.owner == g.tag) {
                    men += a.men;
                    supply_weighted += static_cast<std::int64_t>(a.supply) * a.men;
                } else if (war_between(a.owner, g.tag)) {
                    enemy = true;
                }
            }
            g.men_last = men;
            g.garrison_last = garrison_of(s, rules_, id);
            if (men > 0) {
                const int supply = static_cast<int>(supply_weighted / men);
                g.supply_sum += supply;
                ++g.supply_days;
                g.supply_min = std::min(g.supply_min, supply);
            }
            g.enemy_days += enemy ? 1 : 0;
            g.battle_days += battle_provinces.count(id) || fought_in.count(id) ? 1 : 0;
            g.blockade_days = o.blockade_days;
            if (men < g.garrison_last) ++g.below_garrison_days;
            if ((day - g.start) % 30 == 0) g.garrison_samples.push_back(g.garrison_last);
            if (g.surrender_day < 0 && g.garrison_full > 0 && rules_.sieges.fortification.enabled &&
                static_cast<std::int64_t>(g.garrison_last) * 1000 <= static_cast<std::int64_t>(g.garrison_full) * rules_.sieges.fortification.surrender_share)
                g.surrender_day = day - g.start;
        }
        std::int64_t besiegers = 0;
        for (const auto& [aid, a] : arms)
            if (a.province == id && !a.retreating && war_between(a.owner, holder)) besiegers += a.men;
        if (besiegers == 0) {
            ++c.siege_without_besiegers;
            example("siege_without_besiegers", date + " " + id + ": siege by " + o.tag + " with no besieger there");
        }
        if (o.progress > g.progress) {
            g.max_run = std::max(g.max_run, g.run);
            g.run = 0;
            active(o.tag, holder);
        } else if (battle_provinces.count(id)) {
            ++g.suspended;
            ++c.siege_days_suspended;
        } else {
            ++g.stalled;
            ++g.run;
            ++c.siege_days_stalled;
            if (besiegers < garrison_of(s, rules_, id)) {
                ++g.weak;
                ++c.siege_days_stalled_weak;
            }
        }
        g.progress = o.progress;
    }
    for (auto it = sieges_.begin(); it != sieges_.end();) {
        const auto o = s.occupations.find(it->first);
        if (o != s.occupations.end() && o->second.fortified && o->second.tag == it->second.tag) {
            ++it;
            continue;
        }
        const Siege& g = it->second;
        const world::ProvinceState* p = s.campaign.state(it->first);
        const int days = day - g.start;
        std::string result;
        if (p && (p->controller == g.tag || (p->owner == g.tag && p->controller.empty()))) {
            result = "won";
            ++c.sieges_won;
            won_days_.push_back(days);
        } else if (!war_between(g.tag, g.holder)) {
            result = "peace";
            ++c.sieges_ended_by_peace;
        } else {
            bool there = false;
            for (const auto& [aid, a] : arms)
                if (a.province == it->first && war_between(a.owner, g.holder) && !a.retreating && a.destination.empty()) there = true;
            result = there ? "other" : "lifted";
            ++(there ? c.sieges_ended_other : c.sieges_lifted);
            if (!there) lifted_days_.push_back(days);
            // P1.3.3: why. The besiegers of yesterday (the armies of its state there, not retreating):
            // what became of the largest of them decides; the province changing hands first.
            Interruption x;
            x.province = it->first;
            x.besieger = g.tag;
            x.holder = g.holder;
            x.start = g.start;
            x.end = day;
            x.level = g.level;
            x.progress = g.progress;
            x.men_start = g.men_start;
            x.men_end = g.men_last;
            x.garrison_start = g.garrison_start;
            x.garrison_end = g.garrison_last;
            x.supply_mean = g.supply_days > 0 ? static_cast<int>(g.supply_sum / g.supply_days) : 1000;
            x.supply_min = g.supply_min;
            x.enemy_days = g.enemy_days;
            for (const auto& [aid, a] : arms)
                if (a.province == it->first && !a.retreating && war_between(a.owner, g.tag)) {
                    ++x.enemy_days;
                    break;
                }
            // The day it ended counts too: a relief can arrive, fight and win within it.
            x.battle_days = g.battle_days + (battle_provinces.count(it->first) || fought_in.count(it->first) ? 1 : 0);
            x.blockade_days = g.blockade_days;
            x.player = g.tag == s.player;
            std::uint64_t largest = 0;
            std::int64_t most = -1;
            for (const auto& [aid, a] : armies_)
                if (a.province == it->first && a.owner == g.tag && !a.retreating && a.men > most) {
                    most = a.men;
                    largest = aid;
                }
            const std::string now_holder = p ? holder_of(*p) : std::string{};
            if (now_holder != g.holder) x.cause = "holder_changed";
            else if (largest == 0) x.cause = "no_besieger_yesterday";
            else if (const auto f = fate.find(largest); f != fate.end())
                x.cause = f->second == "battle" ? "destroyed_in_battle" : f->second == "attrition" ? "destroyed_by_attrition" : f->second == "merged" ? "merged_away" : "disbanded";
            else if (const auto now = arms.find(largest); now != arms.end()) {
                const ArmyPicture& a = now->second;
                if (a.retreating) x.cause = "retreated_after_battle";
                else if (a.returning) x.cause = "forced_return";
                else if (a.province != it->first || !a.destination.empty()) x.cause = x.player ? "ordered_away_by_player" : "ordered_away_by_ai";
                else if (a.battle != 0) x.cause = "fighting";
                else x.cause = "other";
            } else {
                x.cause = "other";
            }
            if (there && x.cause == "other") x.cause = "others_there";
            ++interruption_causes_[x.cause];
            interruptions_.push_back(std::move(x));
        }
        {  // P1.3.4: the record of the siege, whatever its end
            SiegeRecord rec;
            rec.province = it->first;
            rec.besieger = g.tag;
            rec.holder = g.holder;
            rec.result = result;
            rec.start = g.start;
            rec.end = day;
            rec.level = g.level;
            rec.progress = g.progress;
            rec.garrison_full = g.garrison_full;
            rec.garrison_end = g.garrison_last;
            rec.blockade_days = g.blockade_days;
            rec.below_garrison_days = g.below_garrison_days;
            rec.surrender_day = g.surrender_day;
            rec.battle_days = g.battle_days + (battle_provinces.count(it->first) || fought_in.count(it->first) ? 1 : 0);
            rec.men_start = g.men_start;
            rec.men_end = g.men_last;
            rec.garrison_samples = g.garrison_samples;
            siege_log_.push_back(std::move(rec));
        }
        if (days >= 365 || std::max(g.max_run, g.run) >= 180 || result == "other")
            note(long_sieges_, it->first + " by " + g.tag + " against " + g.holder + " from " + format_iso(from_serial(g.start)) + ": " + std::to_string(days) +
                                   " days, " + std::to_string(g.stalled) + " without progress (" + std::to_string(g.weak) + " with fewer besiegers than the garrison, " +
                                   "longest run " + std::to_string(std::max(g.max_run, g.run)) + "), " + std::to_string(g.suspended) + " in battle; " + result +
                                   " at " + std::to_string(g.progress / 10) + "%");
        it = sieges_.erase(it);
    }

    // --- P1.3.4: what the armies at war did today --------------------------------------------------
    {
        int in_sieges = 0;
        for (const auto& [aid, a] : arms) {
            if (a.retreating || !s.campaign.nation(a.owner) || enemies_of(s, a.owner).empty()) continue;
            std::string what = !a.destination.empty() ? "marching" : a.battle != 0 ? "fighting" : "other";
            if (what == "other")
                if (const auto o = s.occupations.find(a.province); o != s.occupations.end() && o->second.tag == a.owner) {
                    if (!o->second.fortified) {
                        what = "occupying";
                    } else {
                        std::int64_t men = 0;
                        for (const auto& [bid, b] : arms)
                            if (b.province == a.province && b.owner == a.owner && !b.retreating) men += b.men;
                        what = men >= garrison_of(s, rules_, a.province) ? "besieging" : "blockading";
                        ++in_sieges;
                    }
                }
            ++war_army_days_[what];
        }
        most_armies_in_sieges_ = std::max(most_armies_in_sieges_, in_sieges);
    }

    // --- armies: idle at war, stuck, marches on capitals -------------------------------------------
    for (const auto& [id, a] : arms) {
        ArmyTrack& t = tracks_[id];
        // P1.2.3: forced return, and whether every move was allowed.
        if (a.returning) {
            if (!t.in_return) {
                t.in_return = true;
                t.return_start = day;
                ++c.returns_started;
                const world::ProvinceState* p = s.campaign.state(a.province);
                example("return_started", date + " army " + std::to_string(id) + " of " + a.owner + " in " + a.province +
                                              (p ? " (owner " + p->owner + ", held by " + holder_of(*p) + ")" : "") + ", " + std::to_string(a.men) + " men" +
                                              (a.destination.empty() ? ", no order" : ", order to " + a.destination));
            }
            ++c.return_days;
            if (a.destination.empty()) {
                ++c.return_wait_days;
                if (++t.wait_run == 365) {
                    const world::ProvinceState* p = s.campaign.state(a.province);
                    example("return_waiting_a_year", date + " army " + std::to_string(id) + " of " + a.owner + " in " + a.province +
                                                         (p ? " (held by " + holder_of(*p) + ")" : "") + ": a year in forced return with no way home, " +
                                                         std::to_string(a.men) + " men");
                }
            } else {
                t.wait_run = 0;
            }
        } else if (t.in_return) {
            ++c.returns_ended;
            return_done_days_.push_back(day - t.return_start);
            t.in_return = false;
            t.wait_run = 0;
        }
        if (const auto before = armies_.find(id); !close && before != armies_.end() && before->second.province != a.province) {
            bool allowed = can_enter(s, rules_, a.owner, a.province);
            if (!allowed && before->second.returning) {  // the right of return: the lands of a truce
                const world::ProvinceState* p = s.campaign.state(a.province);
                const std::string holder = p ? holder_of(*p) : std::string{};
                for (const Truce& tr : s.truces)
                    if (tr.until > s.today && ((tr.a == a.owner && tr.b == holder) || (tr.b == a.owner && tr.a == holder))) allowed = true;
                allowed = allowed || (!holder.empty() && access(s, rules_, holder, a.owner));
            }
            // P1.2.7: the march checks the way before it moves; an occupation completed later that day
            // can change who holds the province: then the entry was allowed when it was made.
            bool changed_today = false;
            if (const auto h = s.province_history.find(a.province); h != s.province_history.end())
                for (const ProvinceChange& ch : h->second.changes)
                    if (ch.kind == "controller" && ch.day == s.today) changed_today = true;
            if (!allowed && changed_today) {
                ++c.moves_before_holder_changed;
            } else if (!allowed) {
                ++c.illegal_moves;
                example("illegal_move", date + " army " + std::to_string(id) + " of " + a.owner + " entered " + a.province + " from " + before->second.province +
                                            (before->second.returning ? " (in forced return)" : ""));
            }
        }
        const auto pa = armies_.find(id);
        const bool idle = warring.count(a.owner) && a.destination.empty() && a.battle == 0 && !a.retreating;
        if (idle) {
            if (++t.idle_run == 730) {
                const world::ProvinceState* p = s.campaign.state(a.province);
                example("idle_at_war_two_years", date + " army " + std::to_string(id) + " of " + a.owner + " standing in " + a.province +
                                                     (p ? " (owner " + p->owner + ", held by " + holder_of(*p) + ")" : "") + " for two years at war, " +
                                                     std::to_string(a.men) + " men");
            }
        } else {
            t.max_idle_run = std::max(t.max_idle_run, t.idle_run);
            t.idle_run = 0;
        }
        const bool stuck = pa != armies_.end() && !a.destination.empty() && a.battle == 0 && a.province == pa->second.province && a.next == pa->second.next &&
                           a.days_marched == pa->second.days_marched && !a.resting;  // E4.2: a halt is a choice, not a stuck march
        if (stuck) ++t.stuck_run;
        else {
            t.max_stuck_run = std::max(t.max_stuck_run, t.stuck_run);
            t.stuck_run = 0;
        }
        if (!a.destination.empty() && (pa == armies_.end() || pa->second.destination != a.destination) && capitals.count(a.destination) &&
            fortified(s, rules_, a.destination)) {
            if (const world::ProvinceState* p = s.campaign.state(a.destination); p && war_between(a.owner, holder_of(*p))) {
                ++c.capital_marches;
                if (a.men < garrison_of(s, rules_, a.destination)) ++c.capital_marches_weak;
                if (p->owner != a.owner) {  // P1.2.5: offensive (not freeing one's own capital)
                    const std::string holder = holder_of(*p);
                    const std::int64_t garrison = garrison_of(s, rules_, a.destination);
                    std::int64_t men = 0, power = 0, defence = 0;
                    for (const auto& [oid, x] : s.armies) {
                        if (x.retreating) continue;
                        const bool friend_ = x.owner == a.owner || access(s, rules_, x.owner, a.owner);
                        if (friend_ && war_between(x.owner, holder) && (x.province == a.destination || x.order.destination == a.destination)) {
                            men += x.men();
                            power += army_power(s, rules_, x, false);
                        } else if (x.province == a.destination && war_between(x.owner, a.owner)) {
                            defence += army_power(s, rules_, x, true);
                        }
                    }
                    ++c.offensive_marches;
                    c.offensive_weak += a.men < garrison ? 1 : 0;
                    c.offensive_weak_together += men < garrison ? 1 : 0;
                    c.offensive_outmatched += defence > power ? 1 : 0;
                }
            }
        }
    }

    // --- P1.2.8: the class of every army today, how long it has been in it ------------------------
    for (const auto& [id, a] : arms) {
        ArmyTrack& t = tracks_[id];
        const world::ProvinceState* p = s.campaign.state(a.province);
        const std::string holder = p ? holder_of(*p) : std::string{};
        const bool friendly = !holder.empty() && (holder == a.owner || access(s, rules_, holder, a.owner));
        const bool enemy_land = !holder.empty() && war_between(a.owner, holder);
        std::string cls;
        if (a.battle != 0) cls = "in_battle";
        else if (a.retreating) cls = "retreating";
        else if (a.returning) cls = a.destination.empty() ? "forced_return_no_way" : "forced_return_marching";
        else if (!a.destination.empty() && t.stuck_run > 0) cls = "order_not_advancing";
        else if (!a.destination.empty()) cls = warring.count(a.owner) ? "at_war_marching" : "at_peace_marching";
        else if (holder.empty()) cls = "standing_in_land_of_no_state";
        else if (enemy_land) cls = "at_war_in_enemy_land";  // occupying, besieging or holding
        else if (!friendly) cls = "standing_in_neutral_land";  // cannot be: such an army is in forced return
        else cls = warring.count(a.owner) ? "at_war_standing_at_home" : "at_peace_at_home";
        if (cls != t.state) {
            if (!t.state.empty()) {
                ClassTally& k = classes_[t.state];
                k.longest = std::max(k.longest, t.state_run);
                ++k.runs;
                if (t.state == "forced_return_no_way" && cls == "forced_return_marching") ++waiting_["resumed_the_march"];
                if (t.state == "forced_return_no_way" && cls != "forced_return_marching") ++waiting_["left_waiting:" + cls];
            }
            t.state = cls;
            t.state_run = 0;
        }
        ++t.state_run;
        ++classes_[cls].army_days;
        if (cls == "forced_return_no_way" && (t.state_run == 30 || t.state_run == 365)) example("no_way_home_" + std::to_string(t.state_run) + "_days", describe_stuck(s, id, t.state_run));
    }

    // --- commanders ----------------------------------------------------------------------------
    for (const auto& [cid, cm] : s.commanders)
        if (cm.army != 0) {
            const auto a = arms.find(cm.army);
            if (a == arms.end() || a->second.commander != cid) {
                ++c.commander_errors;
                example("commander", date + " commander " + std::to_string(cid) + " assigned to army " + std::to_string(cm.army) + " that does not have him");
            }
        }
    for (const auto& [id, a] : arms)
        if (a.commander != 0) {
            const auto cm = s.commanders.find(a.commander);
            if (cm == s.commanders.end() || cm->second.army != id) {
                ++c.commander_errors;
                example("commander", date + " army " + std::to_string(id) + " has commander " + std::to_string(a.commander) + " who is not assigned to it");
            }
        }

    // P1.2.5: what the AI decided today (its counts are not saved: after a load they start again).
    for (const auto& [kind, n] : s.ai_diagnostics) {
        const std::int64_t before = diagnostics_.count(kind) && diagnostics_[kind] <= n ? diagnostics_[kind] : 0;
        const std::int64_t d = n - before;
        if (kind == "capital_advised") c.ai_advised += d;
        else if (kind == "capital_deferred") c.ai_deferred += d;
        else if (kind == "capital_discouraged") c.ai_discouraged += d;
        else if (kind == "capital_gather_orders") c.ai_gather_orders += d;
        else if (kind.rfind("war_army_months:", 0) == 0 && d > 0) ai_reasons_[kind.substr(16)] += d;  // P1.2.8
        else if (kind == "return_searches" && d > 0) waiting_["return_searches"] += d;
        else if ((kind.rfind("battles_", 0) == 0 || kind.rfind("field_", 0) == 0 || kind.rfind("siege_", 0) == 0 || kind.rfind("merchant_", 0) == 0) && d > 0) ai_reasons_[kind] += d;  // P1.2.9, P1.3.2, P1.3.3
        else if (kind.rfind("why:", 0) == 0 && d > 0) discouraged_[kind.substr(4)] += d;
    }
    diagnostics_ = s.ai_diagnostics;
    regiments_ = std::move(regs);
    armies_ = std::move(arms);
    if (close) close_month(s);
    months_ = s.months_run;
    if (s.years_run != years_) close_year(sim);
    years_ = s.years_run;
}

void MilitaryReport::close_month(const GameState& s) {
    MilitaryCounters& c = now();
    // P1.2.6: where the armies stood at this close, why they were short, what they lost.
    {
        std::map<std::string, int> company;
        std::map<std::string, std::int64_t> men_here;
        for (const auto& [id, a] : armies_) {
            ++company[a.province];
            men_here[a.province] += a.men;
        }
        std::set<std::string> warring;
        for (const world::Relation& rel : s.campaign.relations)
            if (rel.type == "war") {
                warring.insert(rel.a);
                warring.insert(rel.b);
            }
        const auto bucket = [](std::int64_t v, std::initializer_list<std::pair<std::int64_t, const char*>> limits, const char* last) {
            for (const auto& [limit, name] : limits)
                if (v < limit) return std::string(name);
            return std::string(last);
        };
        for (const auto& [id, a] : armies_) {
            const world::ProvinceState* p = s.campaign.state(a.province);
            const std::string holder = p ? holder_of(*p) : std::string{};
            const int place = place_of(s, rules_, a.owner, a.province);
            const std::string where = place == 0 ? "own" : place == 1 ? "access" : place == 2 ? "enemy" : holder.empty() ? "unowned" : "other_state";
            std::string source = "full";  // friendly lands: supply lines, the province is not asked
            if (place > 1) {
                const auto pg = s.province_goods.find(a.province);
                if (pg == s.province_goods.end()) {
                    source = "no_market";
                } else if (const auto f = pg->second.goods.find("grain"); f == pg->second.goods.end() || f->second.troops <= 0) {
                    source = "no_grain_asked";
                } else if (f->second.requisitioned <= 0) {
                    source = "no_grain";
                } else if (f->second.requisitioned < f->second.troops) {
                    source = "grain_short";
                } else {
                    source = a.supply < 1000 ? "grain_full_other_goods_short" : "full";
                }
            }
            const auto dev = s.provinces.find(a.province);
            const std::int64_t development = dev == s.provinces.end() ? 0 : dev->second.development;
            const std::int64_t lost = attrition_today_.count(id) ? attrition_today_.at(id) : 0;
            const bool short_ = a.supply < 1000;
            const auto add = [&](const std::string& dimension, const std::string& cls) {
                Tally& t = logistics_[dimension][cls];
                ++t.army_months;
                t.men_months += a.men;
                t.short_months += short_ ? 1 : 0;
                t.attrition += lost;
            };
            add("place", where);
            add("source", where + "/" + source);
            add("size", bucket(a.men, {{1000, "<1000"}, {3000, "1000-2999"}, {6000, "3000-5999"}, {10000, "6000-9999"}}, "10000+"));
            add("development", bucket(development, {{1, "0"}, {5, "1-4"}, {10, "5-9"}, {20, "10-19"}}, "20+"));
            add("war", warring.count(a.owner) ? "at_war" : "at_peace");
            add("company", company[a.province] > 1 ? "with_other_armies" : "alone");
            add("province_men", bucket(men_here[a.province], {{3000, "<3000"}, {10000, "3000-9999"}, {20000, "10000-19999"}}, "20000+"));
            largest_army_ = std::max<std::int64_t>(largest_army_, a.men);
            if (where == "unowned" && short_)
                example("short_in_unowned_land", format_iso(s.date()) + " army " + std::to_string(id) + " of " + a.owner + " (" +
                                                     (warring.count(a.owner) ? "at war" : "at peace") + ") in " + a.province + ", supply " +
                                                     std::to_string(a.supply) + ", " + std::to_string(a.men) + " men" +
                                                     (a.destination.empty() ? ", standing" : ", marching to " + a.destination));
        }
        std::set<std::string> seen;
        for (const auto& [id, a] : armies_) {
            if (!seen.insert(a.province).second) continue;
            const auto pg = s.province_goods.find(a.province);
            if (pg == s.province_goods.end()) continue;
            const auto f = pg->second.goods.find("grain");
            if (f == pg->second.goods.end()) continue;
            province_troops_[a.province] += f->second.troops;
            province_deficit_[a.province] += std::max<Quantity>(0, f->second.troops - f->second.requisitioned);
        }
        attrition_today_.clear();
    }
    // P1.2.7: what the supply did this close, and what the people of every province lacked of grain.
    for (const auto& [key, n] : s.supply_diagnostics) {
        if (key.rfind("army:", 0) == 0) continue;
        if (key.rfind("market:", 0) == 0) regional_by_market_[key.substr(7)] += n;
        else if (key.rfind("given_minus_got:", 0) == 0) regional_["months_given_other_than_got"] += n != 0 ? 1 : 0;
        else regional_[key] += n;
    }
    for (const auto& [id, pg] : s.province_goods) {
        const auto f = pg.goods.find("grain");
        if (f == pg.goods.end()) continue;
        const Quantity people = f->second.demand - f->second.troops;
        const Quantity short_ = std::max<Quantity>(0, f->second.unmet - (f->second.troops - f->second.requisitioned));
        regional_["people_grain_needed"] += people;
        regional_["people_grain_lacked"] += short_;
        regional_["province_months_people_short_10pct"] += people > 0 && short_ * 10 > people ? 1 : 0;
        regional_["grain_stock_at_closes"] += f->second.stock;
        regional_["grain_foraged"] += f->second.foraged;
    }
    for (const auto& [id, a] : armies_) {
        ArmyTrack& t = tracks_[id];
        ++c.army_months;
        const int b = bucket_of(a.supply);
        ++c.supply_bucket[b];
        c.supply_bucket_men[b] += a.men;
        if (a.supply < 1000) {
            ++c.army_months_short;
            ++t.short_run;
            ++c.short_by_place[place_of(s, rules_, a.owner, a.province)];
            if (t.short_run == 12 || t.short_run == 60) {
                const world::ProvinceState* p = s.campaign.state(a.province);
                example("short_for_long", format_iso(s.date()) + " army " + std::to_string(id) + " of " + a.owner + ": " + std::to_string(t.short_run) +
                                              " months short, now " + std::to_string(a.supply) + " in " + a.province + (p ? " (owner " + p->owner + ", held by " + holder_of(*p) + ")" : "") +
                                              ", " + std::to_string(a.men) + " men" + (a.destination.empty() ? ", standing" : ", marching to " + a.destination));
            }
        } else {
            t.max_short_run = std::max(t.max_short_run, t.short_run);
            t.short_run = 0;
        }
        const world::ProvinceState* p = s.campaign.state(a.province);
        if (!p) continue;
        const std::string& holder = holder_of(*p);
        const bool friendly = !holder.empty() && (holder == a.owner || access(s, rules_, holder, a.owner));
        if (friendly && a.supply < 1000) {
            ++c.short_in_friendly_land;
            example("short_in_friendly_land", format_iso(s.date()) + " army " + std::to_string(id) + " of " + a.owner + " short of supply (" + std::to_string(a.supply) + ") in " +
                                a.province + ", held by " + holder);
        }
        if (!holder.empty() && at_war(s, holder, a.owner)) {
            ++c.army_months_enemy_land;
            if (a.supply >= 1000) ++c.army_months_enemy_land_full;
            ++t.enemy_run;
        } else {
            t.max_enemy_run = std::max(t.max_enemy_run, t.enemy_run);
            t.enemy_run = 0;
        }
    }
    for (const auto& [tag, ce] : s.countries) {
        Money12& m = money_[tag];
        m.military += to_account(s, tag, ce.last_month.military);
        m.reinforcement += to_account(s, tag, ce.last_month.reinforcement);
        m.income += to_account(s, tag, ce.last_month.income());
        m.expenses += to_account(s, tag, ce.last_month.expenses());
    }
}

void MilitaryReport::close_year(const Simulation& sim) {
    const GameState& s = sim.state();
    MilitaryYear y;
    y.year = static_cast<int>(s.years_run);
    y.checksum = sim.checksum();
    const std::int64_t t = now_us();
    y.ms = static_cast<double>(t - clock_) / 1000.0;
    clock_ = t;
    std::set<std::string> with;
    for (const auto& [id, a] : s.armies) {
        ++y.armies;
        y.regiments += static_cast<int>(a.regiments.size());
        for (const Regiment& r : a.regiments) {
            y.men += r.men;
            y.max_men += r.max_men;
        }
        with.insert(a.owner);
    }
    y.states_with_armies = static_cast<int>(with.size());
    y.in_training = static_cast<int>(s.recruitments.size());
    y.commanders = static_cast<int>(s.commanders.size());
    for (const world::Relation& r : s.campaign.relations) y.wars += r.type == "war" ? 1 : 0;
    y.battles_going_on = static_cast<int>(s.battles.size());
    const std::set<std::string> capitals = capitals_of(s);
    for (const auto& [id, p] : s.campaign.provinces)
        if (!p.controller.empty() && p.controller != p.owner) {
            ++y.occupied;
            y.capitals_occupied += capitals.count(id) ? 1 : 0;
        }
    for (const auto& [id, o] : s.occupations) y.sieges_going_on += o.fortified ? 1 : 0;
    for (const auto& [id, a] : s.armies) {  // P1.2.3
        Money upkeep = 0;
        if (economy_)
            for (const Regiment& r : a.regiments)
                if (const auto* u = economy_->unit(r.type)) upkeep += u->upkeep_monthly;
        y.upkeep_rate_total += upkeep;
        if (!in_forced_return(s, rules_, a)) continue;
        ++y.returning_armies;
        y.returning_regiments += static_cast<int>(a.regiments.size());
        y.returning_men += a.men();
        y.returning_upkeep += upkeep;
        y.returning_waiting += a.moving() ? 0 : 1;
    }
    for (const auto& [tag, ce] : s.countries) {
        if (provinces_held(s, tag) == 0) continue;
        ++y.states_with_land;
        const Money12& m = money_[tag];
        y.military_dc += m.military;
        y.reinforcement_dc += m.reinforcement;
        y.income_dc += m.income;
        y.expenses_dc += m.expenses;
        const Money tr = treasury_account(s, tag);
        y.treasuries_dc += tr;
        y.debt_dc += to_account(s, tag, ce.debt());
        y.negative_treasury += tr < 0 ? 1 : 0;
        y.deficit_last_month += ce.last_month.balance() < 0 ? 1 : 0;
        y.bankrupt_ever += ce.bankruptcies > 0 ? 1 : 0;
    }
    y.during = year_;
    total_.add(year_);
    year_ = {};
    years_rows_.push_back(y);
    money_year_ = money_;
    money_.clear();
    if (y.year % 10 == 0) states_snapshot(s, y.year);
}

void MilitaryReport::states_snapshot(const GameState& s, int year) {
    std::map<std::string, MilitaryStateRow> rows;
    for (const auto& [tag, ce] : s.countries) {
        const int held = provinces_held(s, tag);
        if (held == 0 && !had_army_.count(tag)) continue;
        MilitaryStateRow& r = rows[tag];
        r.year = year;
        r.tag = tag;
        r.provinces = held;
        if (economy_) r.regiment_limit = regiment_limit(s, *economy_, tag);
        const auto m = money_year_.find(tag);
        if (m != money_year_.end()) {
            r.military_dc = m->second.military;
            r.reinforcement_dc = m->second.reinforcement;
            r.income_dc = m->second.income;
            r.expenses_dc = m->second.expenses;
        }
        r.treasury_dc = treasury_account(s, tag);
        r.debt_dc = to_account(s, tag, ce.debt());
        r.bankruptcies = ce.bankruptcies;
        if (const auto l = lost_all_.find(tag); l != lost_all_.end()) r.lost_all_armies = l->second;
        if (const auto l = losses_by_state_.find(tag); l != losses_by_state_.end()) {
            r.combat_loss = l->second.first;
            r.attrition_loss = l->second.second;
        }
    }
    for (const auto& [id, p] : s.campaign.provinces)
        if (const auto r = rows.find(p.owner); r != rows.end())
            if (const auto pe = s.provinces.find(id); pe != s.provinces.end()) r->second.development += pe->second.development;
    for (const auto& [id, a] : s.armies)
        if (const auto r = rows.find(a.owner); r != rows.end()) {
            ++r->second.armies;
            r->second.regiments += static_cast<int>(a.regiments.size());
            r->second.men += a.men();
        }
    for (auto& [tag, r] : rows) states_.push_back(std::move(r));
}

void MilitaryReport::finish(const Simulation& sim) {
    const GameState& s = sim.state();
    s_today_ = s.today;
    total_.add(year_);
    year_ = {};
    for (const auto& [id, g] : sieges_)
        note(long_sieges_, id + " by " + g.tag + " against " + g.holder + " from " + format_iso(from_serial(g.start)) + ": still going on after " +
                               std::to_string(s.today - g.start) + " days, " + std::to_string(g.stalled) + " without progress (" + std::to_string(g.weak) +
                               " with fewer besiegers than the garrison), at " + std::to_string(g.progress / 10) + "%");
    for (const auto& [id, t] : third_party_)
        note(third_party_notes_, id + " (owner " + s.campaign.provinces.at(id).owner + ") held by " + t.first + " since " + format_iso(from_serial(t.second)) +
                                     ", not at war with the owner");
    for (const auto& [key, w] : wars_)
        note(war_notes_, key + ": at war since " + format_iso(from_serial(w.start)) + " (" + std::to_string(s.today - w.start) + " days), longest pause " +
                             std::to_string(std::max(w.max_gap, s.today - w.last_activity)) + " days, last activity " + format_iso(from_serial(w.last_activity)));
    for (const auto& [id, t] : tracks_) {
        idle_max_.push_back(std::max(t.max_idle_run, t.idle_run));
        short_max_.push_back(std::max(t.max_short_run, t.short_run));
        enemy_max_.push_back(std::max(t.max_enemy_run, t.enemy_run));
        stuck_max_.push_back(std::max(t.max_stuck_run, t.stuck_run));
    }
    if (states_.empty() || states_.back().year != static_cast<int>(s.years_run)) states_snapshot(s, static_cast<int>(s.years_run));
}

// P1.2.8: an army with no way home, as it stands: its state's wars, bonds and truces, the lands it
// still holds, who holds the provinces around it and why it may not cross them, and whether a way home
// exists on the map at all (ignoring who may cross what).
std::string MilitaryReport::describe_stuck(const GameState& s, std::uint64_t id, int days) const {
    const Army& a = s.armies.at(id);
    const world::ProvinceState* p = s.campaign.state(a.province);
    std::ostringstream o;
    o << format_iso(s.date()) << " army " << id << " of " << a.owner << " (" << a.men() << " men), " << days << " days with no way home, in " << a.province;
    if (p) o << " (owner " << (p->owner.empty() ? "none" : p->owner) << ", controller " << (p->controller.empty() ? "-" : p->controller) << ")";
    std::vector<std::string> wars, bonds, truces;
    for (const world::Relation& r : s.campaign.relations) {
        if (r.a != a.owner && r.b != a.owner) continue;
        const std::string& other = r.a == a.owner ? r.b : r.a;
        if (r.type == "war") wars.push_back(other);
        else if (std::find(rules_.access_relations.begin(), rules_.access_relations.end(), r.type) != rules_.access_relations.end()) bonds.push_back(r.type + " " + other);
    }
    for (const Truce& t : s.truces)
        if ((t.a == a.owner || t.b == a.owner) && t.until > s.today) truces.push_back((t.a == a.owner ? t.b : t.a) + " until " + format_iso(from_serial(t.until)));
    const auto join = [](const std::vector<std::string>& v) {
        std::string out;
        for (const std::string& x : v) out += (out.empty() ? "" : ", ") + x;
        return out.empty() ? std::string("none") : out;
    };
    int held = 0;
    for (const auto& [pid, ps] : s.campaign.provinces) held += holder_of(ps) == a.owner ? 1 : 0;
    o << "; wars: " << join(wars) << "; bonds: " << join(bonds) << "; truces: " << join(truces) << "; provinces it holds: " << held;
    if (graph_) {
        const int v = graph_->index(a.province);
        std::vector<std::string> around;
        if (v >= 0)
            for (const int w : graph_->neighbours(v)) {
                const world::ProvinceState* q = s.campaign.state(graph_->id(w));
                const std::string hq = q ? holder_of(*q) : std::string{};
                std::string why = hq.empty() ? "no state's" : hq == a.owner ? "own" : access(s, rules_, hq, a.owner) ? "bound" : "neutral";
                for (const Truce& t : s.truces)
                    if (t.until > s.today && ((t.a == a.owner && t.b == hq) || (t.b == a.owner && t.a == hq))) why = "truce";
                if (!hq.empty() && at_war(s, a.owner, hq)) why = "enemy";
                around.push_back(graph_->id(w) + "=" + (hq.empty() ? "-" : hq) + "/" + why);
            }
        o << "; around: " << join(around);
        // A way home on the map, whoever holds what: breadth first.
        int steps = -1;
        if (v >= 0) {
            std::map<int, int> seen{{v, 0}};
            std::vector<int> queue{v};
            for (std::size_t i = 0; i < queue.size() && steps < 0; ++i)
                for (const int w : graph_->neighbours(queue[i])) {
                    if (seen.count(w)) continue;
                    seen[w] = seen[queue[i]] + 1;
                    const world::ProvinceState* q = s.campaign.state(graph_->id(w));
                    if (q && holder_of(*q) == a.owner) {
                        steps = seen[w];
                        break;
                    }
                    queue.push_back(w);
                }
        }
        o << "; on the map, its nearest own province: " << (steps < 0 ? std::string("none") : std::to_string(steps) + " provinces away");
    }
    return o.str();
}

std::string MilitaryReport::json() const {
    Json j;
    j["start"] = {{"armies", start_armies_}, {"regiments", start_regiments_}, {"men", start_men_}};
    j["total"] = counters_json(total_);
    j["years"] = Json::array();
    for (const MilitaryYear& y : years_rows_) {
        char sum[17];
        std::snprintf(sum, sizeof sum, "%016llx", static_cast<unsigned long long>(y.checksum));
        j["years"].push_back({{"year", y.year},
                              {"checksum", sum},
                              {"ms", y.ms},
                              {"armies", y.armies},
                              {"regiments", y.regiments},
                              {"men", y.men},
                              {"max_men", y.max_men},
                              {"states_with_armies", y.states_with_armies},
                              {"in_training", y.in_training},
                              {"commanders", y.commanders},
                              {"wars", y.wars},
                              {"battles_going_on", y.battles_going_on},
                              {"occupied", y.occupied},
                              {"capitals_occupied", y.capitals_occupied},
                              {"sieges_going_on", y.sieges_going_on},
                              {"returning_armies", y.returning_armies},
                              {"returning_regiments", y.returning_regiments},
                              {"returning_men", y.returning_men},
                              {"returning_waiting", y.returning_waiting},
                              {"returning_upkeep_milli", y.returning_upkeep},
                              {"upkeep_rate_total_milli", y.upkeep_rate_total},
                              {"military_dc", y.military_dc},
                              {"reinforcement_dc", y.reinforcement_dc},
                              {"income_dc", y.income_dc},
                              {"expenses_dc", y.expenses_dc},
                              {"treasuries_dc", y.treasuries_dc},
                              {"debt_dc", y.debt_dc},
                              {"states_with_land", y.states_with_land},
                              {"negative_treasury", y.negative_treasury},
                              {"deficit_last_month", y.deficit_last_month},
                              {"bankrupt_ever", y.bankrupt_ever},
                              {"during", counters_json(y.during)}});
    }
    j["states"] = Json::array();
    for (const MilitaryStateRow& r : states_)
        j["states"].push_back({{"year", r.year},
                               {"tag", r.tag},
                               {"provinces", r.provinces},
                               {"development", r.development},
                               {"armies", r.armies},
                               {"regiments", r.regiments},
                               {"regiment_limit", r.regiment_limit},
                               {"men", r.men},
                               {"military_dc", r.military_dc},
                               {"reinforcement_dc", r.reinforcement_dc},
                               {"income_dc", r.income_dc},
                               {"expenses_dc", r.expenses_dc},
                               {"treasury_dc", r.treasury_dc},
                               {"debt_dc", r.debt_dc},
                               {"bankruptcies", r.bankruptcies},
                               {"lost_all_armies", r.lost_all_armies},
                               {"combat_loss", r.combat_loss},
                               {"attrition_loss", r.attrition_loss}});
    j["battle_days"] = distribution(battle_days_);
    j["sieges"] = {{"won_days", distribution(won_days_)}, {"lifted_days", distribution(lifted_days_)}, {"notable", long_sieges_}};
    // P1.3.3: every interrupted siege with its cause (docs/simulation.md).
    nlohmann::json list = nlohmann::json::array();
    for (const Interruption& x : interruptions_)
        list.push_back({{"province", x.province}, {"besieger", x.besieger}, {"holder", x.holder}, {"cause", x.cause},
                        {"start", format_iso(from_serial(x.start))}, {"end", format_iso(from_serial(x.end))}, {"days", x.end - x.start},
                        {"level", x.level}, {"progress_permille", x.progress}, {"besiegers_start", x.men_start}, {"besiegers_end", x.men_end},
                        {"garrison_start", x.garrison_start}, {"garrison_end", x.garrison_end}, {"supply_mean_permille", x.supply_mean},
                        {"supply_min_permille", x.supply_min}, {"days_with_enemies", x.enemy_days}, {"days_with_battles", x.battle_days},
                        {"blockade_days", x.blockade_days}, {"player", x.player}});
    j["sieges"]["interrupted"] = list;
    j["sieges"]["interrupted_by_cause"] = interruption_causes_;
    nlohmann::json log = nlohmann::json::array();
    for (const SiegeRecord& r : siege_log_)
        log.push_back({{"province", r.province}, {"besieger", r.besieger}, {"holder", r.holder}, {"result", r.result},
                       {"start", format_iso(from_serial(r.start))}, {"days", r.end - r.start}, {"level", r.level}, {"progress_permille", r.progress},
                       {"garrison_full", r.garrison_full}, {"garrison_end", r.garrison_end}, {"blockade_days", r.blockade_days},
                       {"below_garrison_days", r.below_garrison_days}, {"surrender_threshold_day", r.surrender_day}, {"days_with_battles", r.battle_days},
                       {"besiegers_start", r.men_start}, {"besiegers_end", r.men_end}, {"garrison_every_30_days", r.garrison_samples}});
    j["sieges"]["log"] = log;
    j["war_army_days"] = war_army_days_;
    j["most_armies_in_sieges_on_a_day"] = most_armies_in_sieges_;
    j["wars"] = {{"ended_days", distribution(war_days_)}, {"ended_longest_pause_days", distribution(war_gaps_)}, {"open_at_end", war_notes_}};
    j["armies"] = {{"ended", armies_end_},
                   {"idle_at_war_longest_days", distribution(idle_max_)},
                   {"short_of_supply_longest_months", distribution(short_max_)},
                   {"in_enemy_land_longest_months", distribution(enemy_max_)},
                   {"stuck_longest_days", distribution(stuck_max_)}};
    j["lost_all_armies"] = lost_all_;
    j["capitals_given_up"] = discouraged_;
    {  // P1.2.8
        Json k;
        std::map<std::string, ClassTally> all = classes_;
        for (const auto& [id, t] : tracks_)
            if (!t.state.empty()) {
                ClassTally& x = all[t.state];
                x.longest = std::max(x.longest, t.state_run);
            }
        for (const auto& [cls, t] : all) k[cls] = {{"army_days", t.army_days}, {"longest_days", t.longest}, {"runs_ended", t.runs}};
        j["army_classes"] = k;
        j["no_way_home"] = waiting_;
        j["ai_war_army_months"] = ai_reasons_;
    }
    {  // P1.2.6
        Json l;
        for (const auto& [dimension, classes] : logistics_)
            for (const auto& [cls, t] : classes)
                l[dimension][cls] = {{"army_months", t.army_months}, {"short_months", t.short_months}, {"attrition", t.attrition}, {"men_months", t.men_months}};
        const auto top = [](const std::map<std::string, std::int64_t>& m) {
            std::vector<std::pair<std::int64_t, std::string>> v;
            for (const auto& [k, x] : m) v.emplace_back(-x, k);
            std::sort(v.begin(), v.end());
            Json out = Json::array();
            for (std::size_t i = 0; i < v.size() && i < 15; ++i) out.push_back({{"province", v[i].second}, {"tonnes", static_cast<double>(-v[i].first) / 1000.0}});
            return out;
        };
        l["top_provinces_grain_asked_by_armies"] = top(province_troops_);
        l["top_provinces_grain_deficit"] = top(province_deficit_);
        l["largest_army_men"] = largest_army_;
        l["regional"] = regional_;  // P1.2.7
        {
            std::vector<std::pair<std::int64_t, std::string>> by;
            for (const auto& [k, x] : regional_by_market_) by.emplace_back(-x, k);
            std::sort(by.begin(), by.end());
            Json markets = Json::array();
            for (std::size_t i = 0; i < by.size() && i < 15; ++i) markets.push_back({{"market", by[i].second}, {"tonnes", static_cast<double>(-by[i].first) / 1000.0}});
            l["top_markets_giving_to_armies"] = markets;
        }
        j["logistics"] = l;
    }  // P1.2.5: by reason, state and capital: months
    {
        std::vector<int> open;
        for (const auto& [id, t] : tracks_)
            if (t.in_return) open.push_back(s_today_ - t.return_start);
        j["forced_return_days"] = {{"ended", distribution(return_done_days_)}, {"open_at_end", distribution(open)}};
    }
    {
        std::vector<int> open;
        for (const auto& [id, t] : third_party_) open.push_back(s_today_ - t.second);
        j["third_party_control"] = {{"ended_days", distribution(third_party_days_)}, {"open_at_end_days", distribution(open)}, {"open_at_end", third_party_notes_}};
    }
    j["control"] = Json::parse(control_json());
    j["examples"] = examples_;
    j["example_counts"] = example_counts_;
    j["dataset_controllers_left"] = dataset_controllers_.size();
    return j.dump(1);
}

const char* to_string(ControlClass c) {
    switch (c) {
        case ControlClass::None: return "none";
        case ControlClass::WarWithOwner: return "war_with_owner";
        case ControlClass::ScenarioControl: return "scenario_control";
        case ControlClass::CivilWar: return "civil_war";
        case ControlClass::ThirdPartyInWar: return "third_party_in_war";
        case ControlClass::StaleAfterPeace: return "stale_after_peace";
        case ControlClass::Incoherent: return "incoherent";
        case ControlClass::Unclassified: return "unclassified";
    }
    return "?";
}

ControlClass classify_control(const GameState& s, const std::string& province, const world::ProvinceState& p, bool in_the_scenario_data) {
    if (p.controller.empty() || p.controller == p.owner) return ControlClass::None;
    if (!s.campaign.nation(p.controller)) return ControlClass::Incoherent;
    if (at_war(s, p.controller, p.owner)) return ControlClass::WarWithOwner;
    for (const world::Relation& r : s.campaign.relations)
        if (r.type == "civil_war" && ((r.a == p.controller && r.b == p.owner) || (r.a == p.owner && r.b == p.controller))) return ControlClass::CivilWar;
    const auto from = s.taken_from.find(province);
    if (from == s.taken_from.end() || from->second.empty()) return in_the_scenario_data ? ControlClass::ScenarioControl : ControlClass::Unclassified;
    return at_war(s, p.controller, from->second) ? ControlClass::ThirdPartyInWar : ControlClass::StaleAfterPeace;
}

std::string MilitaryReport::control_json() const {
    std::vector<ControlSpan> all = control_closed_;
    for (const auto& [id, span] : control_open_) all.push_back(span);
    Json out;
    Json days, first;
    for (int k = 1; k < kControlClasses; ++k) {
        const auto i = static_cast<std::size_t>(k);
        days[to_string(static_cast<ControlClass>(k))] = control_days_[i];
        first[to_string(static_cast<ControlClass>(k))] = control_first_day_[i] != 0 ? format_iso(from_serial(control_first_day_[i])) : std::string{};
    }
    out["province_days"] = days;
    out["first_seen"] = first;
    out["war_days"] = control_war_days_;
    // A stretch counts in the class it spent most of its days in; any stale day is shown by itself.
    std::map<std::string, std::vector<int>> by_class;
    std::set<std::string> provinces, states;
    int with_ally = 0, stale_spans = 0;
    Json unusual = Json::array();
    for (const ControlSpan& span : all) {
        std::size_t best = 1;
        for (std::size_t k = 1; k < span.days.size(); ++k)
            if (span.days[k] > span.days[best]) best = k;
        const std::string name = to_string(static_cast<ControlClass>(best));
        by_class[name].push_back(span.last_day - span.first_day + 1);
        const bool third = span.days[static_cast<std::size_t>(ControlClass::ThirdPartyInWar)] > 0;
        if (third) {
            provinces.insert(span.province);
            states.insert(span.controller);
            with_ally += span.owner_ally ? 1 : 0;
        }
        const int stale = span.days[static_cast<std::size_t>(ControlClass::StaleAfterPeace)];
        const int odd = stale + span.days[static_cast<std::size_t>(ControlClass::Incoherent)] + span.days[static_cast<std::size_t>(ControlClass::Unclassified)];
        stale_spans += stale > 0 ? 1 : 0;
        if (odd > 0 && unusual.size() < 40)
            unusual.push_back({{"province", span.province}, {"owner", span.owner}, {"controller", span.controller}, {"from", span.from}, {"first", format_iso(from_serial(span.first_day))}, {"last", format_iso(from_serial(span.last_day))},
                               {"stale_days", stale}, {"incoherent_days", span.days[static_cast<std::size_t>(ControlClass::Incoherent)]}, {"unclassified_days", span.days[static_cast<std::size_t>(ControlClass::Unclassified)]}, {"started_by", span.started_by}, {"wars_at_start", span.wars_at_start}});
    }
    Json spans;
    for (const auto& [name, v] : by_class) spans[name] = distribution(v);
    out["spans_by_class_days"] = spans;
    out["third_party"] = {{"provinces", provinces.size()}, {"controllers", states.size()}, {"spans_with_an_ally_of_the_owner", with_ally}};
    out["spans_with_stale_days"] = stale_spans;
    out["unusual"] = unusual;
    return out.dump();
}

std::string MilitaryReport::summary() const {
    const MilitaryCounters& c = total_;
    std::ostringstream o;
    o << "military report: men lost " << c.combat_loss << " in battle, " << c.attrition_loss << " to attrition; " << c.reinforced << " reinforced, " << c.recruited
      << " recruited, " << c.disbanded << " disbanded; unexplained " << c.unexplained_loss << " lost, " << c.unexplained_gain << " gained\n";
    o << "  sieges: " << c.sieges_started << " started, " << c.sieges_won << " won, " << c.sieges_lifted << " lifted, " << c.sieges_ended_by_peace << " ended by peace, "
      << c.sieges_ended_other << " other; capitals taken " << c.capitals_taken << ", freed " << c.capitals_freed_by_arms << " by arms, " << c.capitals_freed_by_peace
      << " by peace\n";
    o << "  supply: " << c.army_months_short << " of " << c.army_months << " army-months short; attrition checks: " << c.attrition_mismatch << " off the formula, "
      << c.attrition_at_full_supply << " at full supply, " << c.attrition_off_close << " off the close, " << c.short_in_friendly_land << " short in friendly land\n";
    o << "  forced return: " << c.returns_started << " started, " << c.returns_ended << " ended, " << c.return_days << " army-days (" << c.return_wait_days
      << " with no way home), " << c.attrition_returning << " men lost to attrition meanwhile, " << c.illegal_moves << " moves where not allowed\n";
    o << "  capitals: " << c.offensive_marches << " offensive marches, " << c.offensive_weak << " of an army below the garrison, " << c.offensive_weak_together
      << " below it all together, " << c.offensive_outmatched << " against stronger defenders; " << c.sieges_started_weak << " sieges begun below the garrison; AI: "
      << c.ai_advised << " advised, " << c.ai_deferred << " deferred, " << c.ai_discouraged << " discouraged, " << c.ai_gather_orders << " gathering orders\n";
    o << "  control: " << c.third_party_control_days << " province-days held from a third state in a war still going on (legitimate)\n";
    o << "  never: incoherent occupations " << c.incoherent_occupation << ", controllers " << c.incoherent_controller << ", sieges without besiegers "
      << c.siege_without_besiegers << ", commander errors " << c.commander_errors << ", army errors " << c.army_errors << "\n";
    return o.str();
}

}  // namespace aeternum::sim
