#pragma once
// Diagnostic map (mode 5): the findings of the last province validation
// (build/reports/provinces/diagnostics.geojson, written by
// `aeternum_provinces validate`) shown on the map. Read only: nothing here
// changes the province data. Pure logic, no graphics.

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "geo/types.hpp"
#include "world/world_map.hpp"

namespace aeternum::game {

using Rgba = std::array<std::uint8_t, 4>;

enum class Severity { Review, Warning, Error };  // ordered: worst last

struct Finding {
    Severity severity = Severity::Review;
    std::string code;      // e.g. "border.not_coincident"
    std::string province;  // may be empty (gaps)
    std::string other;
    std::string message;
    geo::LonLat at;
};

struct Diagnostics {
    std::vector<Finding> findings;
    std::size_t errors = 0, warnings = 0, reviews = 0;
    // Findings of one province (as province or as the other one), worst first.
    [[nodiscard]] std::vector<const Finding*> of(std::string_view province) const;
};

// Parses a diagnostics.geojson text. Unknown levels are skipped; a malformed
// file gives nullopt and a message.
[[nodiscard]] std::optional<Diagnostics> parse_diagnostics(const std::string& text, std::string& error);

[[nodiscard]] Rgba severity_color(Severity s);
// Province fill: the worst finding that names the province; clean
// provinces in a pale neutral tone so the findings stand out.
[[nodiscard]] std::vector<Rgba> diagnostic_colors(const world::WorldMap& map, const Diagnostics& diagnostics);
[[nodiscard]] std::string_view severity_name(Severity s);

}  // namespace aeternum::game
