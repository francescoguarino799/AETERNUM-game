#pragma once
// E4.5.2: where armies stand, what they eat and what it costs them; what the AI saw before each siege; why wars fall idle
// (docs/audit/MILITARY_LOGISTICS_E452.md). It only looks: not saved, not in the checksum, read by no rule. Reading it:
// tools/validation/, and the JSON it writes. Null in GameState unless asked for.

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace aeternum::sim {

struct GameState;
struct MilitaryRules;
struct Army;
class MovementGraph;

class LogisticsStats {
public:
    // One territory and one activity: "enemy|siege". Territory: national | conquered | allied | neutral | enemy | stateless.
    // Activity: battle | retreat | quarters | siege | occupying | march | stationary.
    struct Cell {
        std::int64_t men_days = 0, army_days = 0, tired_men_days = 0, cold_men_days = 0, heat_men_days = 0;
        std::int64_t army_months = 0, men_at_close = 0, army_months_short = 0;
        std::int64_t lost_hunger = 0, lost_in_battle_months = 0;
        std::int64_t need = 0, local = 0, regional = 0, carried = 0;  // milli-tonnes of grain, at the closes
        std::int64_t supply_men = 0;                                  // supply x men, at the closes
    };
    struct ShortMonth {  // an army short of grain at the close of a month
        int day = 0;
        std::string owner, province, cell;
        int men = 0, supply = 0, loss = 0, fatigue = 0, regiments = 0;
        std::int64_t need = 0, local = 0, regional = 0, carried = 0, stock = 0, produced = 0;
        std::int64_t provisions_left = 0;
    };
    struct SiegeNote {
        int day = 0;
        std::string tag, province, holder;
        std::string kind;      // start | continue | reinforce | abort | change_target | wait
        std::string why;
        std::int64_t men = 0, men_with_reinforcements = 0;
        int garrison = 0, fatigue = 0, progress = 0;
        std::int64_t carried = 0, grain = 0, grown = 0;
        int days = -1, men_left = 0, collapse_day = -1, famine_day = -1, hunger_day = -1, pace = 1000;
        std::int64_t lost_climate = 0, lost_hunger = 0;
        int value = 0, acceptable = 0;
        int loss_share = 0;    // of its men, what the forecast says
    };

    // Daily, after the day's systems.
    void observe(const GameState& state, const MilitaryRules& rules);
    // At the close of the month, from the supply itself: what one army asked, found and lost.
    void note_supply(const GameState& state, const MilitaryRules& rules, const Army& army, std::int64_t need, std::int64_t local, std::int64_t regional, std::int64_t carried, int supply);
    void note_hunger(const GameState& state, const MilitaryRules& rules, const Army& army, int loss);
    void note_siege(SiegeNote note) { sieges_.push_back(std::move(note)); }
    // One snapshot of the world, for the external analysis of the supply lines.
    void snapshot(const GameState& state);

    [[nodiscard]] std::string to_json(const GameState& state) const;
    [[nodiscard]] const std::map<std::string, Cell>& cells() const { return cells_; }
    [[nodiscard]] const std::vector<SiegeNote>& sieges() const { return sieges_; }
    [[nodiscard]] std::int64_t hunger_total() const;

private:
    std::map<std::string, Cell> cells_;
    std::vector<ShortMonth> short_;
    std::vector<SiegeNote> sieges_;
    std::map<std::uint64_t, std::size_t> open_rows_;
    // Days of this month each army has spent outside its supply lines, and what the closes make of them.
    std::map<std::uint64_t, int> days_out_;
    std::int64_t paid_out_men_days_ = 0;      // at the close outside: men x 30, what the month's hunger is charged on
    std::int64_t real_out_men_days_ = 0;      // the men-days really spent outside, by any army, whatever it was doing at the close
    std::int64_t months_out_at_close_ = 0, months_out_short_stay_ = 0, months_home_at_close_after_days_out_ = 0;
    std::vector<std::string> snapshots_;  // JSON texts
};

// Where this army stands and what it is doing, as the report names it.
[[nodiscard]] std::string logistics_territory(const GameState& state, const MilitaryRules& rules, const Army& army);
[[nodiscard]] std::string logistics_activity(const GameState& state, const Army& army);

// The land graph as the engine sees it, with some of its own paths to check any external reading against.
[[nodiscard]] std::string logistics_graph_json(const GameState& state, const MovementGraph& graph, const MilitaryRules& rules);

}  // namespace aeternum::sim
