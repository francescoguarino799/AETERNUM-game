#pragma once
// Binary cache format ".aegeo" (little-endian), documented in docs/geodata.md.

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "world/world_map.hpp"

namespace aeternum::world {

inline constexpr std::uint32_t kWorldMapFormatVersion = 5;

// Returns an empty string on success, otherwise the error.
[[nodiscard]] std::string write_world_map(const std::filesystem::path& path, const WorldMap& map);

// Validates structure and every index range; never trusts sizes blindly.
// Critical problems (format, indices out of range, coordinates not finite,
// duplicate province ids, a province listed as its own neighbour) make the
// read fail: the game cannot start on such a file.
[[nodiscard]] std::optional<WorldMap> read_world_map(const std::filesystem::path& path, std::string& error);
// Non-critical problems of a map that was read: the game starts and lists
// them (asymmetric neighbours, provinces without area or with a label point
// outside their bounds). The full topological checks are in
// aeternum_provinces validate (docs/topology.md).
[[nodiscard]] std::vector<std::string> world_map_warnings(const WorldMap& map);

// Reads only the header (fast freshness check).
[[nodiscard]] std::optional<std::uint64_t> read_world_map_fingerprint(const std::filesystem::path& path);

}  // namespace aeternum::world
