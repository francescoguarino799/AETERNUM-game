#pragma once
// Thematic maps (docs/cartography.md): economy, religion and evolution of the
// provinces as colours, legend, notes on what is missing, and the lines a
// tooltip or the panel shows for one province. Read only: building a map never
// changes the simulation. Pure logic, no GL.

#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "game/map_query.hpp"
#include "game/state_card.hpp"
#include "geo/issues.hpp"
#include "sim/economy.hpp"
#include "sim/simulation.hpp"
#include "world/campaign.hpp"
#include "world/world_map.hpp"

namespace aeternum::game {

enum class Theme { Economy, Religion, Evolution };

struct ThemeRules {
    Rgba no_data{168, 164, 156, 255};
    std::vector<int> economy_bounds;  // upper bounds of the development classes
    std::vector<Rgba> economy_colors;  // one more than the bounds
    std::map<std::string, Rgba> religion_colors;
    Rgba unchanged{214, 206, 186, 255}, control_changed{198, 154, 98, 255}, occupied{172, 86, 62, 255};
    std::vector<int> development_bounds;  // gained points: upper bounds
    std::vector<Rgba> development_colors;
};
[[nodiscard]] std::optional<ThemeRules> load_theme_rules(const std::filesystem::path& file, geo::IssueLog& log);

struct LegendEntry {
    Rgba color{0, 0, 0, 255};
    std::string label;
    std::size_t provinces = 0;  // provinces drawn in this colour
};

struct ThematicMap {
    Theme theme = Theme::Economy;
    std::string title;
    std::vector<Rgba> colors;  // by province feature
    std::vector<LegendEntry> legend;
    std::vector<std::string> notes;  // what the map does not show, and why
    std::size_t with_data = 0, without_data = 0;
};

struct ThemeContext {
    const world::WorldMap& map;
    const world::Campaign* campaign = nullptr;
    const sim::GameState* state = nullptr;   // null: no game running (only the scenario)
    const sim::EconomyRules* economy = nullptr;
};

[[nodiscard]] ThematicMap thematic_map(Theme theme, const ThemeContext& ctx, const ThemeRules& rules);
// The colour of a religion: the rules' own, else one made from its name (stable).
[[nodiscard]] Rgba religion_color(const ThemeRules& rules, const std::string& religion);
// The class of a development value (index into economy_colors).
[[nodiscard]] std::size_t economy_class(const ThemeRules& rules, int development);

// What one province shows in a theme (index into map.provinces): tooltip and panel.
[[nodiscard]] std::vector<CardRow> theme_rows(Theme theme, const ThemeContext& ctx, std::uint32_t province);
[[nodiscard]] const char* theme_name(Theme theme);

// Development of a province through the game, as steps, from `from_day` to today.
struct SeriesPoint {
    int day = 0;
    int value = 0;
};
struct ProvinceSeries {
    std::vector<SeriesPoint> points;  // the first at from_day, the last today
    int start = 0, end = 0, low = 0, high = 0;
    bool truncated = false;  // the oldest changes were dropped (kProvinceHistoryMax)
    bool recorded = false;   // false: nothing changed in this province since the record began
    std::vector<std::string> events;  // most recent first: date and what changed
};
enum class HistoryRange { Game, TenYears, OneYear };
[[nodiscard]] int range_start_day(const sim::GameState& state, HistoryRange range);
[[nodiscard]] ProvinceSeries development_series(const sim::GameState& state, const world::Campaign& campaign, const std::string& province, int from_day);
// The evolution section of the panel for one province: rows plus the series.
// Phase 2.7: the development of a province through the game, as a section (span, record notes, events) and its chart
// (the province panel draws both, with the three spans as buttons: view:range:game|10y|1y).
[[nodiscard]] CardSection evolution_section(const sim::GameState& state, const world::Campaign& campaign, const std::string& province, HistoryRange range,
                                            CardChart& chart);

}  // namespace aeternum::game
