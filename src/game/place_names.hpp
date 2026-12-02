#pragma once
// Phase 2.10: the names of the provinces in place of their ids, in what the player reads (toasts, the journal, the
// messages, the national panel). The log of the simulation and the inbox keep their text unchanged: this is applied
// only where the text is shown.
//
// An id is replaced only as a whole word: a run of [a-z0-9_] that nothing letter-like touches on either side (no
// other letter, digit, underscore, or byte of a UTF-8 letter), so "padova" in "padovano" or in "padova_est" is
// left alone. Only ids of the world map are replaced, by the name the map gives them; an unknown id stays as it is.

#include <cstddef>
#include <string>
#include <string_view>
#include <unordered_map>

#include "world/world_map.hpp"

namespace aeternum::game {

class PlaceNames {
public:
    PlaceNames() = default;
    explicit PlaceNames(const world::WorldMap& map);
    // The text with every known province id, as a whole word, replaced by the province's name.
    [[nodiscard]] std::string humanize(std::string_view text) const;
    [[nodiscard]] std::size_t size() const { return names_.size(); }
    // An id's name, or "" when the id is unknown.
    [[nodiscard]] const std::string& name_of(std::string_view id) const;

private:
    std::unordered_map<std::string, std::string> names_;
};

}  // namespace aeternum::game
