#pragma once
// SHA-256 (FIPS 180-4), used to fingerprint province geometries so that any
// change to a reviewed boundary is detected.

#include <string>
#include <string_view>

namespace aeternum::provinces {

// Lowercase hexadecimal digest of `data`.
[[nodiscard]] std::string sha256_hex(std::string_view data);

}  // namespace aeternum::provinces
