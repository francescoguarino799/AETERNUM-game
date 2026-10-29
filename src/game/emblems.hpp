#pragma once
// Heraldic symbols in the political interface (docs/heraldry.md): what the
// state card shows in its header and in "Simbolo", and when an emblem
// stands next to a state's name on the map. Pure logic: the app owns the
// textures and draws them.

#include <string>

#include "game/state_card.hpp"
#include "heraldry/heraldry.hpp"

namespace aeternum::game {

// Header of the card: the state's symbol with what it is, or the provisional
// placeholder. A placeholder never looks like arms: it is a neutral frame.
struct CardSymbol {
    bool present = false;       // false: draw the placeholder
    std::string file;           // repository path
    int width = 0, height = 0;  // of the image, for the proportions
    bool framed = false;        // a flag: a thin edge keeps light cloth apart from the background (arms have their own outline)
    std::string caption;        // "Stemma dello Stato", "Arme della casa regnante", "Insegna della casa regnante", "Simbolo non documentato"
    std::string status;         // "ricostruzione documentata, certezza media — da verificare" / "segnaposto provvisorio"
    heraldry::HistoricalStatus historical = heraldry::HistoricalStatus::Missing;
};
// For lists of sides, journal lines and notifications (wars, battles, peace): the
// same choice as the card, by nation tag through Application::state_symbols_,
// which is filled with card_symbol(). Kept in one place so that every part of the
// interface shows the same symbol for the same state.
[[nodiscard]] CardSymbol card_symbol(const heraldry::Registry* registry, const std::string& entity);

// Appends the "Simbolo" tab (kind, period, verification, source, author,
// licence, other symbols); for an entity without symbol, says so.
void add_symbol_section(StateCard& card, const heraldry::Registry* registry);

// Map emblems go with the state names and follow their size: none while the
// name is small (the map stays readable at low zoom), then growing with it up
// to a maximum. The selected state shows its emblem as soon as its name is
// readable. Sizes in logical pixels; 0 = no emblem.
inline constexpr float kEmblemMinLabel = 15.0f;  // name size from which emblems appear
inline constexpr float kEmblemMinHeight = 20.0f;
inline constexpr float kEmblemMaxHeight = 40.0f;
[[nodiscard]] float map_emblem_height(float label_size, bool selected);

}  // namespace aeternum::game
