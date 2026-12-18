#pragma once
// Historical dataset for a start date (data/history/<year>/*.json): political
// entities, rulers, relations, peoples, cultures, religions, languages, the
// census regions, research gaps and the territorial rules that attribute every
// province. The dataset is the authoring layer; `build_world_campaign` turns
// it into a campaign (data/campaigns/<id>/campaign.json) plus its provenance.
// See docs/history.md.

#include <array>
#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "geo/issues.hpp"
#include "sources/model.hpp"
#include "world/campaign.hpp"

namespace aeternum::history {

// Verification state of every historical record. Only a person can move a
// record to `verified` (see sources::is_human_reviewer); the generator never does.
enum class Status { Draft, InReview, Verified, NeedsRevision, Disputed, Unknown };

// How a province is attributed on the start date.
enum class OwnerStatus {
    Attributed,          // a documented entity holds most of the province
    Uncertain,           // the hold is doubtful (owner may be empty when nothing is known)
    NoPolityIdentified,  // inhabited, but no polity documentable at this granularity
    TributaryPeoples,    // peoples paying tribute to outside powers, no direct rule
    ContestedFrontier,   // frontier without stable control (steppe, march)
    Fragmented,          // many small polities, none dominant
    Uninhabited,
    Unresolved,          // no rule matched (a validation error in a complete dataset)
};

enum class RelationType {
    PersonalUnion, Dynastic, War, CivilWar, Alliance, Tributary, Vassal, Appanage, NominalSuzerainty,
    ConfederationMember, ImperialEstate, Rivalry, RitualWar, Dominance,
};

using sources::Citation;
using sources::Confidence;

struct Capital {
    std::string province_id;
    std::string name;
    std::string note;
};

struct Entity {
    std::string id;   // stable key ([a-z0-9_]+)
    std::string tag;  // stable three-letter tag used by the campaign
    std::string name;
    std::vector<std::string> name_variants;
    std::string start_date;  // YYYY[-MM[-DD]]; empty = unknown
    std::string end_date;    // empty = still existing / unknown
    std::string entity_type;
    std::string government_form;
    std::string macroregion, subregion;
    std::optional<Capital> capital;
    std::string ruler_id;
    std::vector<std::string> culture_ids, religion_ids, language_ids;
    std::string overlord_id;
    Status status = Status::Draft;
    Confidence confidence = Confidence::Low;
    std::vector<Citation> sources;
    std::string notes;
    std::string existence_note;
    // Without a ruler: what governs (docs/rulers.md). kind: collective | vacant |
    // disputed | unidentified; empty when the entity has a ruler.
    std::string governance_kind, governance_office, governance_note;
};

// Designated or recognised heir of a ruler on the start date (only when documented).
struct Heir {
    std::string name, title, relation;
    std::vector<Citation> sources;
};

struct Ruler {
    std::string id, name, entity_id, title;
    std::string reign_start, reign_end;
    std::optional<Heir> heir;
    Status status = Status::Draft;
    Confidence confidence = Confidence::Low;
    std::vector<Citation> sources;
    std::string notes;
    // Identity of the person (docs/rulers.md): from the Wikidata snapshot, merged
    // by scripts/history/run.js. Empty = unknown, never estimated.
    std::string wikidata;            // Q-id
    long long wikidata_rev = 0;      // revision of the item in the snapshot
    std::string short_name, full_name;
    char sex = 'm';
    std::string birth, birth_calendar, death, death_calendar;  // partial ISO dates; "julian" | "gregorian"
    std::string religion, religion_source, culture, culture_source;
    bool de_facto = false;
    std::string association, association_detail;  // with the entity, per Wikidata
    std::vector<std::string> checks;              // disagreements found by the import
};

struct Relation {
    std::string id;
    RelationType type = RelationType::Alliance;
    std::string a, b;  // for vassal/tributary/...: a is the subject, b the overlord
    std::string since, until;
    Status status = Status::Draft;
    Confidence confidence = Confidence::Low;
    std::vector<Citation> sources;
    std::string notes;
};

// A territorial rule: a modern region code or a list of provinces, and what
// holds them. Province lists override region rules; among rules of the same
// kind, the later one wins (documented, deterministic).
struct TerritoryRule {
    std::string id;
    std::string region;                  // match by modern region code, or
    std::vector<std::string> provinces;  // by province id
    std::string owner;                   // entity id; empty when owner_status says why
    OwnerStatus owner_status = OwnerStatus::Unresolved;
    std::string controller, local_authority;
    std::vector<std::string> claims, peoples;
    std::string gap;
    Confidence confidence = Confidence::Low;
    Status status = Status::Draft;
    std::string basis;
    std::vector<Citation> sources;
    std::string notes;
};

struct People {
    std::string id, name, macroregion, subregion;
    Status status = Status::Draft;
    Confidence confidence = Confidence::Low;
    std::vector<Citation> sources;
    std::string notes;
};

struct CatalogEntry {  // culture, religion or language
    std::string id, name;
    std::vector<Citation> sources;
    std::string notes;
};

struct SubRegion {
    std::string id, name;
    std::vector<std::string> countries, provinces, province_sets;
    std::string inventory;  // "examined" | "partial"
    std::string notes;
    std::vector<std::string> review_sources;
};

struct MacroRegion {
    std::string id, name;
    std::vector<SubRegion> subregions;
};

struct Gap {
    std::string id, macroregion, subregion, description, status;
    std::vector<std::string> review_sources;
};

// A manual correction to one province, applied after all rules and never
// overwritten by the generator (data/history/<year>/overrides.json).
struct ProvinceOverride {
    std::string province_id;
    std::optional<std::string> owner, controller, local_authority;
    std::optional<OwnerStatus> owner_status;
    std::optional<std::vector<std::string>> claims;
    std::optional<Confidence> confidence;
    std::string by, at, reason;
    std::vector<Citation> sources;
};

struct EntityOverride {
    std::string entity_id;
    std::optional<std::string> color;  // #rrggbb
    std::string by, at, reason;
};

// One article checked against the Wikipedia API (citations.json).
struct CheckedArticle {
    std::string title, resolved_title, url;
    long long pageid = 0, lastrevid = 0;
};

struct Dataset {
    std::string start_date;
    // Phase 4.6: "regional" (regions.json "coverage") = the dataset describes only the provinces of its census
    // subregions; the others are outside the scenario, not errors. "" = the whole world, every province resolved.
    std::string coverage;
    std::vector<Entity> entities;
    std::vector<Ruler> rulers;
    std::vector<Relation> relations;
    std::vector<TerritoryRule> rules;
    std::vector<People> peoples;
    std::vector<CatalogEntry> cultures, religions, languages;
    std::vector<MacroRegion> regions;
    std::vector<Gap> gaps;
    std::vector<ProvinceOverride> province_overrides;
    std::vector<EntityOverride> entity_overrides;
    std::map<std::string, CheckedArticle> checked;  // by requested title
    std::string checked_at;

