#pragma once
// ED-3.4 (docs/reports/phase-ed-3.4/ED_3_4_REPORT.md): ORIGINAL heraldic compositions of AETERNUM, built from the
// controlled catalogue data/heraldry/catalog.json. A composition is a few named parts (form, partition, two field
// tinctures, an ordinary, a charge, an optional inescutcheon of a house): never pixels of others, never a historical
// symbol. The same composition always gives the same image (no randomness here; the choices are made by the caller
// from a hash). Pure: no GL, no files but the catalogue; the game turns the pixels into textures.
//
// Rules applied (documented in the report): the European rule of tincture (metal on colour, colour on metal) only for
// the 'shield' form; for every form a contrast check (WCAG luminance ratio) between a figure and its ground; at most
// `max_elements` of partition/ordinary/charge; elements incompatible with each other refused; elements the catalogue
// does not let the generator introduce (religious symbols, the crown) kept only when inherited.

#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "geo/issues.hpp"

namespace aeternum::heraldry {

struct Tincture {
    std::string id, name, kind;  // kind: metal | colour
    std::array<std::uint8_t, 3> rgb{0, 0, 0};
};
struct CatalogElement {
    std::string id, name, category;  // category: form | partition | ordinary | charge | ornament
    std::string shape;               // code | star | circle | ring | crescent | polygon | none
    int points = 0;                  // star
    float radius = 0.5f, inner = 0.0f;
    std::vector<std::array<float, 2>> polygon;  // unit box -0.5..0.5, y down
    std::vector<std::string> traditions;        // "*" = every tradition
    std::vector<std::string> incompatible;
    std::string restriction;                    // "" | religious | monarchy | republic | military | not_drawn
    std::string description;
    bool drawable = true, generator = true;
    int count_max = 3;
    [[nodiscard]] bool allows(std::string_view tradition) const;
};
struct CatalogRules {
    int max_elements = 3;
    double min_charge_contrast = 2.0, min_ordinary_contrast = 1.6, min_partition_contrast = 1.25;
    std::vector<std::string> rule_of_tincture_forms{"shield"};
    int small_height = 20;
    double min_small_legibility = 0.05;  // calibrated (ED-3.4 report): ~17 contrasting px of figure at 20 px
};
struct Catalog {
    std::vector<Tincture> tinctures;
    std::vector<CatalogElement> elements;
    std::vector<std::pair<std::string, std::string>> traditions;  // tradition -> form
    CatalogRules rules;
    std::string license;
    [[nodiscard]] const Tincture* tincture(std::string_view id) const;
    [[nodiscard]] const CatalogElement* element(std::string_view id) const;
    [[nodiscard]] std::string form_of(std::string_view tradition) const;  // "roundel" when unknown
};
[[nodiscard]] std::optional<Catalog> parse_catalog(std::string_view text, geo::IssueLog& log);
[[nodiscard]] std::optional<Catalog> load_catalog(const std::filesystem::path& file, geo::IssueLog& log);

// One original identity. Field tinctures: field[1] used only by a partition. "none"/"nothing" = absent.
struct Composition {
    std::string tradition = "shield";  // the symbolic tradition it follows (catalog "traditions")
    std::string partition = "plain";
    std::array<std::string, 2> field{"azure", "argent"};
    std::string ordinary = "none", ordinary_tincture;
    std::string charge = "nothing", charge_tincture;
    int charges = 1;                   // 1 or 3
    // The arms of a house, as a small shield in the centre (monarchies with a dynastic element): the key of another
    // composition, without its own inescutcheon. "" = none.
    std::string inescutcheon;
    [[nodiscard]] std::string key() const;  // stable text form, saved as is
    [[nodiscard]] static std::optional<Composition> from_key(std::string_view key);
    [[nodiscard]] int element_count() const;
    friend bool operator==(const Composition&, const Composition&) = default;
};

struct Validation {
    bool ok = true;
    std::vector<std::string> problems;  // in Italian
};
// The rules of the catalogue: known parts, allowed for the tradition, drawable, compatible, tinctures and contrast,
// rule of tincture where it applies, number of elements. `inherited` lists elements kept from a predecessor (allowed
// even when the generator may not introduce them).
[[nodiscard]] Validation validate(const Catalog& catalog, const Composition& c, const std::vector<std::string>& inherited = {});

// 0 (nothing in common) .. 1 (the same identity): parts compared with weights (partition and tinctures, ordinary,
// charge, inescutcheon). Deterministic.
[[nodiscard]] double similarity(const Composition& a, const Composition& b);
// WCAG relative luminance contrast ratio of two colours (1..21).
[[nodiscard]] double contrast_ratio(std::array<std::uint8_t, 3> a, std::array<std::uint8_t, 3> b);
// The tincture nearest a colour among those of `kind` ("colour" or "metal"; "" = any).
[[nodiscard]] std::string nearest_tincture(const Catalog& catalog, std::array<std::uint8_t, 3> rgb, std::string_view kind);

// --- deterministic generation --------------------------------------------------------------------------------------
// Modes: original (from the state's own colours), derived (the predecessor's tinctures, a different structure or
// figure: recognisable but distinct), claimed (the predecessor's figure and tinctures kept, the structure changed: a
// claim of heraldic continuity), movement (the movement's own symbol made national), union (the two predecessors'
// first tinctures parted, the senior's figure; never every element of both), dynastic (arms of a house: a field and a
// figure, no ordinary). The same input always gives the same composition; `seed` is the caller's hash (state, campaign
// seed, purpose, attempt).
struct GenerateInput {
    std::string tradition = "shield";
    std::string mode = "original";
    std::array<std::uint8_t, 3> colour{128, 128, 128}, second{0, 0, 0};  // the state's colours (second 0,0,0 = none)
    std::uint64_t seed = 0;
    std::optional<Composition> base, other;  // predecessor (or movement) and, for a union, the second predecessor
    std::string inescutcheon;                // key of the house's arms to set on the whole ("" = none)
};
struct Generated {
    Composition composition;
    std::vector<std::string> inherited;  // restricted elements kept from the base
    int tries = 0;                       // candidates refused before this one
    bool fallback = false;               // no candidate passed: the simplest valid form was used
};
[[nodiscard]] Generated generate(const Catalog& catalog, const GenerateInput& input);
// A 64-bit hash of text (FNV-1a), for the callers' seeds.
[[nodiscard]] std::uint64_t hash_text(std::string_view text, std::uint64_t seed = 1469598103934665603ULL);

// --- drawing -------------------------------------------------------------------------------------------------------
struct Raster {
    int width = 0, height = 0;
    std::vector<std::uint8_t> rgba;  // rows top to bottom
};
// Principal: the composition; Reduced: the simplest legible form (no inescutcheon, one charge, no thin bordure);
// Monochrome: dark ink on light by luminance; Ceremonial: with the external ornament of the regime; Military: as a
// square battle banner; Diplomatic: as a round seal impression (one ink).
enum class Variant { Principal, Reduced, Monochrome, Ceremonial, Military, Diplomatic };
[[nodiscard]] std::string_view to_string(Variant v);
[[nodiscard]] std::string_view label_it(Variant v);
[[nodiscard]] std::optional<Variant> variant_from(std::string_view name);
// External ornaments: "crown" | "wreath" | "swords" | "" (none); only the Ceremonial and Military variants show them.
// The width follows the form's proportions (shield 5:6, banner 2:3, seal and roundel 1:1, ceremonial taller).
[[nodiscard]] Raster render(const Catalog& catalog, const Composition& c, Variant variant, int height, std::string_view ornament = "");
// The flag derived from the composition: not the arms on a cloth, but its tinctures as bands by the partition or the
// ordinary, the charge simplified in the canton or the centre; 3:2.
[[nodiscard]] Raster render_flag(const Catalog& catalog, const Composition& c, int height);
// What the flag is made of, in Italian ("bande verticali azzurro e argento, stella d'oro al centro").
[[nodiscard]] std::string describe_flag(const Catalog& catalog, const Composition& c);
// Blazon-like description of the arms, in Italian.
[[nodiscard]] std::string describe(const Catalog& catalog, const Composition& c);
// Any image (an asset of the registry) with an external ornament above it, scaled to fit: the image itself is not
// changed, only placed under the ornament (the ceremonial variant of a historical symbol).
[[nodiscard]] Raster with_ornament(const Raster& image, std::string_view ornament);
// Monochrome copy of any image (an asset of the registry): dark ink where it is dark, light elsewhere; alpha kept.
[[nodiscard]] Raster monochrome(const Raster& image);
// How legible a raster stays when small: the share of pixels of the figure that differ clearly (luminance) from the
// dominant colour of the field, 0..1. Used by the tests and the check of new compositions.
[[nodiscard]] double small_legibility(const Raster& image);
// The proportions of the form: width / height of the principal variant.
[[nodiscard]] float aspect_of(const Catalog& catalog, const Composition& c);

}  // namespace aeternum::heraldry
