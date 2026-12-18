#pragma once
// Phase 5.1: the research layer of historical information.
//
//   source (data/sources/registry.json)
//     -> historical claim   (data/history/research/*.json, schema aeternum-research/1)
//       -> historical entity (same files)
//         -> value used by the game (data/provenance/**, Claim::research)
//
// A claim records one statement about the past, independently of how the game
// will represent it: its nature (EpistemicCategory), how reliable it is
// (Confidence, per aspect), when it is valid, where, which sources support it
// and exactly where in them, competing interpretations, and its own revision
// history. The rules are in docs/history/HISTORICAL_PROVENANCE_SCHEMA.md.
//
// Automatic checks prove that a record is complete and consistent. They never
// prove that it is true: that judgement is a person's (ResearchStatus).

#include <filesystem>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "geo/issues.hpp"
#include "sources/model.hpp"
#include "sources/validator.hpp"

namespace aeternum::sources {

inline constexpr std::string_view kResearchSchema = "aeternum-research/1";

// The nature of a statement (methodology §2.1). Distinct from its confidence.
enum class EpistemicCategory {
    Documented,            // stated directly by a source
    Reconstruction,        // reconstruction by historians
    TerritorialInference,  // territorial reconstruction from indirect evidence
    Estimate,              // quantitative estimate
    Hypothesis,            // discussed, not demonstrated
    Approximation,         // technical approximation needed to represent it in the game
    Original,              // original AETERNUM content
    Unknown,               // not known
};

// Research and review workflow of a claim (methodology §13).
enum class ResearchStatus {
    Draft,
    Researching,
    Documented,
    ReconstructionVerified,
    Disputed,
    NeedsRevision,
    ApprovedForIntegration,
    Rejected,
    Superseded,
};

// Kinds of relation between an authority (or a community) and a territory (§2.5, §8).
enum class TerritorialRelation {
    Sovereignty,     // territory attributed to an authority
    Control,         // effectively controlled
    Influence,
    Dependency,
    Tributary,
    Inhabited,       // presence of communities
    Frequented,      // used or frequented
    SeasonalUse,
    LocalAuthority,
    Shared,
    Contested,
    Undocumented,
    // Phase 5.3 (docs/history/POLITICAL_ORGANIZATIONS_MODEL.md §8):
    Jurisdiction,  // authority limited to some competences (justice, religion, trade...)
    Claimed,       // sovereignty or authority asserted, not exercised
};

enum class Importance { Standard, Major };  // major claims need an independent reviewer

struct Locator {
    std::string page, chapter, section, paragraph, document, shelfmark, url, resource_id;
    [[nodiscard]] bool empty() const {
        return page.empty() && chapter.empty() && section.empty() && paragraph.empty() && document.empty() &&
               shelfmark.empty() && url.empty() && resource_id.empty();
    }
};

struct ResearchCitation {
    std::string source;  // registry id
    Locator locator;
    std::string note;
};

// When a statement holds. from/to: the declared validity; earliest/latest: the
// widest bounds the evidence allows; event_date: the date of a single event.
struct ResearchPeriod {
    std::string from, to;
    std::string precision;  // day | month | year | decade | century | approximate | unknown
    std::string earliest, latest;
    std::string event_date;
    std::string note;
};

struct ProvinceLink {
    std::string province;  // id of a technical province of the world map
    std::string fit;       // exact | partial | approximate | uncertain
};

struct TerritorySpec {
    TerritorialRelation relation = TerritorialRelation::Undocumented;
    bool exclusive = false;
    std::string localization;  // precise | approximate | regional | unknown
    std::string boundary;      // defined | fuzzy | unknown
    std::vector<std::string> overlaps;  // entities with a relation to the same area
    std::vector<std::string> competences;  // phase 5.3: what the authority covers (required for jurisdiction)
    bool discontinuous = false;            // phase 5.3: exercised intermittently or in pockets
};

// Phase 5.3: one characteristic of a political organisation, for the information
// types organization_type, authority_form, legitimacy, power_distribution,
// decision_making, succession, competence, mobilization and institution. Each
// characteristic is its own claim, so it has its own sources, period and confidence.
struct Characteristic {
    std::vector<std::string> values;  // closed vocabulary of the information type
    std::string label;                // institution: the organ or office described
};

// Phase 5.3: relation of the subject with another entity (information types
// political_relation and continuity). Never inferred from names or neighbourhood.
struct EntityRelation {
    std::string type;
    std::string object;  // entity id; empty only for continuity 'dissolved' and 'inactive'
    std::string nature;  // formal | effective | claimed | nominal | unknown
    std::string degree;  // full | partial | nominal | unknown (optional)
    std::vector<std::string> competences;
};

// Confidence per aspect (§6): an organisation can be certain and its borders not.
struct ConfidenceSet {
    std::optional<Confidence> overall, existence, location, chronology, authority_form, extent;
};

struct Interpretation {
    std::string id;
    std::string summary;
    std::vector<ResearchCitation> sources;
    std::string method;
    std::string note;
};

struct Controversy {
    std::string status;  // open | consensus
    std::string reasons;
    std::string consensus;
    std::string unknowns;
    std::string dependencies;  // bibliographic dependencies between the sources
};

struct RevisionEvent {
    int revision = 0;
    ResearchStatus from = ResearchStatus::Draft;
    ResearchStatus to = ResearchStatus::Draft;
    std::string by;
    std::string at;
    std::string note;  // the reason of the change: required
};

struct ResearchClaim {
    std::string id;
    std::string summary;
    std::string subject;           // entity id
    std::string information_type;  // closed list (validator)
    EpistemicCategory category = EpistemicCategory::Unknown;
    std::optional<ResearchPeriod> period;
    std::string area;
    std::vector<ProvinceLink> provinces;
    std::optional<TerritorySpec> territory;
    std::optional<Characteristic> characteristic;  // phase 5.3
    std::optional<EntityRelation> relation;        // phase 5.3
    std::vector<ResearchCitation> sources;
    ConfidenceSet confidence;
    std::vector<Interpretation> alternatives;
    std::optional<Controversy> controversy;
    std::string method;  // for estimates and inferences
    ResearchStatus status = ResearchStatus::Draft;
    Importance importance = Importance::Standard;
    std::string superseded_by;
    bool incorporates_material = false;  // copies text, geometry or tables from the sources
    int revision = 0;
    std::vector<RevisionEvent> history;
    std::string notes;
};

struct NameRecord {
    std::string form;
    std::string type;  // endonym | exonym | contemporary_attestation | historiographic | transliteration | variant | game_convention
    std::string language;
    std::string script;
    std::optional<ResearchPeriod> period;
    std::string meaning;  // only with a source: etymologies are never invented
    std::vector<ResearchCitation> sources;
    std::string rationale;  // why the game uses this name (game_convention)
};

struct HistoricalEntity {
    std::string id;
    std::string kind;  // closed list (validator): not only states
    std::vector<NameRecord> names;
    std::string description;  // phase 5.3: what the entity is, in a sentence (no facts without claims)
    std::string notes;
};

// Phase 5.2: census of a technical province (docs/history/PROVINCE_CLASSIFICATION_RULES.md).
// A record says what is known of a province, never who owns it: the historical
// classification is backed by claims, and their provenance says how well.
struct CensusClassification {
    std::string category;  // centralized_state ... undocumented (closed list)
    std::vector<std::string> claims;
    std::string note;
};

struct CensusGeography {
    std::string continent, macroregion, subregion;
    std::string research_area;     // one of the 13 areas of the 5.1 inventory, or empty
    std::string modern_reference;  // modern country code of the map unit: a geographic reference only
    double area_km2 = 0;
    bool coastal = false;
};

struct CensusRecord {
    std::string province;
    std::string name;  // name shown by the game when the record was written
    CensusGeography geography;
    std::string dataset_attribution, dataset_rule, dataset_confidence, dataset_gap;  // what phase 2.5 recorded
    std::vector<std::string> claimed_by;                                             // nations of the game with a claim
    std::vector<CensusClassification> classifications;
    std::vector<CensusClassification> alternatives;
    std::string presence;  // documented | probable | not_verified | absence_documented | insufficient
    std::vector<std::string> presence_claims;
    std::string precision;  // province | approximate_area | macroregion | generic | uncertain
    std::optional<Confidence> confidence;
    std::optional<Controversy> controversy;
    std::string research_needs;
    std::string gaps;
    ResearchStatus status = ResearchStatus::Draft;
    int revision = 0;
    std::vector<RevisionEvent> history;
    std::string notes;
};

struct ResearchFile {
    std::string path;
    std::string region;
    std::vector<HistoricalEntity> entities;
    std::vector<ResearchClaim> claims;
    std::vector<CensusRecord> census;  // phase 5.2, optional
};

[[nodiscard]] std::string_view to_string(EpistemicCategory v);
[[nodiscard]] std::string_view to_string(ResearchStatus v);
[[nodiscard]] std::string_view to_string(TerritorialRelation v);
[[nodiscard]] std::optional<EpistemicCategory> parse_epistemic_category(std::string_view s);
[[nodiscard]] std::optional<ResearchStatus> parse_research_status(std::string_view s);
[[nodiscard]] std::optional<TerritorialRelation> parse_territorial_relation(std::string_view s);
[[nodiscard]] std::optional<Importance> parse_importance(std::string_view s);

// Workflow of a claim; from == to is a content revision, allowed only while the
// claim is still open (draft, researching, needs_revision, disputed).
[[nodiscard]] bool is_research_transition_allowed(ResearchStatus from, ResearchStatus to, EpistemicCategory category);

// Relations that by their nature never exclude other authorities from an area.
[[nodiscard]] bool is_non_exclusive(TerritorialRelation relation);

// Phase 5.3: entity kinds that describe a political organisation or a form of
// authority. 'people' (a cultural community) and 'territory' (a place) are not:
// they cannot carry political characteristics or relations.
[[nodiscard]] bool is_political_kind(std::string_view kind);

[[nodiscard]] std::optional<ResearchFile> parse_research(std::string_view text, std::string_view context, geo::IssueLog& log);
[[nodiscard]] std::optional<ResearchFile> load_research(const std::filesystem::path& path, geo::IssueLog& log);

// Validates a set of research files together (ids are unique across files).
// known_provinces: ids of the technical provinces; empty = not checked.
void validate_research(const std::vector<ResearchFile>& files, const Registry& registry,
                       const std::set<std::string>& known_provinces, const ValidationOptions& options, geo::IssueLog& log);

// Two versions of the same research file: nothing may be overwritten in silence.
// A changed claim needs a higher revision and keeps the earlier history; a claim
// is never deleted (it becomes rejected or superseded).
void compare_research_versions(const ResearchFile& before, const ResearchFile& after, geo::IssueLog& log);

// The same comparison over whole sets of files (claims may move between files;
// a removed file removes its claims). Used by aeternum_validate --research-base.
void compare_research_sets(const std::vector<ResearchFile>& before, const std::vector<ResearchFile>& after, geo::IssueLog& log);

// Census of the provinces the 1444 scenario leaves without an owner: every
// target has exactly one record and no record names another province.
void validate_census_coverage(const std::vector<ResearchFile>& files, const std::set<std::string>& targets,
                              const std::set<std::string>& known_provinces, geo::IssueLog& log);

// Census workflow: the claim workflow without the verification steps, which
// belong to the claims a record cites.
[[nodiscard]] bool is_census_transition_allowed(ResearchStatus from, ResearchStatus to);

// The game values that cite research claims (Claim::research) must agree with
// them: an approximation cannot be shipped as a documented fact.
void validate_research_links(const ProvenanceFile& file, const std::vector<ResearchFile>& research, geo::IssueLog& log);

}  // namespace aeternum::sources
