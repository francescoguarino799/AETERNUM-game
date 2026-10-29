#pragma once
// Political layer of a campaign as the player sees it: who holds a province
// and how sure we are, the card of an entity, the capitals to mark. Pure logic
// over WorldMap and Campaign, no graphics (docs/history.md).

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "geo/types.hpp"
#include "world/campaign.hpp"
#include "world/world_map.hpp"

namespace aeternum::game {

// Italian label of an attribution status ("attributed" -> "attribuita").
[[nodiscard]] std::string_view attribution_label(std::string_view attribution);
[[nodiscard]] std::string_view confidence_label(std::string_view confidence);
[[nodiscard]] std::string_view status_label(std::string_view status);
// Italian name of an entity type ("prince_bishopric" -> "principato ecclesiastico").
[[nodiscard]] std::string entity_type_label(std::string_view type);
// "vassallo di" / "signore di": `subject` is true when the entity is side a of the relation.
[[nodiscard]] std::string_view relation_label(std::string_view type, bool subject);

// Development detail for the F3 panel: rule, gap, sources of a province and of its holder.
[[nodiscard]] std::vector<std::string> province_sources(const world::Campaign& campaign, std::string_view province_id);

struct CapitalMarker {
    std::string tag;
    std::string name;      // capital name as documented
    geo::LonLat at;        // interior point of the capital's province (not the city itself)
    bool held = true;      // false when the capital province is held by someone else
};
[[nodiscard]] std::vector<CapitalMarker> capital_markers(const world::Campaign& campaign, const world::WorldMap& map);

}  // namespace aeternum::game
