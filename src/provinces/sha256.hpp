#pragma once
// SHA-256 (FIPS 180-4), used to fingerprint province geometries so that any
// change to a reviewed boundary is detected.

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace aeternum::provinces {

// Lowercase hexadecimal digest of `data`.
[[nodiscard]] std::string sha256_hex(std::string_view data);
// Digest of a file read in 1 MB pieces (the environment rasters are over 1 GB);
// nullopt when it cannot be read.
[[nodiscard]] std::optional<std::string> sha256_file_hex(const std::filesystem::path& file);

}  // namespace aeternum::provinces
