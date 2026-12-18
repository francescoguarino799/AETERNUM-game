#pragma once
// Selecting a state on the political map and what its information card says
// (docs/political-map.md). The card is built every time from the campaign the
// engine has loaded: there is no second table of states or rulers. A field the
// data does not have is either left out or shown as "Non documentato", never
// filled in. Pure logic: the drawing is in src/app/politics_ui.cpp.

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "game/map_query.hpp"
#include "game/political_map.hpp"
#include "world/campaign.hpp"
#include "world/world_map.hpp"

namespace aeternum::sim {
struct GameState;
}

namespace aeternum::game {

inline constexpr const char* kNotDocumented = "Non documentato";
inline constexpr const char* kUncertainData = "Dato incerto";

// What the player has selected on the political map.
struct StateSelection {
    std::optional<std::uint32_t> province;  // province record index
    std::string owner;                      // holder tag after the last refresh, "" = no holder
    bool open = false;                      // the card is shown
    int tab = 0;
};

// A click: the province under the cursor and its current holder. Anything that
// is not a province (sea, lake outside provinces, ocean) closes the card.
[[nodiscard]] StateSelection select_state(const world::Campaign* campaign, const world::WorldMap& map, const PickResult& pick);
// Holders can change while the card is open: the card follows the selected
// province. Returns true when the shown holder changed.
bool refresh_selection(StateSelection& selection, const world::Campaign& campaign, const world::WorldMap& map);

struct CardRow {
    std::string label;
    std::string value;
    std::string note;        // certainty, dates, where the court resides...
    bool missing = false;    // value is kNotDocumented / not determinable
    std::string tip{};       // shown on hover (a person, a family, a faction)
    std::string select{};    // a click selects it ("person:<id>", "family:<id>")
};
// ED-3.4: an image shown in a strip above a section's rows (a symbol, a flag, a variant, a version of the chronology):
// `key` is a repository path of an image or a "heraldry:" key the app renders (game::render_heraldic_key).
struct CardImage {
    std::string key;
    std::string caption, note;
    float aspect = 1.0f;  // width / height, before the image is decoded
};
struct CardSection {
    std::string title;
    std::vector<CardRow> rows;
    std::vector<CardImage> images{};
};
// A small chart drawn over the rows of the section with this title (the
// evolution of a province): (serial day, value) points in order, as steps.
struct CardChart {
    std::string section;
    std::vector<std::pair<int, int>> points;
    std::string unit;
};
// Tabs keep the card short; economy, army and diplomacy will be further tabs.
// A button on a tab: what the player can do there. Disabled actions say why.
struct CardAction {
    std::string id;     // e.g. "tax:2", "loan", "invest:<province>"
    std::string label;
    bool enabled = false;
    std::string reason;  // missing requirement when disabled
};
struct CardTab {
    std::string title;
    std::vector<CardSection> sections;
    std::vector<CardAction> actions;
};

// Reading order of the card (phase 2.7): header, head of state, key facts,
// then the secondary tabs. Every part is filled only from the campaign.
struct StateCard {
    bool is_state = false;      // false: the selected province has no holder
    std::string tag;
    std::string entity;         // stable id in the historical dataset (heraldry, sources)
    std::string title;          // display name of the state (or of the province)
    std::string subtitle;       // kind of polity, or why there is no state
    std::string government;     // form of government as documented ("" = not documented)
    std::array<std::uint8_t, 3> color{0, 0, 0};  // political colour (band under the header)
    CardSection head;               // sovereign or head of government (empty for a province without state)
    std::vector<CardRow> facts;     // key facts shown large: capital, provinces, territory
    std::vector<CardRow> fact_notes;  // smaller lines under the facts (seat of power, census region)
    std::vector<CardTab> tabs;      // secondary information; a tab exists only if it has rows
    std::vector<CardChart> charts;  // by section title, in any tab
};

// First row with this label anywhere in the card (head, facts, tabs), or null.
[[nodiscard]] const CardRow* find_row(const StateCard& card, std::string_view label);

// Monarchy-like polities have a sovereign and possibly an heir; republics,
// leagues, confederations, orders and ecclesiastical states have a head of
// government instead and no heir row.
[[nodiscard]] bool is_hereditary_kind(std::string_view entity_type);

// `political` (may be null) adds the territory counted on the drawn shapes.
[[nodiscard]] StateCard build_state_card(const world::Campaign& campaign, const world::WorldMap& map,
                                         const PoliticalMap* political, const StateSelection& selection);
// ED-3.5: the "Territorio" tab of a state in a running game: what it owns, holds and claims, its capital, the parts of its
// territory on the real land borders, and its recent territorial changes.
void add_territory_tab(StateCard& card, const sim::GameState& state, const world::WorldMap& map);

// Phase 2.9: when the national panel's model (the card with its tabs, built from the simulation) can be reused instead
// of built again. The card changes with the game, not with the frame: the key holds what the card is built from or is
// changed by (the game session, the days simulated, the length of the log, the state played, the province and holder
// shown, the person or family in focus, a revision the interface moves on every action it takes); and the model is
// never older than kMaxAgeNs, so a change that reached the game by a path the key does not see shows within that
// time. Layout, scale, window size and tab are not in the key: the page is laid out every frame from the model.
struct CardModelKey {
    std::uint64_t session = 0, days = 0, log = 0, revision = 0;
    std::int64_t province = -1;
    std::string owner, player, focus;
    int range = 0;
    friend bool operator==(const CardModelKey&, const CardModelKey&) = default;
};
// Phase 2.11 (docs/reports/gui/PHASE_2_11_PERFORMANCE.md): the model in parts, each rebuilt on its own, so that a frame
// never rebuilds the whole model (12–14 ms for a large state at war) because the game moved on or time passed. The
// base (header, facts, the symbol, diplomacy: cheap) and the part whose tab is shown are rebuilt as soon as the game
// changes or kMaxAgeNs passes; a hidden part (only its tab's title is seen) when its age reaches a longer limit, one per
// frame and only in a frame that built no other part, and at once, as the part shown, when its tab is opened. A new
// state, game session, player or focus rebuilds every part at once.
enum class CardPart : std::uint8_t { Base, Economy, War, Trade, Court, Politics };
inline constexpr std::size_t kCardParts = 6;
[[nodiscard]] const char* card_part_name(CardPart part);
struct CardParts {
    std::array<bool, kCardParts> built{};             // the part holds a model of the current state (identity)
    std::array<bool, kCardParts> stale{};             // the game changed since it was built
    std::array<std::uint64_t, kCardParts> built_at{};  // when (ns)
    std::array<std::vector<CardTab>, kCardParts> tabs;  // the tabs each part adds (Base: unused, its tabs are in base)
    StateCard base;                                    // header, facts, notes and the base's own tabs
    CardModelKey key;                                  // what the parts were built for
    std::uint64_t builds = 0;                          // parts built since the start (script "card cache")
};
// The key's fields that make it another card (not the same card later in the game).
[[nodiscard]] bool same_card_identity(const CardModelKey& a, const CardModelKey& b);
// What to rebuild this frame (pure, tests/test_card_parts.cpp). `visible`: the part of the tab shown, or -1 (no tab
// shown: the bar's view of the state played). `identity`: everything is rebuilt. max_age_ns for the base and the part
// shown, hidden_max_age_ns for the others.
[[nodiscard]] std::vector<CardPart> card_parts_due(const CardParts& parts, int visible, std::uint64_t now_ns, std::uint64_t max_age_ns,
                                                   std::uint64_t hidden_max_age_ns, bool identity);
// The part that adds the tab with this title (Base when the base card has it or for "Panoramica"), or -1.
[[nodiscard]] int card_part_of(const CardParts& parts, const std::string& tab_title);

class CardModelCache {
public:
    static constexpr std::uint64_t kMaxAgeNs = 250'000'000;  // a quarter of a second
    static constexpr std::uint64_t kHiddenMaxAgeNs = 2'000'000'000;  // phase 2.11: a hidden tab (its title only is seen)
    [[nodiscard]] bool fresh(const CardModelKey& key, std::uint64_t now_ns) const {
        return valid_ && key == key_ && now_ns >= stored_at_ && now_ns - stored_at_ < kMaxAgeNs;
    }
    void store(const CardModelKey& key, std::uint64_t now_ns) {
        key_ = key;
        stored_at_ = now_ns;
        valid_ = true;
    }
    void clear() { valid_ = false; }
    std::uint64_t hits = 0, builds = 0;

private:
    CardModelKey key_;
    std::uint64_t stored_at_ = 0;
    bool valid_ = false;
};

}  // namespace aeternum::game