    [[nodiscard]] const Entity* entity(std::string_view id) const;
    [[nodiscard]] const Ruler* ruler(std::string_view id) const;
    [[nodiscard]] const People* people(std::string_view id) const;
};

// The provinces a dataset is applied to.
struct ProvinceInfo {
    std::string id, name, region, set;
};

// --- names of enumerated values ---------------------------------------------
[[nodiscard]] std::string_view to_string(Status v);
[[nodiscard]] std::string_view to_string(OwnerStatus v);
[[nodiscard]] std::string_view to_string(RelationType v);
[[nodiscard]] std::optional<Status> parse_status(std::string_view s);
[[nodiscard]] std::optional<OwnerStatus> parse_owner_status(std::string_view s);
[[nodiscard]] std::optional<RelationType> parse_relation_type(std::string_view s);
[[nodiscard]] std::string_view label_it(OwnerStatus v);  // short Italian label for the UI

// --- dates --------------------------------------------------------------------
// Partial dates "YYYY", "YYYY-MM", "YYYY-MM-DD" compared at the precision of
// the shorter one: "1444" contains "1444-03-02". Empty = unknown (no bound).
struct PartialDate {
    int year = 0, month = 0, day = 0;  // 0 = not given
};
[[nodiscard]] std::optional<PartialDate> parse_partial_date(std::string_view s);
// Does an entity (or reign) with these bounds exist on `day` (YYYY-MM-DD)?
// A start in the same year but later in the year means "not yet".
[[nodiscard]] bool active_on(std::string_view start, std::string_view end, std::string_view day);

// --- loading ------------------------------------------------------------------
[[nodiscard]] std::optional<Dataset> load_dataset(const std::filesystem::path& dir, geo::IssueLog& log);
// Parse one file's text (tests); `kind` is entities|rulers|relations|territory|peoples|cultures|religions|languages|regions|gaps|overrides|citations.
void parse_into(Dataset& dataset, std::string_view kind, std::string_view text, std::string_view context, geo::IssueLog& log);
// Land provinces of the world: every set under data/world/provinces whose
// provinces have kind "land" (geometries are skipped while parsing).
[[nodiscard]] std::vector<ProvinceInfo> load_world_provinces(const std::filesystem::path& root, geo::IssueLog& log);

// --- validation ---------------------------------------------------------------
struct ValidationOptions {
    const sources::Registry* registry = nullptr;  // checks source ids when present
    bool require_checked_citations = true;        // every wikipedia_en title must be in citations.json
};
void validate_dataset(const Dataset& dataset, const std::vector<ProvinceInfo>& provinces, const ValidationOptions& options,
                      geo::IssueLog& log);

// --- resolution ---------------------------------------------------------------
struct Attribution {
    std::string province_id;
    std::string owner, controller, local_authority;  // entity ids
    OwnerStatus owner_status = OwnerStatus::Unresolved;
    std::vector<std::string> claims, peoples;
    std::string gap;
    Confidence confidence = Confidence::Low;
    std::string rule_id;        // winning rule ("" when none)
    bool overridden = false;    // a manual correction applies
    std::vector<Citation> sources;
    std::string basis, notes;
};
// One attribution per province, in the order of `provinces`.
[[nodiscard]] std::vector<Attribution> resolve(const Dataset& dataset, const std::vector<ProvinceInfo>& provinces);

// Census subregion of a province ("macro/sub"; "" if none). An explicit
// province entry wins over a province set, which wins over a region code.
[[nodiscard]] std::string census_of(const Dataset& dataset, const ProvinceInfo& province);
// The provinces the dataset is about: all of them for a world dataset; for a regional one (phase 4.6) only those
// in its census subregions, so the others stay outside the scenario instead of being "without a holder".
[[nodiscard]] std::vector<ProvinceInfo> dataset_provinces(const Dataset& dataset, std::vector<ProvinceInfo> provinces);

// --- campaign -----------------------------------------------------------------
struct BuildResult {
    world::Campaign campaign;
    std::string campaign_json;    // data/campaigns/<id>/campaign.json
    std::string provenance_json;  // data/provenance/campaigns/<id>.json
    std::string coverage_json;    // data/history/<year>/reports/coverage.json
    std::string coverage_md;      // data/history/<year>/reports/coverage.md
    std::vector<std::pair<std::string, std::string>> macro_reports;  // (macroregion id, markdown)
};
struct BuildOptions {
    std::string campaign_id = "world_1444";
    std::string campaign_name = "Mondo, 1º gennaio 1444";
    std::string history_dir = "data/history/1444";
    const sources::Registry* registry = nullptr;  // licence status of cited sources in the reports
};
[[nodiscard]] BuildResult build_world_campaign(const Dataset& dataset, const std::vector<ProvinceInfo>& provinces,
                                               const BuildOptions& options);

// What changed between two builds of a campaign (data/history/<year>/reports/changes.md):
// provinces whose holder, control or attribution changed, nations added or removed.
[[nodiscard]] std::string campaign_changes(const world::Campaign& before, const world::Campaign& after);

// Deterministic, restrained colour for an entity tag (overridable per entity).
[[nodiscard]] std::array<std::uint8_t, 3> entity_color(std::string_view tag);

}  // namespace aeternum::history
