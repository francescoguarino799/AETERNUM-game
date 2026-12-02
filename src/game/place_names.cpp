#include "game/place_names.hpp"

namespace aeternum::game {

namespace {

bool id_char(unsigned char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_'; }
// What would make a run part of a longer word: any letter (also capital or accented: UTF-8 bytes from 0x80), digit or underscore.
bool word_char(unsigned char c) { return id_char(c) || (c >= 'A' && c <= 'Z') || c >= 0x80; }

}  // namespace

PlaceNames::PlaceNames(const world::WorldMap& map) {
    for (const world::ProvinceRecord& p : map.provinces)
        if (!p.id.empty() && !p.name.empty() && p.name != p.id) names_.emplace(p.id, p.name);
}

const std::string& PlaceNames::name_of(std::string_view id) const {
    static const std::string none;
    const auto it = names_.find(std::string(id));
    return it == names_.end() ? none : it->second;
}

std::string PlaceNames::humanize(std::string_view text) const {
    if (names_.empty()) return std::string(text);
    std::string out;
    out.reserve(text.size());
    std::size_t i = 0;
    while (i < text.size()) {
        const auto c = static_cast<unsigned char>(text[i]);
        if (!word_char(c)) {
            out += text[i++];
            continue;
        }
        // A whole word: the longest run of word characters.
        std::size_t j = i;
        bool plain = true;  // only [a-z0-9_]: it may be an id
        while (j < text.size() && word_char(static_cast<unsigned char>(text[j]))) {
            plain = plain && id_char(static_cast<unsigned char>(text[j]));
            ++j;
        }
        const std::string_view word = text.substr(i, j - i);
        const auto it = plain ? names_.find(std::string(word)) : names_.end();
        if (it != names_.end()) out += it->second;
        else out += word;
        i = j;
    }
    return out;
}

}  // namespace aeternum::game
