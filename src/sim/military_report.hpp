#pragma once
// What the land forces did over a campaign (aeternum_sim run --military-report, P1.2,
// docs/audit/MILITARY_LONG_RUN_REPORT.md). Like the money report it only reads the state between
// days: the rules, the order of the systems and the checksum are the same with and without it.
//
// The day's changes are found by comparing the state with the day before, regiment by regiment
// (their ids are never reused): men lost in a battle (the army is or was fighting), to attrition
// (the close of a month, an army short of supply), men back as reinforcements, regiments raised,
// disbanded; armies created, merged, destroyed, disbanded. Sieges and occupations are followed
// province by province, wars pair by pair. What should never be seen (a loss with no cause, a
// siege after the peace, a commander in two armies...) is counted and a few cases are kept.

#include <array>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "sim/military.hpp"
#include "sim/movement_graph.hpp"
#include "sim/simulation.hpp"

namespace aeternum::sim {

// Why a province is held by someone other than its owner, by the rules of docs/military.md
// ("Pace e occupazioni"). Read from the state; it changes nothing.
enum class ControlClass {
    None = 0,            // its owner holds it
    WarWithOwner,        // the controller is at war with the owner
    ScenarioControl,     // a control of the scenario's data, never taken in play
    CivilWar,            // the controller and the owner are in a civil_war relation
    ThirdPartyInWar,     // taken in play from a third holder: its war with that holder still goes on (P1.2.1)
    StaleAfterPeace,     // taken in play, and neither that war nor one with the owner goes on: what the peace should have ended
    Incoherent,          // the controller is no state, or a control taken in play with no record of whom from is impossible by the rules
    Unclassified,
};
inline constexpr int kControlClasses = 8;
[[nodiscard]] const char* to_string(ControlClass c);
[[nodiscard]] ControlClass classify_control(const GameState& state, const std::string& province, const world::ProvinceState& p, bool in_the_scenario_data);

struct MilitaryCounters {
    // Men.
    std::int64_t combat_loss = 0, attrition_loss = 0, exposure_loss = 0, reinforced = 0, recruited = 0, disbanded = 0;
    std::int64_t unexplained_loss = 0, unexplained_gain = 0;
    // Regiments and armies.
    int regiments_raised = 0, regiments_lost = 0, regiments_disbanded = 0;
    int armies_created = 0, armies_merged = 0, armies_destroyed_battle = 0, armies_destroyed_attrition = 0, armies_destroyed_exposure = 0, armies_disbanded = 0;
    // Battles.
    int battles_started = 0, battles_ended = 0;
    std::int64_t battle_losses = 0;  // as the battles count them (attacker + defender losses)
    // Sieges (fortified occupations) and open occupations.
    int sieges_by_owner = 0;  // a state besieging its own capital held by an enemy (P1.1 treats this liberation as a siege)
    int dataset_controls_ended = 0;  // a control of the 1444 dataset (no war) that ended
    int sieges_started = 0, sieges_won = 0, sieges_lifted = 0, sieges_ended_by_peace = 0, sieges_ended_other = 0;
    int siege_days = 0, siege_days_suspended = 0, siege_days_stalled = 0, siege_days_stalled_weak = 0;
    // P1.3.2: men the besiegers lost while besieging (standing in a capital their state besieges): to
    // attrition, and in battles there (relief armies).
    std::int64_t besieger_attrition = 0, besieger_combat = 0;
    int capitals_taken = 0, capitals_freed_by_arms = 0, capitals_freed_by_peace = 0;
    int provinces_occupied = 0, provinces_freed_by_arms = 0, provinces_freed_by_peace = 0;
    // Supply, at each close of the month: army-months by level, the men in them.
    int army_months = 0, army_months_short = 0;
    int supply_bucket[5] = {0, 0, 0, 0, 0};          // 1000, 750-999, 500-749, 250-499, 0-249
    std::int64_t supply_bucket_men[5] = {0, 0, 0, 0, 0};
    int army_months_enemy_land = 0, army_months_enemy_land_full = 0;  // in a province held by an enemy; and fed in full there
    // Checks of the attrition rule: losses not matching floor(men x share), at full supply, on another day.
    int attrition_mismatch = 0, attrition_at_full_supply = 0, attrition_off_close = 0, short_in_friendly_land = 0;
    // By where the army stood at the close: 0 its own state holds it, 1 a state bound to it (access),
    // 2 an enemy, 3 anyone else (e.g. its own province held by a third state).
    int short_by_place[4] = {0, 0, 0, 0};
    std::int64_t attrition_by_place[4] = {0, 0, 0, 0};
    // Wars.
    int wars_started = 0, wars_ended = 0;
    // The AI: marches on a fortified enemy capital, and those with fewer men than its garrison.
    int capital_marches = 0, capital_marches_weak = 0;
    // P1.2.5, offensive marches only (another state's capital, not one's own to free): those whose
    // army alone, and whose friends at or bound for the capital with it, have fewer men than the
    // garrison; those against defenders (enemy armies in it) stronger than all of them; sieges begun
    // with fewer besiegers than the garrison; what the AI decided (GameState::ai_diagnostics).
    int offensive_marches = 0, offensive_weak = 0, offensive_weak_together = 0, offensive_outmatched = 0, sieges_started_weak = 0;
    std::int64_t ai_advised = 0, ai_deferred = 0, ai_discouraged = 0, ai_gather_orders = 0;
    // P1.2.3, forced return: armies that entered it, that ended it alive, army-days in it (and
    // without a way home), men lost to attrition while in it; moves into a province the army may
    // not enter (checked on days with no close of the month: a peace on the first changes access
    // after the march).
    int returns_started = 0, returns_ended = 0, return_days = 0, return_wait_days = 0, illegal_moves = 0;
    int moves_before_holder_changed = 0;  // P1.2.7: allowed when made, the holder changed later that day
    std::int64_t attrition_returning = 0;
    // Things that should never happen (days x cases).
    int incoherent_occupation = 0, siege_without_besiegers = 0, commander_errors = 0, army_errors = 0;
    // Province-days. What the rules cannot explain: stale after a peace, no such state, no record of whom it was taken from.
    int incoherent_controller = 0;
    // Province-days of a province taken from a third holder, not at war with its owner: legitimate while that war goes on (P1.2.1).
    int third_party_control_days = 0;
    int teleports = 0;  // P1.3.3: an army found today in a province not bordering yesterday's (with the land graph)
    void add(const MilitaryCounters& o);
};

// The world at the first of January.
struct MilitaryYear {
    int year = 0;
    std::uint64_t checksum = 0;
    double ms = 0;  // wall clock spent on the year (simulation and observation)
    int armies = 0, regiments = 0, states_with_armies = 0, in_training = 0, commanders = 0;
    std::int64_t men = 0, max_men = 0;
    int wars = 0, battles_going_on = 0, occupied = 0, capitals_occupied = 0, sieges_going_on = 0;
    // P1.2.3: armies in forced return on the day (where their state may not stand), their regiments,
    // men and monthly upkeep at the rules' rate (thousandths of a ducat); of them, those with no way home.
    int returning_armies = 0, returning_regiments = 0, returning_waiting = 0;
    std::int64_t returning_men = 0;
    Money returning_upkeep = 0, upkeep_rate_total = 0;
    // Summed over the twelve closes of the year, in ducati di conto.
    Money military_dc = 0, reinforcement_dc = 0, income_dc = 0, expenses_dc = 0;
    Money treasuries_dc = 0, debt_dc = 0;
    int states_with_land = 0, negative_treasury = 0, deficit_last_month = 0, bankrupt_ever = 0;
    MilitaryCounters during;  // what happened in the year that ended
};

// A state every ten years (and at the end).
struct MilitaryStateRow {
    int year = 0;
    std::string tag;
    int provinces = 0, development = 0, armies = 0, regiments = 0, regiment_limit = -1;
    std::int64_t men = 0;
    Money military_dc = 0, reinforcement_dc = 0, income_dc = 0, expenses_dc = 0;  // the last twelve closes
    Money treasury_dc = 0, debt_dc = 0;
    int bankruptcies = 0, lost_all_armies = 0;  // times its last regiment went (since the start)
    std::int64_t combat_loss = 0, attrition_loss = 0;  // since the start
};

class MilitaryReport {
public:
    // `graph` (optional, P1.2.8): the land network, to describe the armies with no way home.
    MilitaryReport(const Simulation& s, const MilitaryRules& rules, const EconomyRules* economy, const MovementGraph* graph = nullptr);
    void observe(const Simulation& s);  // after every day
    void finish(const Simulation& s);

