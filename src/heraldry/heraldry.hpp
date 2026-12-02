#pragma once
// Heraldic and political symbols of the entities of a campaign
// (data/heraldry/heraldry.json, docs/heraldry.md). One record per entity, keyed
// by the stable entity id of data/history, never by display names. A record
// separates the symbol of the state from those of the ruling house and of the
// ruler, and tells a documented candidate from a missing symbol. Nothing here
// is "verified": only a person can verify (the same rule as the sources).
// No graphics: the game turns decoded pixels into textures.

#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "geo/issues.hpp"

namespace aeternum::heraldry {

// What the image is. Not every culture uses European heraldry: a flag, a seal,
// a tamga, a mon or a glyph is recorded as what it is, never turned into a shield.
enum class Kind { CoatOfArms, Flag, Seal, Emblem };
// Whose symbol it is: the state, the ruling house, the person of the ruler,
// the army, or a city. Only `State` stands for the state by itself.
enum class Role { State, Dynastic, Ruler, Military, City };
// Phase 2.12.1: what kind of insignia the image is, in the terms of the time (data/heraldry/insignia.json). A flag says
// which: in 1444 few states had a flag in the modern sense, and a king's banner of arms, a battle standard or a flag a
// cartographer drew for a far country is not the national flag. Arms, seals and emblems are named by their kind.
// None: not stated (registries before phase 2.12.1).
enum class Insignia {
    None, Arms, Seal, Emblem,
    StateFlag, CommunalFlag, RoyalBanner, DynasticBanner, BattleBanner, WarFlag, ChartFlag, EcclesiasticalBanner, Pennant, TradeFlag, ReconstructedFlag,
    OriginalBanner  // Priority 2: the banner of an original emblem of the project (scripts/heraldry/originals.js), never a historical insignia
};
// Phase 2.12.2: where the image comes from, as a design. Historical: a reproduction of a document of the time (an
// armorial, a seal, an object); HistoricalReconstruction: a modern drawing of a symbol sources describe (most Commons
// files, and the project's own drawings from a blazon); AiOriginal: an original design with no attestation (never a
// historical symbol, whatever it looks like); Provisional: an asset still to be judged. Unstated: registries before.
enum class DesignType { Unstated, Historical, HistoricalReconstruction, AiOriginal, Provisional };
// Is the insignia one of the kinds of flag (a cloth), and does it fit the symbol's kind?
[[nodiscard]] bool is_flag_insignia(Insignia v);
[[nodiscard]] bool insignia_fits(Kind kind, Insignia v);
// candidate: an image with a documented source and a period compatible with the
// start date, reviewed by an assistant; verified: approved by a person (none yet).
enum class Status { Candidate, Verified, Rejected };
enum class Certainty { High, Medium, Low };
// Is the image right for the start date (1444)? Kept apart from the review status:
// a person's approval of the file is not by itself a historical verification.
//   VerifiedHistorically       a person verified the attribution for the start date
//   DocumentedReconstruction   modern drawing of a symbol a period source documents
//   UncertainPeriod            generic depiction, undated, or a period only near the start
//   Unverified                 not reviewed for the period
//   Missing                    no symbol (records only): the placeholder is shown
enum class HistoricalStatus { VerifiedHistorically, DocumentedReconstruction, UncertainPeriod, Unverified, Missing };

// A source of what the symbol was: an armorial, a seal, coins (primary), a study
// or the description of the drawing (secondary).
struct HistoricalSource {
    std::string type;  // primary | secondary
    std::string citation;
    std::string url;
};

struct Provenance {
    std::string repository;           // where the image comes from ("Wikimedia Commons")
    std::string found_via;            // infobox | search | flags_repository
    std::string flags_repository_id;  // the Flags Repository entry that pointed to the file
    std::string asset_url;            // exact URL the shipped image was downloaded from
    std::string article;          // Wikipedia article whose infobox names the file ("" when found by search)
    std::string article_revid;
    std::string infobox_field;    // e.g. image_coat
    std::string caption;          // infobox caption, as written
    std::string search_query;     // Commons search that found it, for files not in an infobox
    std::string commons_title;    // File:...
    std::string description_url;  // Commons description page (author, source, licence)
    std::string author;           // as given by Commons ("Artist")
    std::string credit;           // source of the drawing, as given by Commons
    std::string license;          // short name, e.g. "CC BY-SA 4.0", "Public domain"
    std::string license_url;
    bool attribution_required = false;
    bool share_alike = false;         // the licence asks derived works to keep it (CC BY-SA)
    std::string restrictions;         // as given by Commons (trademark, insignia, ...)
    std::string attribution;          // the credit line to show with the image
    std::string original_sha1;    // of the file on Commons
    // Phase 2.12: an image from an archive's own digitisation (found_via "archive"), not from Commons: who keeps the
    // document, its shelfmark, where in it, the IIIF manifest, the rights checked for the reproduction, and what the
    // project did to the image (the cutout).
    std::string institution, shelfmark, locator, iiif_manifest, rights_note, conversion;
    [[nodiscard]] bool from_archive() const { return found_via == "archive"; }
    // Phase 2.12.2: a drawing of the project (found_via "project_design", scripts/heraldry/design.js): its SVG source,
    // the choices the source leaves open, the tool (and the image model, none for a drawing written as geometry), the
    // specification or prompt, the date, and what can be said of its rights.
    std::string design_file, design_rationale, generation_tool, generation_model, generation_prompt, generation_date, license_status;
    // Phase 2.12.2, Figma studio: a design generated with Figma AI in the file «AETERNUM — HERALDRY STUDIO»
    // (found_via "figma_ai"): the file, page, frame and node it can be traced back to, and the alternatives set aside.
    std::string figma_file_url, figma_page, figma_frame, figma_node, figma_alternatives;
    // A drawing made for the project (by its own code or with Figma AI), not taken from Commons or an archive.
    [[nodiscard]] bool from_project() const { return found_via == "project_design" || found_via == "figma_ai" || found_via == "aeternum_original"; }
    [[nodiscard]] bool from_figma() const { return found_via == "figma_ai"; }
    // Priority 2: an original emblem of the project (scripts/heraldry/originals.js) for a nation with no historical symbol.
    [[nodiscard]] bool from_original() const { return found_via == "aeternum_original"; }
};

struct Symbol {
    Kind kind = Kind::Emblem;
    Role role = Role::State;
    Status status = Status::Candidate;
    Certainty certainty = Certainty::Low;
    HistoricalStatus historical = HistoricalStatus::Unverified;
    Insignia insignia = Insignia::None;  // phase 2.12.1
    DesignType design = DesignType::Unstated;  // phase 2.12.2
    std::string insignia_note;           // why it is that kind of insignia
    std::string file;   // repository path of the image (PNG or JPEG)
    int width = 0, height = 0;
    std::string sha256;
    std::string period;  // what period the image documents, in words
    std::string used_from, used_to;  // EDTF years of use when the period states them ("1385", "14XX"); "" = not stated
    std::string attested_from, attested_to;  // EDTF date of the source that shows the symbol (an armorial, a chart, coins)
    std::vector<HistoricalSource> historical_sources;
    std::string reviewed_by;
    std::string reviewed_on;  // ISO date of the review
    Provenance source;
};

struct Rejection {
    std::string file;
    std::string reason;
};

// Identifiers of the entity outside the dataset: used to match external symbol
// databases by identifier, never by name (scripts/heraldry/external_ids.js).
struct ExternalIds {
    std::string wikidata;      // Q-item of the article the entity cites
    std::string wikipedia_en;  // that article
    struct FlagsEntry {
        std::string id;            // Flags Repository entry with the same Wikidata item
        std::string covers_start;  // yes | possible | no | unknown: does its period include the start date?
        std::string status;        // de-jure | reconstructed | ...
    };
    std::vector<FlagsEntry> flags_repository;
};

struct Record {
    std::string entity;  // stable id (data/history/1444/entities.json)
    std::string name;    // for reports only
    std::vector<Symbol> symbols;
    std::vector<Rejection> rejected;  // images looked at and refused, with the reason
    std::string notes;
    std::string missing_reason;  // why there is no symbol (required when there is none)
    ExternalIds external;
    [[nodiscard]] bool missing() const { return symbols.empty(); }
};

struct Registry {
    int format = 1;  // 1: Phase 2.8; 2: historical status, years of use, external ids, licence terms
    std::string start_date;
    std::map<std::string, Record> records;  // by entity id
    [[nodiscard]] const Record* find(std::string_view entity) const;
};

[[nodiscard]] std::string_view to_string(Kind v);
[[nodiscard]] std::string_view to_string(Role v);
[[nodiscard]] std::string_view to_string(Insignia v);
[[nodiscard]] std::string_view to_string(DesignType v);
[[nodiscard]] std::string_view to_string(Status v);
[[nodiscard]] std::string_view to_string(Certainty v);
[[nodiscard]] std::string_view to_string(HistoricalStatus v);  // VERIFICATO_STORICAMENTE, ...
[[nodiscard]] std::string_view label_it(Kind v);  // "stemma", "bandiera", "sigillo", "insegna"
[[nodiscard]] std::string_view label_it(Role v);
[[nodiscard]] std::string_view label_it(Insignia v);
[[nodiscard]] std::string_view label_it(DesignType v);  // "documento d'epoca", "ricostruzione moderna da fonti"...  // "stendardo del sovrano", "bandiera attribuita dalle carte nautiche"
[[nodiscard]] std::string_view label_it(HistoricalStatus v);  // "ricostruzione documentata", ...

[[nodiscard]] std::optional<Registry> parse_registry(std::string_view text, std::string_view context, geo::IssueLog& log);
[[nodiscard]] std::optional<Registry> load_registry(const std::filesystem::path& path, geo::IssueLog& log);

// The symbol that represents the state on the card and on the map: a symbol of
// the state, the most certain first (arms before banners at equal certainty);
// failing that, the arms of the ruling house, shown as such. A ruler's personal
// arms never stand for the state. Null: show the provisional placeholder.
[[nodiscard]] const Symbol* primary_symbol(const Record& record);
// The same choice among the symbols whose stated years of use include `year`
// (a symbol with no stated years always qualifies). For later dates of the
// campaign: a new ruler does not change the state's symbol; a symbol whose use
// ended does. Changes of dynasty or of identity will need their own rules.
[[nodiscard]] const Symbol* primary_symbol_at(const Record& record, int year);
// The symbol for a part of the interface: Kind::Flag for banners and lists of
// sides (a flag when the state has one, else the primary), CoatOfArms for the
// card and the map (the primary).
[[nodiscard]] const Symbol* symbol_for(const Record& record, Kind preferred);
// The historical status of the record: that of its primary symbol, Missing without one.
[[nodiscard]] HistoricalStatus historical_status(const Record& record);
// Earliest and latest year an EDTF bound can mean ("14XX" -> 1400..1499); false when empty or unreadable.
bool edtf_years(std::string_view edtf, int& earliest, int& latest);

// Decoded image (RGBA, 8 bits per channel, rows top to bottom).
struct Image {
    int width = 0, height = 0;
    std::vector<std::uint8_t> rgba;
};
// Empty optional (and `error`) when the file is missing or cannot be decoded.
[[nodiscard]] std::optional<Image> decode_image(const std::filesystem::path& path, std::string& error);
// Width and height without decoding the pixels.
[[nodiscard]] bool image_size(const std::filesystem::path& path, int& width, int& height);

// Largest size with the image's proportions that fits a box.
struct Fit {
    float width = 0, height = 0;
};
[[nodiscard]] Fit fit_image(int image_width, int image_height, float box_width, float box_height);

// Licences accepted for files shipped with the game (free content).
[[nodiscard]] bool licence_ok(std::string_view short_name);

// --- quality check ----------------------------------------------------------------
struct CheckOptions {
    std::filesystem::path root;             // repository root, files are relative to it
    std::vector<std::string> entities;      // every nation of the scenario (inventory): each needs a record
    std::vector<std::string> known;         // every entity of the dataset; a record for anything else is an error
    bool decode = true;                     // decode every image (slower, finds unreadable files)
};
struct Coverage {
    std::size_t entities = 0, with_symbol = 0, state_symbol = 0, house_only = 0, missing = 0;
    std::size_t original = 0;  // Priority 2: nations shown by an original emblem of the project (counted in with_symbol and state_symbol)
    std::size_t verified = 0, candidates = 0;
    std::size_t certainty_high = 0, certainty_medium = 0, certainty_low = 0;
    std::size_t images = 0, rejected = 0;
    std::map<std::string, std::size_t> by_kind, by_license;
    std::map<std::string, std::size_t> by_historical;  // historical status of each nation (primary symbol, or MANCANTE)
    std::size_t with_wikidata = 0, flags_repository_matches = 0, suspicious = 0;
};
// Errors: an entity without record, a record for an unknown entity, missing or
// unreadable files, sizes or hashes that differ from the registry, missing
// provenance, licences outside the free list, "verified" without a person.
// Warnings: the same image for different entities.
Coverage check_registry(const Registry& registry, const CheckOptions& options, geo::IssueLog& log);

// Markdown report of the coverage (data/heraldry/report.md).
[[nodiscard]] std::string coverage_report(const Registry& registry, const Coverage& coverage, const std::vector<std::string>& entities);

// Inventory of every nation of the scenario (data/heraldry/inventory.{md,csv}):
// stable id, tag, official and displayed names, external ids, the symbol, its
// kind, period, source, licence, certainty and status.
struct NationInfo {
    std::string entity, tag, display_name;
};
[[nodiscard]] std::string inventory_markdown(const Registry& registry, const std::vector<NationInfo>& nations);
[[nodiscard]] std::string inventory_csv(const Registry& registry, const std::vector<NationInfo>& nations);

}  // namespace aeternum::heraldry
