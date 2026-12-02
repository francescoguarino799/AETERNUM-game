#pragma once
// Battles and sieges as the map and the panels show them (docs/military.md,
// "Battaglie e assedi sulla mappa"). Pure logic, no OpenGL: everything here is
// read from the simulation (sim::Battle, sim::siege_view) and turned into what
// is drawn: the data of a panel, where the two sides stand, the poses of the
// figures, the camp and the engines around a besieged city. Nothing here
// writes the state: the drawing is app/miniature_ui.cpp and app/army_ui.cpp.
//
// The motion of the figures depends on the clock of the interface and on fixed
// seeds (the battle's id, the province), never on the random stream of the
// campaign: a battle seen or unseen ends the same way.

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "game/miniatures.hpp"
#include "sim/military.hpp"
#include "sim/simulation.hpp"

namespace aeternum::game {


// --- battles -----------------------------------------------------------------------------------

struct BattleSide {
    std::string tag;
    std::vector<std::uint64_t> armies;
    int engaged = 0;   // men brought to the field (sim::Battle::*_engaged)
    int men = 0;       // men standing now
    int losses = 0;    // men lost in this battle
    int morale_permille = 0;  // morale left, thousandths of the full morale of its regiments
    std::uint64_t commander = 0;  // the one whose skill the battle counts (the best of the side), 0 = none
    std::string commander_name;
    int commander_skill = 0;
};
// Who is closer to breaking: the battle ends when a side's morale is gone.
enum class BattleTrend { Even, AttackerAhead, DefenderAhead };
[[nodiscard]] const char* battle_trend_text(BattleTrend trend);  // Italian
struct BattleView {
    std::uint64_t id = 0;
    std::string province;
    BattleSide attacker, defender;  // attacker: the side that came; defender: the one that held the field
    int day = 0, max_days = 0;      // days fought; after max_days the attacker withdraws
    BattleTrend trend = BattleTrend::Even;
};
// Every battle going on, by id. A morale gap under `even_margin` thousandths is Even.
[[nodiscard]] std::vector<BattleView> battle_views(const sim::GameState& state, const sim::MilitaryRules& rules, int even_margin = 100);
[[nodiscard]] std::optional<BattleView> battle_view(const sim::GameState& state, const sim::MilitaryRules& rules, std::uint64_t battle,
                                                    int even_margin = 100);

// Who won the battle that has just ended in `province`, as the journal of the simulation says
// ("battle_won", today or yesterday); "" when it says nothing.
[[nodiscard]] std::string battle_winner(const sim::GameState& state, const std::string& province);

// --- what is worth a full scene --------------------------------------------------------------------

// A battle or a siege on screen. Full scenes (figures facing each other, camp and engines)
// are limited, so that a world at war stays readable and light: the player's first, then
// the largest, then the id; the others get the compact marker only.
struct SceneCandidate {
    std::string key;     // "battle:<id>" or "siege:<province>"
    bool player = false;  // the governed state takes part
    int men = 0;          // on both sides
};
[[nodiscard]] std::vector<std::string> full_scenes(std::vector<SceneCandidate> on_screen, std::size_t max_full);

// --- the field of a battle --------------------------------------------------------------------------

// Where the armies of a battle stand: the attackers on the left of the province's
// point, the defenders on the right, each line facing the other, `gap` metres apart.
// Several armies of a side stand one behind the other. Metres on the ground (x right,
// z towards the viewer) and the yaw of each army (radians, as march_yaw).
struct FieldSlot {
    float x = 0, z = 0, yaw = 0;
};
[[nodiscard]] std::vector<FieldSlot> battle_field(const std::vector<float>& attacker_depths, const std::vector<float>& defender_depths, float gap);

// The pose of one figure (radians, metres): leaning forward (lean > 0) or back,
// lying (roll), lifted, pushed forward along its facing (lunge). Drawn only.
struct FigurePose {
    float lean = 0, roll = 0, lift = 0, lunge = 0;
};
// A figure of a side in battle, by its place in the formation (front ranks strike,
// the others brace), the clock (seconds), a fixed seed and the morale of its side
// (wavering when low). Periodic and bounded: |lunge| <= 0.45 m, |lean| <= 0.35 rad.
[[nodiscard]] FigurePose combat_pose(bool front_rank, bool attacker, float seconds, std::uint32_t seed, int morale_permille);
// Fallen figures drawn on the field between the lines: their share of `max_fallen`
// follows the share of men lost (both sides), rounded; never more than max_fallen.
[[nodiscard]] int fallen_figures(int losses, int engaged, int max_fallen);
// Where they lie (metres around the centre, inside the gap) and how they are turned:
// fixed by the battle's id, so they do not jump from one frame to the next.
struct Fallen {
    float x = 0, z = 0, yaw = 0;
    bool attacker = false;  // whose colours they wear
};
[[nodiscard]] std::vector<Fallen> fallen_layout(std::uint64_t battle, int attacker_fallen, int defender_fallen, float gap, float depth);

// --- sieges ------------------------------------------------------------------------------------------

// A piece of scenery of a siege: a model category (fortress, fortress_breached, tent,
// trebuchet, siege_tower), metres around the province's point (x right, z towards the
// viewer), yaw, and whether it takes the besieger's colour (tents) or the holder's (the city).
struct SceneProp {
    std::string category;
    float x = 0, z = 0, yaw = 0;
    bool besieger_colour = false;
};
struct SiegeScene {
    std::vector<SceneProp> props;
    float army_offset_z = 0;  // the besieging armies stand this far in front of the walls (metres)
    bool shooting = false;    // engines at work (not stalled or suspended)
    bool smoke = false;       // the walls are breached or under pressure
    int damage = 0;           // 0 intact, 1 pressed, 2 breached (from the phase)
};
// The scene of a siege as the simulation reports it (sim::siege_view): the city and,
// growing with the phase, the camp (one tent per tent_men besiegers, at least one,
// at most max_tents), the engines (none while encircling, a trebuchet while
// preparing, two from the attrition on, a siege tower at the walls from the pressure
// on) and the breached walls at the breach. Fewer pieces at far zoom.
// The engines follow the progress reached (`phases`: military.json sieges.phases), so a siege that
// stalls keeps its camp and engines, idle.
[[nodiscard]] SiegeScene siege_scene(const sim::SiegeView& siege, const sim::MilitaryRules::Sieges::Phases& phases, MiniDetail detail,
                                     const WarSceneRules& rules);

// A stone of a trebuchet in flight, for the drawing: where along its arc (0..1) at
// this second, or nothing between shots. Fixed period per engine.
[[nodiscard]] std::optional<float> shot_phase(float seconds, std::uint32_t seed, float period);


}  // namespace aeternum::game