    [[nodiscard]] const MilitaryCounters& total() const { return total_; }
    [[nodiscard]] std::string json() const;
    [[nodiscard]] std::string summary() const;  // a few lines for the console

private:
    struct RegimentPicture {
        int men = 0, max_men = 0;
        std::uint64_t army = 0;
    };
    struct ArmyPicture {
        std::string owner, province, destination, next;
        std::uint64_t battle = 0, commander = 0;
        int supply = 1000, days_marched = 0, men = 0;
        bool retreating = false;
        bool returning = false;  // in forced return (P1.2.3)
        bool resting = false;    // halted by its pace (E4.2)
    };
    struct BattlePicture {
        std::string province, attacker, defender;
        int start = 0, losses = 0;
    };
    struct Siege {
        std::string tag, holder;
        int start = 0, progress = 0, stalled = 0, suspended = 0, run = 0, max_run = 0, weak = 0;
        // P1.3.3: what an interrupted siege is described with (besiegers: the armies of its state there).
        int level = 0;
        std::int64_t men_start = 0, men_last = 0;
        int garrison_start = 0, garrison_last = 0;
        std::int64_t supply_sum = 0;
        int supply_days = 0, supply_min = 1000;
        int enemy_days = 0, battle_days = 0, blockade_days = 0;
        // P1.3.4: the garrison in time (every 30 days of the siege), the full garrison, the first day it
        // was at or below the surrender share, the days its besiegers were fewer than the garrison left.
        int garrison_full = 0, surrender_day = -1, below_garrison_days = 0;
        std::vector<int> garrison_samples{};
    };
    // P1.3.4: every siege that ended, however it ended (docs/simulation.md).
    struct SiegeRecord {
        std::string province, besieger, holder, result;
        int start = 0, end = 0, level = 0, progress = 0, garrison_full = 0, garrison_end = 0, blockade_days = 0;
        int below_garrison_days = 0, surrender_day = -1, battle_days = 0;
        std::int64_t men_start = 0, men_end = 0;
        std::vector<int> garrison_samples;
    };
    std::vector<SiegeRecord> siege_log_;
    // P1.3.4: army-days of the armies of states at war, by what they did (besieging with at least the
    // garrison left, blockading with fewer, occupying an open province, anything else), and the most
    // armies besieging or blockading on one day.
    std::map<std::string, std::int64_t> war_army_days_;
    int most_armies_in_sieges_ = 0;
    // P1.3.3: an interrupted siege (lifted, or ended with others there), with the cause.
    struct Interruption {
        std::string province, besieger, holder, cause;
        int start = 0, end = 0, level = 0, progress = 0;
        std::int64_t men_start = 0, men_end = 0;
        int garrison_start = 0, garrison_end = 0, supply_mean = 1000, supply_min = 1000, enemy_days = 0, battle_days = 0, blockade_days = 0;
        bool player = false;
    };
    std::vector<Interruption> interruptions_;
    std::map<std::string, int> interruption_causes_;
    struct ArmyTrack {
        int born = 0, short_run = 0, max_short_run = 0, enemy_run = 0, max_enemy_run = 0;
        int idle_run = 0, max_idle_run = 0, stuck_run = 0, max_stuck_run = 0;
        bool in_return = false;  // P1.2.3 (serial days of the 15th century are negative: no sentinel day)
        int return_start = 0, wait_run = 0;
        std::string state;  // P1.2.8: the class of the day before (see classify)
        int state_run = 0;
    };
    struct War {
        int start = 0, last_activity = 0, max_gap = 0;
    };
    struct Money12 {
        Money military = 0, reinforcement = 0, income = 0, expenses = 0;
    };

