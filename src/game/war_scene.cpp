#include "game/war_scene.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <tuple>

namespace aeternum::game {

namespace {

constexpr float kPi = std::numbers::pi_v<float>;

// A fixed small hash (FNV-1a) and a step of a 32-bit generator: the scenes' own,
// apart from the campaign's random stream.
std::uint32_t mix32(std::uint64_t v) {
    std::uint32_t h = 2166136261u;
    for (int i = 0; i < 8; ++i) {
        h ^= static_cast<std::uint32_t>((v >> (i * 8)) & 0xffu);
        h *= 16777619u;
    }
    return h;
}
float unit(std::uint32_t& state) {  // 0..1
    state = state * 1664525u + 1013904223u;
    return static_cast<float>(state >> 8) / static_cast<float>(1u << 24);
}

BattleSide side_of(const sim::GameState& s, const std::string& tag, const std::vector<std::uint64_t>& armies, int engaged, int losses) {
    BattleSide side;
    side.tag = tag;
    side.armies = armies;
    side.engaged = engaged;
    side.losses = losses;
    std::int64_t morale = 0, max_morale = 0;
    int best = -1;
    for (const std::uint64_t id : armies) {
        const auto a = s.armies.find(id);
        if (a == s.armies.end()) continue;
        for (const sim::Regiment& r : a->second.regiments) {
            side.men += r.men;
            morale += r.morale;
            max_morale += r.max_morale;
        }
        // The battle counts the best commander of the side (the first of the highest skill).
        if (const auto c = s.commanders.find(a->second.commander); c != s.commanders.end() && c->second.skill > best) {
            best = c->second.skill;
            side.commander = c->first;
            side.commander_name = c->second.name;
            side.commander_skill = c->second.skill;
        }
    }
    side.morale_permille = max_morale > 0 ? static_cast<int>(morale * 1000 / max_morale) : 0;
    return side;
}

BattleView view_of(const sim::GameState& s, const sim::MilitaryRules& r, const sim::Battle& b, int even_margin) {
    BattleView v;
    v.id = b.id;
    v.province = b.province;
    v.attacker = side_of(s, b.attacker, b.attackers, b.attacker_engaged, b.attacker_losses);
    v.defender = side_of(s, b.defender, b.defenders, b.defender_engaged, b.defender_losses);
    v.day = b.days;
    v.max_days = r.combat.max_days;
    const int gap = v.attacker.morale_permille - v.defender.morale_permille;
    v.trend = gap > even_margin ? BattleTrend::AttackerAhead : gap < -even_margin ? BattleTrend::DefenderAhead : BattleTrend::Even;
    return v;
}

}  // namespace

const char* battle_trend_text(BattleTrend trend) {
    switch (trend) {
        case BattleTrend::Even: return "esito incerto";
        case BattleTrend::AttackerAhead: return "l'attaccante prevale";
        case BattleTrend::DefenderAhead: return "il difensore prevale";
    }
    return "";
}

std::vector<BattleView> battle_views(const sim::GameState& s, const sim::MilitaryRules& r, int even_margin) {
    std::vector<BattleView> out;
    for (const auto& [id, b] : s.battles) out.push_back(view_of(s, r, b, even_margin));
    return out;
}

std::optional<BattleView> battle_view(const sim::GameState& s, const sim::MilitaryRules& r, std::uint64_t battle, int even_margin) {
    const auto it = s.battles.find(battle);
    if (it == s.battles.end()) return std::nullopt;
    return view_of(s, r, it->second, even_margin);
}

std::string battle_winner(const sim::GameState& s, const std::string& province) {
    const std::string lead = "battaglia di " + province + " (";
    for (auto it = s.log.rbegin(); it != s.log.rend() && it->day >= s.today - 1; ++it)
        if (it->kind == "battle_won" && it->text.rfind(lead, 0) == 0) return it->subject;
    return {};
}

std::vector<std::string> full_scenes(std::vector<SceneCandidate> in, std::size_t max_full) {
    std::sort(in.begin(), in.end(), [](const SceneCandidate& a, const SceneCandidate& b) {
        return std::tuple(!a.player, -a.men, a.key) < std::tuple(!b.player, -b.men, b.key);
    });
    std::vector<std::string> out;
    for (std::size_t i = 0; i < in.size() && i < max_full; ++i) out.push_back(in[i].key);
    return out;
}

std::vector<FieldSlot> battle_field(const std::vector<float>& attacker_depths, const std::vector<float>& defender_depths, float gap) {
    // Facing the other line, a little turned towards the viewer so the figures read.
    constexpr float kTurn = 0.35f;
    std::vector<FieldSlot> out;
    for (const auto& [depths, sign] : {std::pair{&attacker_depths, -1.0f}, std::pair{&defender_depths, 1.0f}}) {
        float behind = gap * 0.5f;
        for (std::size_t i = 0; i < depths->size(); ++i) {
            const float d = (*depths)[i];
            FieldSlot slot;
            slot.x = sign * (behind + d * 0.5f);
            slot.z = i == 0 ? 0.0f : (i % 2 == 1 ? 0.8f : -0.8f);  // the reserves a little aside
            slot.yaw = sign < 0 ? kPi * 0.5f - kTurn : -kPi * 0.5f + kTurn;
            out.push_back(slot);
            behind += d * 0.7f;
        }
    }
    return out;
}

FigurePose combat_pose(bool front_rank, bool attacker, float seconds, std::uint32_t seed, int morale_permille) {
    std::uint32_t st = mix32(seed);
    const float offset = unit(st), speed = 0.85f + 0.3f * unit(st);
    FigurePose p;
    const float t = seconds * speed + offset;
    const float cycle = t - std::floor(t);  // 0..1
    if (front_rank) {
        // A blow: a quick step and lean forward, then back. The side that came presses harder.
        const float blow = cycle < 0.3f ? std::sin(cycle / 0.3f * kPi) : 0.0f;
        p.lunge = (attacker ? 0.4f : 0.25f) * blow;
        p.lean = (attacker ? 0.3f : 0.2f) * blow - 0.05f;
    } else {
        p.lean = 0.04f * std::sin(t * 2 * kPi);  // the ranks behind sway
    }
    if (morale_permille < 300) {  // wavering: they hold back
        p.lean -= 0.12f;
        p.lunge = std::min(p.lunge, 0.1f) - 0.1f;
    }
    p.lunge = std::clamp(p.lunge, -0.45f, 0.45f);
    p.lean = std::clamp(p.lean, -0.35f, 0.35f);
    return p;
}

int fallen_figures(int losses, int engaged, int max_fallen) {
    if (engaged <= 0 || losses <= 0 || max_fallen <= 0) return 0;
    const std::int64_t n = (2LL * max_fallen * std::min(losses, engaged) + engaged) / (2LL * engaged);
    return static_cast<int>(std::clamp<std::int64_t>(n, 0, max_fallen));
}

std::vector<Fallen> fallen_layout(std::uint64_t battle, int attacker_fallen, int defender_fallen, float gap, float depth) {
    std::uint32_t st = mix32(battle * 0x9e3779b97f4a7c15ull);
    std::vector<Fallen> out;
    for (int i = 0; i < attacker_fallen + defender_fallen; ++i) {
        Fallen f;
        f.attacker = i < attacker_fallen;
        // Each side falls mostly on its own half of the gap.
        const float side = f.attacker ? -1.0f : 1.0f;
        f.x = side * gap * 0.5f * (0.15f + 0.8f * unit(st));
        f.z = (unit(st) - 0.5f) * depth;
        f.yaw = unit(st) * 2 * kPi;
        out.push_back(f);
    }
    return out;
}

SiegeScene siege_scene(const sim::SiegeView& v, const sim::MilitaryRules::Sieges::Phases& ph, MiniDetail detail, const WarSceneRules& r) {
    SiegeScene scene;
    // The stage reached by the progress (0 encirclement, 1 preparation, 2 attrition, 3 pressure,
    // 4 breach): a stalled siege keeps what it built.
    int stage = 0;
    if (v.progress >= ph.pressure) stage = 4;
    else if (v.progress >= ph.attrition) stage = 3;
    else if (v.progress >= ph.preparation) stage = 2;
    else if (v.days > ph.encirclement_days) stage = 1;
    scene.damage = stage >= 4 ? 2 : stage >= 3 ? 1 : 0;
    scene.props.push_back({stage >= 4 ? "fortress_breached" : "fortress", 0, 0, 0.0f, false});
    const bool working = v.phase != sim::SiegePhase::Stalled && v.phase != sim::SiegePhase::Suspended;
    scene.army_offset_z = r.camp_radius * 0.75f;
    // The camp: behind and beside the city, an arc of tents in the besieger's colours.
    const int tents = detail == MiniDetail::Far ? 1 : std::clamp(v.besiegers / std::max(1, r.tent_men), 1, std::max(1, r.max_tents));
    for (int i = 0; i < tents; ++i) {
        const float a = tents == 1 ? -0.75f * kPi : -kPi + kPi * (static_cast<float>(i) + 0.5f) / static_cast<float>(tents);
        const float x = std::cos(a) * r.camp_radius, z = std::sin(a) * r.camp_radius * 0.8f;
        scene.props.push_back({"tent", x, z, std::atan2(-x, -z), true});
    }
    if (detail != MiniDetail::Far) {
        // Engines facing the walls: front = (sin yaw, cos yaw).
        auto facing_centre = [](float x, float z) { return std::atan2(-x, -z); };
        const int trebuchets = stage >= 2 ? 2 : stage >= 1 ? 1 : 0;
        const float tx[2] = {-r.camp_radius * 0.8f, r.camp_radius * 0.8f}, tz[2] = {r.camp_radius * 0.3f, r.camp_radius * 0.25f};
        for (int i = 0; i < trebuchets; ++i) scene.props.push_back({"trebuchet", tx[i], tz[i], facing_centre(tx[i], tz[i]), true});
        if (stage >= 3) {
            const float x = r.camp_radius * 0.3f, z = r.camp_radius * 0.45f;
            scene.props.push_back({"siege_tower", x, z, facing_centre(x, z), true});
        }
        scene.shooting = working && trebuchets > 0;
    }
    scene.smoke = scene.damage >= 1;
    return scene;
}

std::optional<float> shot_phase(float seconds, std::uint32_t seed, float period) {
    if (period <= 0) return std::nullopt;
    std::uint32_t st = mix32(seed);
    const float t = std::fmod(seconds + unit(st) * period, period) / period;
    constexpr float kFlight = 0.35f;
    if (t < kFlight) return t / kFlight;
    return std::nullopt;
}

}  // namespace aeternum::game
