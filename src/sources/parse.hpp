#pragma once
// JSON parsing of the registry and of provenance files. Parsing checks the
// structure (types, required fields, enumerated values, unknown keys); the
// cross-file rules live in validator.hpp.

#include <filesystem>
#include <optional>
#include <string_view>

#include "geo/issues.hpp"
#include "sources/model.hpp"

namespace aeternum::sources {

inline constexpr std::string_view kRegistrySchema = "aeternum-sources/1";
inline constexpr std::string_view kProvenanceSchema = "aeternum-provenance/1";

[[nodiscard]] std::optional<Registry> parse_registry(std::string_view text, std::string_view context, geo::IssueLog& log);
[[nodiscard]] std::optional<ProvenanceFile> parse_provenance(std::string_view text, std::string_view context,
                                                             geo::IssueLog& log);

[[nodiscard]] std::optional<Registry> load_registry(const std::filesystem::path& path, geo::IssueLog& log);
[[nodiscard]] std::optional<ProvenanceFile> load_provenance(const std::filesystem::path& path, geo::IssueLog& log);

}  // namespace aeternum::sources