    void close_month(const GameState& s);
    void close_year(const Simulation& s);
    void states_snapshot(const GameState& s, int year);
    void end_army(std::uint64_t id, const char* how);
    void note(std::vector<std::string>& list, const std::string& what) const;
    void example(const std::string& kind, const std::string& what);
    MilitaryCounters& now() { return year_; }

    const MilitaryRules& rules_;
    const MovementGraph* graph_ = nullptr;  // P1.2.8
    // P1.2.8: every army every day in one class (army-days, longest run, runs ended); the armies with
    // no way home described at 30 and 365 days; what they lost waiting; how they ended; why the AI
    // left armies at war standing (GameState::ai_diagnostics, "war_army_months:*").
    struct ClassTally {
        std::int64_t army_days = 0;
        int longest = 0, runs = 0;
    };
    std::map<std::string, ClassTally> classes_;
    std::map<std::string, std::int64_t> waiting_;  // attrition, ended (by fate), resumed
    std::map<std::string, std::int64_t> ai_reasons_;
    std::string describe_stuck(const GameState& s, std::uint64_t id, int days) const;
    const EconomyRules* economy_;
    std::map<std::uint64_t, RegimentPicture> regiments_;
    std::map<std::uint64_t, ArmyPicture> armies_;
    std::map<std::uint64_t, BattlePicture> battles_;
    std::set<std::string> capitals_;
    std::map<std::string, std::string> controllers_;  // province -> controller ("" = owner)
    std::map<std::string, Siege> sieges_;              // province -> siege going on
    std::map<std::uint64_t, ArmyTrack> tracks_;
    std::map<std::string, War> wars_;                  // "A|B", A < B
    std::map<std::string, Money12> money_, money_year_;  // by tag: running year, last full year
    std::map<std::string, int> lost_all_;
    std::map<std::string, std::pair<std::int64_t, std::int64_t>> losses_by_state_;  // combat, attrition
    std::map<std::string, bool> had_army_;
    std::uint64_t months_ = 0, years_ = 0;
    int start_day_ = 0, start_armies_ = 0, start_regiments_ = 0;
    std::int64_t start_men_ = 0;
    std::int64_t clock_ = 0;
    MilitaryCounters year_, total_;
    std::vector<MilitaryYear> years_rows_;
    std::vector<MilitaryStateRow> states_;
    std::vector<int> won_days_, lifted_days_, war_days_, war_gaps_, battle_days_;
    std::vector<std::string> long_sieges_, war_notes_;
    std::map<std::string, std::vector<std::string>> examples_;  // by kind, a few each
    std::map<std::string, int> example_counts_;
    std::map<std::string, std::string> dataset_controllers_;
    // Provinces controlled in play by a state not at war with their owner (taken from a third holder).
    std::map<std::string, std::pair<std::string, int>> third_party_;  // province -> controller, since
    std::vector<int> third_party_days_;
    std::vector<std::string> third_party_notes_;
    // Every stretch of a province held by someone other than its owner, as it goes (docs/audit/MILITARY_ENVIRONMENT_CONSOLIDATION.md).
    struct ControlSpan {
        std::string province, owner, controller, from;
        int first_day = 0, last_day = 0;
        std::array<int, kControlClasses> days{};
        std::string started_by;  // the last change of the province when it began
        bool owner_ally = false;  // the controller has an access relation with the owner
        int wars_at_start = 0;
    };
    std::map<std::string, ControlSpan> control_open_;
    std::vector<ControlSpan> control_closed_;
    std::array<std::int64_t, kControlClasses> control_days_{};
    std::array<int, kControlClasses> control_first_day_{};
    std::int64_t control_war_days_ = 0;
    std::string control_json() const;
    int s_today_ = 0;
    std::map<std::string, int> armies_end_;  // how each army ended
    std::vector<int> idle_max_, short_max_, enemy_max_, stuck_max_;  // per army, at its end (or the end of the run)
    std::vector<int> return_done_days_;  // P1.2.3: length of each forced return that ended
    std::map<std::string, std::int64_t> diagnostics_;  // the AI's counts seen the day before
    std::map<std::string, std::int64_t> discouraged_;  // P1.2.5: "reason:TAG>capital" -> months the AI gave it up
    // P1.2.6, the logistics over the run (docs/audit/MILITARY_LOGISTICS_AUDIT.md): at each close of
    // the month, the armies short of supply and the men they lost, by where they stood and why.
    struct Tally {
        std::int64_t army_months = 0, short_months = 0, attrition = 0, men_months = 0;
    };
    std::map<std::string, std::map<std::string, Tally>> logistics_;  // dimension -> class -> tally
    std::map<std::uint64_t, std::int64_t> attrition_today_;          // by army, at the close of the month
    std::map<std::string, std::int64_t> province_troops_, province_deficit_;  // grain asked by armies and not found, by province
    std::int64_t largest_army_ = 0;
    // P1.2.7: the supply at each close (GameState::supply_diagnostics), summed over the run: grain asked,
    // found locally, given by the market, not found; armies foraging and fed by their market; months
    // when the provinces gave other than the armies got (never); grain given by market; the people's
    // grain: what they lacked and the province-months short of a tenth of their need.
    std::map<std::string, std::int64_t> regional_;
    std::map<std::string, std::int64_t> regional_by_market_;
};

}  // namespace aeternum::sim
