#pragma once

#include <string_view>

namespace aeternum::world {

// Stable keys for provinces, sets and campaigns: [a-z0-9_]+, starting with a
// letter. They appear in saves and file paths, so nothing else is allowed.
[[nodiscard]] constexpr bool is_valid_key(std::string_view key) {
    if (key.empty() || key.size() > 64 || !(key[0] >= 'a' && key[0] <= 'z')) return false;
    for (const char c : key) {
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_')) return false;
    }
    return true;
}

// Nation tags: exactly three uppercase ASCII letters.
[[nodiscard]] constexpr bool is_valid_tag(std::string_view tag) {
    if (tag.size() != 3) return false;
    for (const char c : tag) {
        if (c < 'A' || c > 'Z') return false;
    }
    return true;
}

}  // namespace aeternum::world
