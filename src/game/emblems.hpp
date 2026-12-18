#pragma once
// Heraldic symbols in the political interface (docs/heraldry.md): what the
// state card shows in its header and in "Simbolo", and when an emblem
// stands next to a state's name on the map. Pure logic: the app owns the
// textures and draws them.

#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "game/state_card.hpp"
#include "heraldry/composition.hpp"
#include "heraldry/heraldry.hpp"
#include "sim/simulation.hpp"
#include "sim/statehood.hpp"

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
    std::string tag;  // phase 2.12.1: the nation it stands for (set by the app), whose colour the provisional mark takes
    // Phase 2.12.2: drawn on a light parchment plate. Emblems and seals are mostly lines of one dark ink on a transparent
    // ground (a mon, a tamga, the impression of a seal): on the dark interface they would vanish.
    bool plate = false;
};
inline constexpr std::array<std::uint8_t, 3> kSymbolPlate{236, 226, 200};
// For lists of sides, journal lines and notifications (wars, battles, peace): the
// same choice as the card, by nation tag through Application::state_symbols_,
// which is filled with card_symbol(). Kept in one place so that every part of the
// interface shows the same symbol for the same state.
[[nodiscard]] CardSymbol card_symbol(const heraldry::Registry* registry, const std::string& entity);

// Phase 2.12.1: the provisional mark of a state with no documented symbol (or whose image cannot be loaded): its
// colour on the political map in a field framed by a dashed border of a light and a dark ink. No flag, arms or
// insignia of the registry looks like it, so it is never taken for a historical symbol; it is drawn by the code, never
// written to disk nor recorded in the registry. Every place of the interface that shows a state's symbol shows this
// mark when there is none, so that no place is an empty frame. RGBA, rows top to bottom; 3:2 like most flags.
struct ProvisionalMark {
    int width = 0, height = 0;
    std::vector<std::uint8_t> rgba;
};
inline constexpr int kProvisionalMarkWidth = 48, kProvisionalMarkHeight = 32;
inline constexpr std::array<std::uint8_t, 3> kProvisionalLight{236, 226, 200}, kProvisionalDark{38, 34, 28};
[[nodiscard]] ProvisionalMark provisional_mark(std::array<std::uint8_t, 3> colour, int width = kProvisionalMarkWidth, int height = kProvisionalMarkHeight);

// Appends the "Simbolo" tab (kind, period, verification, source, author,
// licence, other symbols); for an entity without symbol, says so. ED-3.4: with the campaign's heraldic record, the
// current version (an image of the registry, an original composition, a provisional mark), its identity, provenance,
// adoption, flag and colours, its variants, the chronology of versions and the houses with their arms.
void add_symbol_section(StateCard& card, const heraldry::Registry* registry, const sim::GameState* state = nullptr, const heraldry::Catalog* catalog = nullptr,
                        const sim::StatehoodRules* statehood = nullptr);  // statehood: the regimes' names

// --- ED-3.4: the symbol of the campaign --------------------------------------------------------------------------------
// What stands for the state now, by its heraldic record (sim/heraldry_evolution): the registry's symbol of the entity a
// version shows (the scenario's, a restored one), an original composition (its "file" is a heraldry: key), or the
// provisional mark (present = false). Without a record: card_symbol(registry, entity).
[[nodiscard]] CardSymbol state_symbol(const heraldry::Registry* registry, const sim::GameState* state, const std::string& tag, const std::string& entity);
// Keys of images the app renders instead of decoding a file: a composition in a variant (with the ornament of its
// regime), its flag, a variant of an image of the registry (monochrome, or under an ornament).
[[nodiscard]] std::string composition_key(const std::string& composition, heraldry::Variant variant, const std::string& ornament = "");
[[nodiscard]] std::string flag_key(const std::string& composition);
[[nodiscard]] std::string asset_variant_key(const std::string& file, heraldry::Variant variant, const std::string& ornament = "");
[[nodiscard]] bool is_heraldic_key(const std::string& key);
// The pixels of a heraldic key (an image of the registry is decoded from `root`); empty and `error` when the key is
// unreadable or its image is missing: the caller shows the provisional mark, never crashes.
[[nodiscard]] std::optional<heraldry::Raster> render_heraldic_key(const heraldry::Catalog& catalog, const std::filesystem::path& root, const std::string& key,
                                                                  std::string& error);
inline constexpr int kCompositionHeight = 128;

// Map emblems go with the state names and follow their size: none while the
// name is small (the map stays readable at low zoom), then growing with it up
// to a maximum. The selected state shows its emblem as soon as its name is
// readable. Sizes in logical pixels; 0 = no emblem.
inline constexpr float kEmblemMinLabel = 15.0f;  // name size from which emblems appear
inline constexpr float kEmblemMinHeight = 20.0f;
inline constexpr float kEmblemMaxHeight = 40.0f;
[[nodiscard]] float map_emblem_height(float label_size, bool selected);

}  // namespace aeternum::game
