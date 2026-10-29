#include "map/text.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace aeternum::map {

namespace {

// Base letter for code points U+00C0..U+017F (Latin-1 Supplement and Latin
// Extended-A); 0 = no plain-letter equivalent.
char fold_latin(unsigned int cp) {
    static const char* const kLatin1 =
        "AAAAAAACEEEEIIII"  // C0-CF
        "DNOOOOO*OUUUUYTs"  // D0-DF
        "aaaaaaaceeeeiiii"  // E0-EF
        "dnooooo/ouuuuyty"; // F0-FF
    static const char* const kExtendedA =
        "AaAaAaCcCcCcCcDd"  // 100-10F
        "DdEeEeEeEeEeGgGg"  // 110-11F
        "GgGgHhHhIiIiIiIi"  // 120-12F
        "IiJjJjKkkLlLlLlL"  // 130-13F
        "lLlNnNnNnnNnOoOo"  // 140-14F
        "OoOoRrRrRrSsSsSs"  // 150-15F
        "SsTtTtTtUuUuUuUu"  // 160-16F
        "UuUuWwYyYZzZzZzs"; // 170-17F
    if (cp >= 0xC0 && cp <= 0xFF) return kLatin1[cp - 0xC0];
    if (cp >= 0x100 && cp <= 0x17F) return kExtendedA[cp - 0x100];
    return 0;
}

}  // namespace

std::string ascii_fold(std::string_view utf8) {
    std::string out;
    out.reserve(utf8.size());
    for (std::size_t i = 0; i < utf8.size();) {
        const auto c = static_cast<unsigned char>(utf8[i]);
        if (c < 0x80) {
            out.push_back(c >= 0x20 && c < 0x7F ? static_cast<char>(c) : ' ');
            ++i;
            continue;
        }
        std::size_t length = 0;
        unsigned int cp = 0;
        if ((c & 0xE0) == 0xC0) { length = 2; cp = c & 0x1Fu; }
        else if ((c & 0xF0) == 0xE0) { length = 3; cp = c & 0x0Fu; }
        else if ((c & 0xF8) == 0xF0) { length = 4; cp = c & 0x07u; }
        bool valid = length > 0 && i + length <= utf8.size();
        for (std::size_t k = 1; valid && k < length; ++k) {
            const auto next = static_cast<unsigned char>(utf8[i + k]);
            if ((next & 0xC0) != 0x80) valid = false;
            cp = (cp << 6) | (next & 0x3Fu);
        }
        if (!valid) {
            out.push_back('?');
            ++i;
            continue;
        }
        const char folded = fold_latin(cp);
        if (cp == 0x2019 || cp == 0x2018) out.push_back('\'');
        else if (cp == 0x2013 || cp == 0x2014) out.push_back('-');
        else if (cp == 0xA0) out.push_back(' ');
        else out.push_back(folded != 0 ? folded : '?');
        i += length;
    }
    return out;
}

std::string group_thousands(long long value) {
    std::string digits = std::to_string(std::llabs(value));
    std::string out;
    const std::size_t n = digits.size();
    for (std::size_t i = 0; i < n; ++i) {
        out.push_back(digits[i]);
        const std::size_t remaining = n - i - 1;
        if (remaining > 0 && remaining % 3 == 0) out.push_back('.');
    }
    return value < 0 ? "-" + out : out;
}

std::string format_lonlat(double lon, double lat) {
    char buffer[64];
    std::snprintf(buffer, sizeof buffer, "%.2f %c, %.2f %c", std::abs(lat), lat >= 0.0 ? 'N' : 'S', std::abs(lon),
                  lon >= 0.0 ? 'E' : 'W');
    return buffer;
}

}  // namespace aeternum::map
