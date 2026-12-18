#pragma once
// The start screen (docs/start-screen.md): scenario, nation catalogue, search,
// filters, recommended nations and the conditions to start a campaign. Pure
// logic over the campaign already loaded: the app draws it and starts the game
// through Application::start_campaign, the one start of a campaign.

#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "geo/issues.hpp"
#include "heraldry/heraldry.hpp"
#include "world/campaign.hpp"

namespace aeternum::game {

// One nation of the scenario, as the catalogue lists it. Nothing is completed:
// a missing capital or ruler stays empty and is shown as missing.
struct NationEntry {
    std::string tag, entity, name;
    std::string capital;     // name of the capital, "" = not documented
    std::string ruler;       // head of state, "" = not documented
    std::string region;      // macro-region of the census ("europe", "asia", ...)
    std::string type;        // entity type of the dataset ("kingdom", "republic", ...)
    std::string government;  // form of government, as written in the dataset
    std::size_t provinces = 0;  // provinces it holds at the start
    bool playable = false;
    std::string blocked_reason;  // why it cannot start a campaign ("" when playable)
    std::string search_key;      // folded name, tag, capital and name variants
};

// Can a campaign start with this nation? The simulation needs a territory: the
// economy, the armies and the map work on the provinces a state holds.
struct StartCheck {
    bool ok = false;
    std::string reason;
};
[[nodiscard]] StartCheck can_start_with(const world::Campaign& campaign, const world::Nation& nation);

struct StartFilter {
    std::string query;   // name, tag, capital or variant; case and accents ignored
    std::string region;  // "" = every region
    std::string type;    // "" = every type
    enum class Territory { Any, WithTerritory, WithoutTerritory } territory = Territory::Any;
    bool playable_only = false;
    // Phase 4.7: by name (the catalogue order) or by territory (most provinces first, then by name).
    enum class Sort { Name, Territory } sort = Sort::Name;
};

class NationCatalog {
public:
    // Every nation of the campaign, sorted by name (then tag).
    static NationCatalog build(const world::Campaign& campaign);
    [[nodiscard]] const std::vector<NationEntry>& entries() const { return entries_; }
    // Indices into entries() that pass the filter, in catalogue order.
    [[nodiscard]] std::vector<std::size_t> filter(const StartFilter& filter) const;
    [[nodiscard]] const NationEntry* find(std::string_view tag) const;
    // Values present in the data, for the filter buttons (sorted).
    [[nodiscard]] std::vector<std::string> regions() const;
    [[nodiscard]] std::vector<std::string> types() const;
    [[nodiscard]] std::size_t playable_count() const;

private:
    std::vector<NationEntry> entries_;
};

// Lowercase, without accents (Latin letters of UTF-8): "Città" -> "citta".
[[nodiscard]] std::string fold_for_search(std::string_view text);

// Italian names of the census macro-regions and of the entity types (labels only).
[[nodiscard]] std::string region_label(std::string_view region);

// Recommended nations (data/rules/start_screen.json): a stated criterion, not a
// hand-made list. Playable nations with at least `min_provinces` provinces
// whose primary symbol has one of `symbol_status` (a documented symbol, so no
// placeholder is put forward), the largest first, then by name; `count` of them.
struct StartScreenRules {
    std::size_t recommended_count = 8;
    std::size_t min_provinces = 5;
    std::vector<heraldry::HistoricalStatus> symbol_status{heraldry::HistoricalStatus::VerifiedHistorically,
                                                          heraldry::HistoricalStatus::DocumentedReconstruction};
    // Title shown above the map, by scenario id (a label; the scenario name is the fallback).
    std::map<std::string, std::string> titles;
};
[[nodiscard]] std::optional<StartScreenRules> load_start_screen_rules(const std::filesystem::path& path, geo::IssueLog& log);
[[nodiscard]] std::vector<std::string> recommended_nations(const NationCatalog& catalog, const heraldry::Registry* registry,
                                                           const StartScreenRules& rules);

// "Nazione casuale": a playable nation chosen by `seed` (the same seed, the same
// nation: reproducible in tests). "" when no nation is playable.
[[nodiscard]] std::string random_nation(const NationCatalog& catalog, std::uint64_t seed);

// Markdown report of the incomplete nations (no territory, no capital, no ruler,
// no symbol), without correcting anything (docs/reports/start-screen/).
[[nodiscard]] std::string incomplete_nations_report(const world::Campaign& campaign, const NationCatalog& catalog,
                                                    const heraldry::Registry* registry);

}  // namespace aeternum::game
