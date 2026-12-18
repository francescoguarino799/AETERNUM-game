#include "sim/text_fold.hpp"

namespace aeternum::sim {

std::string fold_text(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    for (std::size_t i = 0; i < s.size(); ++i) {
        const auto c = static_cast<unsigned char>(s[i]);
        if (c < 0x80) {
            out += static_cast<char>(c >= 'A' && c <= 'Z' ? c + 32 : c);
            continue;
        }
        // Two-byte Latin-1 supplement and Latin Extended-A letters: their base letter.
        if ((c == 0xC3 || c == 0xC4 || c == 0xC5) && i + 1 < s.size()) {
            const unsigned cp = ((c & 0x1Fu) << 6) | (static_cast<unsigned char>(s[i + 1]) & 0x3Fu);
            ++i;
            static constexpr std::string_view latin1 =  // U+00C0 .. U+00FF
                "aaaaaaaceeeeiiiidnooooo/ouuuuyts"
                "aaaaaaaceeeeiiiidnooooo/ouuuuyty";
            if (cp == 0xC6 || cp == 0xE6) {  // ligatures: both letters
                out += "ae";
                continue;
            }
            if (cp == 0x152 || cp == 0x153) {
                out += "oe";
                continue;
            }
            if (cp >= 0xC0 && cp <= 0xFF) {
                const char base = latin1[cp - 0xC0];
                if (base == 's' && cp == 0xDF) out += "ss";
                else if (base != '/') out += base;
                continue;
            }
            static constexpr std::string_view ext_a =  // U+0100 .. U+017F, two per letter (upper, lower)
                "aaaaaaccccccccddddeeeeeeeeeegggggggghhhhiiiiiiiiiijjjjkkklllllllllnnnnnnnnnoooooooorrrrrrssssssssttttttuuuuuuuuuuuuwwyyyzzzzzzs";
            if (cp >= 0x100 && cp - 0x100 < ext_a.size()) out += ext_a[cp - 0x100];
            continue;
        }
        out += static_cast<char>(c);  // other scripts: kept as they are
    }
    return out;
}

}  // namespace aeternum::sim
