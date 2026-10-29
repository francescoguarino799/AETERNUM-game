// Province data model: stable ids, lifecycle (rename, split, merge, retire),
// name variants, kind, technical metadata, schema migration and the view of
// sources and provenance built from the registry.

#include <gtest/gtest.h>

#include "geo/geometry.hpp"
#include "provinces/checks.hpp"
#include "provinces/edit.hpp"
#include "provinces/generate.hpp"
#include "provinces/io.hpp"
#include "provinces/provenance.hpp"
#include "sources/parse.hpp"
#include "test_support.hpp"

using namespace aeternum;
using namespace aeternum::provinces;
using sources::ReviewStatus;

namespace {

constexpr const char* kToday = "2026-10-23";

Province make(const std::string& id, geo::Polygon shape) {
    Province p;
    p.id = id;
    p.name = "Name " + id;
    p.continent_id = "europe";
    p.generation_method = GenerationMethod::Manual;
    p.geometry_source = GeometrySource::GameplayApproximation;
    p.notes = "test geometry";
    p.source_refs.push_back({"natural_earth_5_1_2", "ne_10m_land", "", "", "5.1.2"});
    p.geometry = {shape};
    p.raw_geometry = closed_rings(p.geometry);
    p.geometry_type = "MultiPolygon";
    p.revision.geometry_hash = geometry_hash(p.geometry);
    p.revision.history.push_back({"2026-10-20", "github:author", HistoryAction::Edit, std::nullopt, std::nullopt, "drawn",
                                  p.revision.geometry_hash, "qgis 3.40"});
    derive_dates(p);
    return p;
}

Dataset make_dataset(std::vector<Province> provinces) {
    Dataset d;
    d.set.id = "test_set";
    d.set.name = "Test";
    d.set.extent = {test::square(-10, -10, 60)};
    d.provinces = std::move(provinces);
    return d;
}

Report integrity(const Dataset& d) {
    Report r;
    check_integrity(d, r);
    return r;
}

std::size_t errors(const Report& r) {
    std::size_t n = 0;
    for (const Issue& i : r.issues()) n += i.level == Level::Error ? 1u : 0u;
    return n;
}

// Verifies a province the way the review workflow does (two people).
void verify(Province& p) {
    p.revision.history.push_back({kToday, "github:a", HistoryAction::Review, ReviewStatus::Draft, ReviewStatus::InReview,
                                  "submit", p.revision.geometry_hash, {}});
    p.revision.history.push_back({kToday, "github:b", HistoryAction::Review, ReviewStatus::InReview, ReviewStatus::Verified,
                                  "checked", p.revision.geometry_hash, {}});
    p.boundary_status = ReviewStatus::Verified;
    p.revision.verified_geometry_hash = p.revision.geometry_hash;
    derive_dates(p);
}

sources::Registry registry_with(const std::string& id, sources::LicenseStatus licence, ReviewStatus review,
                                const std::string& version = "5.1.2") {
    sources::Registry registry;
    sources::Source s;
    s.id = id;
    s.title = id;
    s.dataset_version = version;
    s.license.status = licence;
    s.review.status = review;
    s.usage = sources::Usage::InUse;
    s.data_types = {"historical_boundaries"};
    registry.sources.push_back(s);
    return registry;
}

const char* kV1File = R"({"type":"FeatureCollection","aeternum_schema":"aeternum-provinces/1","set":"test_set","features":[
 {"type":"Feature","properties":{"id":"milano","name":"Milano","region_id":"","continent_id":"europe",
  "boundary_status":"draft","generation_method":"automatic","geometry_source":"generated_draft",
  "source_refs":[{"source":"natural_earth_5_1_2","citation":"ne_10m_land"}],"notes":"draft",
  "revision":{"geometry_hash":"","verified_geometry_hash":"","history":[
   {"at":"2026-10-01","by":"automation:aeternum_provinces","action":"generated","note":"draft","geometry_hash":""},
   {"at":"2026-10-05","by":"github:x","action":"edit","note":"moved","geometry_hash":""}]}},
  "geometry":{"type":"Polygon","coordinates":[[[0,0],[1,0],[1,1],[0,1],[0,0]]]}}]})";

}  // namespace

// 1. A valid province -------------------------------------------------------------------

TEST(ProvinceModel, ValidProvinceHasEveryFieldAndNoIssues) {
    Province p = make("milano", test::square(0, 0, 1));
    p.names = {{"la", "Mediolanum"}, {"lmo", "Milan"}, {"de-CH", "Mailand"}};
    const Report r = integrity(make_dataset({p}));
    EXPECT_EQ(r.issues().size(), 0u) << (r.issues().empty() ? "" : r.issues().front().message);
    EXPECT_EQ(p.kind, ProvinceKind::Land) << "land is the default kind";
    EXPECT_EQ(p.revision.created_at, "2026-10-20");
    EXPECT_EQ(p.revision.modified_at, "2026-10-20");
}

// 2. Unique ids, also against retired ones and across sets ------------------------------

TEST(ProvinceModel, IdsAreUniqueIncludingRetiredIdsAndOtherSets) {
    Dataset d = make_dataset({make("a", test::square(0, 0, 1)), make("a", test::square(2, 0, 1))});
    EXPECT_EQ(integrity(d).count("schema.duplicate_id"), 1u);

    Dataset reused = make_dataset({make("old", test::square(0, 0, 1))});
    reused.retired.push_back({"old", "Old", kToday, "github:x", RetireReason::Retire, {}, "gone", ""});
    EXPECT_EQ(integrity(reused).count("id.reused"), 1u) << "a retired id never comes back";

    Dataset one = make_dataset({make("x", test::square(0, 0, 1))});
    Dataset two = make_dataset({make("y", test::square(5, 0, 1))});
    two.set.id = "other";
    two.set.extent = {test::square(100, 0, 10)};
    two.retired.push_back({"x", "X", kToday, "github:x", RetireReason::Retire, {}, "gone", ""});
    Report across;
    check_across_sets({one, two}, across);
    EXPECT_EQ(across.count("id.reused"), 1u);

    for (const char* bad : {"Milano", "1milano", "mi-lano", "", "milano!"}) {
        EXPECT_FALSE(is_valid_province_id(bad)) << bad;
    }
    EXPECT_TRUE(is_valid_province_id("val_demone"));
}

// 3. Stability across save / reload and load order ---------------------------------------

TEST(ProvinceModel, IdsAreStableAcrossSaveReloadAndOrder) {
    const std::vector<Province> list{make("torino", test::square(0, 0, 1)), make("asti", test::square(2, 0, 1)),
                                     make("genova", test::square(4, 0, 1))};
    std::vector<Province> reversed(list.rbegin(), list.rend());
    Report r1, r2;
    const auto a = parse_provinces(provinces_to_geojson("test_set", list), "a", "test_set", r1);
    const auto b = parse_provinces(provinces_to_geojson("test_set", reversed), "b", "test_set", r2);
    ASSERT_TRUE(a && b);
    Dataset da = make_dataset(*a), db = make_dataset(*b);
    for (const Province& p : list) {
        ASSERT_NE(da.find(p.id), nullptr);
        ASSERT_NE(db.find(p.id), nullptr);
        EXPECT_EQ(da.find(p.id)->revision.geometry_hash, db.find(p.id)->revision.geometry_hash)
            << "an id means the same province whatever the position in the file";
        EXPECT_EQ(da.find(p.id)->name, p.name);
    }
    EXPECT_NE(da.provinces.front().id, db.provinces.front().id) << "the order differs, the ids do not";
}

// 4. Renaming keeps the id ---------------------------------------------------------------

TEST(ProvinceModel, RenameKeepsIdGeometryAndReview) {
    Province p = make("val_demone", test::square(0, 0, 1));
    verify(p);
    Dataset d = make_dataset({p});
    const std::string hash = p.revision.geometry_hash;
    ASSERT_EQ(rename_province(d, "val_demone", "Val Demone", "github:x", "historical spelling", kToday), "");
    const Province& q = d.provinces.front();
    EXPECT_EQ(q.id, "val_demone");
    EXPECT_EQ(q.name, "Val Demone");
    EXPECT_EQ(q.revision.geometry_hash, hash);
    EXPECT_EQ(q.boundary_status, ReviewStatus::Verified) << "a name change does not reopen the boundary review";
    EXPECT_EQ(q.revision.history.back().action, HistoryAction::Rename);
    EXPECT_EQ(q.revision.modified_at, kToday);
    Report r;
    check_revisions(d, kToday, r);
    EXPECT_EQ(errors(r), 0u);
    EXPECT_NE(rename_province(d, "missing", "X", "github:x", "", kToday), "");
    EXPECT_NE(rename_province(d, "val_demone", "", "github:x", "", kToday), "");
}

// 5. Serialization of every model field --------------------------------------------------

TEST(ProvinceModel, EveryFieldSurvivesSerialization) {
    Province p = make("a", test::square(0, 0, 1));
    p.names = {{"la", "Alpha"}, {"it", "Alfa"}};
    p.predecessors = {"old"};
    p.source_refs.front().accessed_at = "2026-10-20";
    Province s = make("gulf", test::square(5, 0, 1));
    s.kind = ProvinceKind::Sea;
    const std::vector<RetiredProvince> retired{
        {"old", "Old", "2026-10-21", "github:x", RetireReason::Split, {"a"}, "split in two", "sha256:00"}};
    const std::string text = provinces_to_geojson("test_set", {p, s}, retired);
    Report r;
    ProvincesFileExtras extras;
    const auto loaded = parse_provinces(text, "t", "test_set", r, &extras);
    ASSERT_TRUE(loaded.has_value());
    EXPECT_EQ(r.issues().size(), 0u);
    EXPECT_EQ(extras.schema, kProvincesSchema);
    const Province& a = (*loaded)[0];
    ASSERT_EQ(a.names.size(), 2u);
    EXPECT_EQ(a.names[0].lang, "it") << "names are written sorted by language";
    EXPECT_EQ(a.predecessors, std::vector<std::string>{"old"});
    EXPECT_EQ(a.source_refs.front().dataset_version, "5.1.2");
    EXPECT_EQ(a.source_refs.front().accessed_at, "2026-10-20");
    EXPECT_EQ(a.revision.history.front().tool, "qgis 3.40");
    EXPECT_EQ((*loaded)[1].kind, ProvinceKind::Sea);
    ASSERT_EQ(extras.retired.size(), 1u);
    EXPECT_EQ(extras.retired[0].reason, RetireReason::Split);
    EXPECT_EQ(extras.retired[0].successors, std::vector<std::string>{"a"});
    EXPECT_EQ(provinces_to_geojson("test_set", *loaded, extras.retired), text) << "canonical and stable";
}

// 6. Invalid required data ---------------------------------------------------------------

TEST(ProvinceModel, InvalidDataIsReportedWithItsLocation) {
    Report r;
    (void)parse_provinces(R"({"type":"FeatureCollection","aeternum_schema":"aeternum-provinces/2","set":"test_set","features":[
        {"type":"Feature","properties":{"id":"a","name":"A","names":["la"],"boundary_status":"draft",
         "generation_method":"automatic","geometry_source":"generated_draft","revision":{"history":[]}},
         "geometry":{"type":"Polygon","coordinates":[[[0,0],[1,0],[1,1],[0,0]]]}},
        {"type":"Feature","properties":{"id":"b","name":"B","kind":"swamp","boundary_status":"draft",
         "generation_method":"automatic","geometry_source":"generated_draft",
         "revision":{"created_at":"unknown","modified_at":"unknown","history":[]}},
         "geometry":{"type":"Polygon","coordinates":[[[0,0],[1,0],[1,1],[0,0]]]}}]})",
                          "bad", "test_set", r);
    EXPECT_EQ(r.count("schema.required"), 3u) << "kind, created_at and modified_at are required in schema 2";
    EXPECT_EQ(r.count("schema.type"), 1u) << "names must be an object";
    EXPECT_EQ(r.count("schema.enum"), 1u) << "unknown kind";
    for (const Issue& i : r.issues()) EXPECT_NE(i.message.find("feature"), std::string::npos) << "located: " << i.message;

    Report version;
    (void)parse_provinces(R"({"type":"FeatureCollection","aeternum_schema":"aeternum-provinces/9","set":"test_set","features":[]})",
                          "future", "test_set", version);
    EXPECT_EQ(version.count("schema.version"), 1u);

    Province p = make("a", test::square(0, 0, 1));
    p.names = {{"Latin", "Alpha"}, {"la", ""}, {"la", "Again"}};
    p.revision.modified_at = "2030-01-01";  // edited by hand
    const Report checks = integrity(make_dataset({p}));
    EXPECT_EQ(checks.count("schema.bad_lang"), 1u);
    EXPECT_EQ(checks.count("schema.duplicate_lang"), 1u);
    EXPECT_EQ(checks.count("schema.required"), 1u);
    EXPECT_EQ(checks.count("metadata.dates_mismatch"), 1u);
    EXPECT_TRUE(is_valid_lang_tag("grc"));
    EXPECT_FALSE(is_valid_lang_tag("it-"));
}

// 7. Link to the registered sources ------------------------------------------------------

TEST(ProvinceModel, GeometrySourcesAreResolvedInTheRegistry) {
    geo::IssueLog log;
    const auto registry = sources::load_registry(test::source_dir() / "data/sources/registry.json", log);
    ASSERT_TRUE(registry.has_value());
    Province p = make("a", test::square(0, 0, 1));
    p.source_refs.push_back({"atlas_that_does_not_exist", "p. 3", "", "", ""});
    const ProvinceProvenance view = provenance_of(p, *registry, nullptr);
    ASSERT_EQ(view.geometry.size(), 2u);
    ASSERT_NE(view.geometry[0].source, nullptr);
    EXPECT_EQ(view.geometry[0].source->id, "natural_earth_5_1_2");
    EXPECT_EQ(view.geometry[0].source->license.status, registry->find("natural_earth_5_1_2")->license.status)
        << "the licence is read from the registry, not copied into the province";
    EXPECT_FALSE(view.geometry[0].version_differs);
    EXPECT_EQ(view.geometry[1].source, nullptr);

    const sources::Registry newer = registry_with("natural_earth_5_1_2", sources::LicenseStatus::VerifiedCompatible,
                                                  ReviewStatus::Verified, "6.0.0");
    EXPECT_TRUE(provenance_of(make("b", test::square(0, 0, 1)), newer, nullptr).geometry[0].version_differs)
        << "a geometry derived from an older dataset version is flagged";
}

// 8. Province status and source status are different things --------------------------------

TEST(ProvinceModel, ProvinceStatusIsNotSourceStatus) {
    Province p = make("a", test::square(0, 0, 1));
    p.source_refs = {{"atlas", "plate 12", "", "", ""}};
    verify(p);
    const auto unapproved = registry_with("atlas", sources::LicenseStatus::PendingReview, ReviewStatus::Draft);
    const auto approved = registry_with("atlas", sources::LicenseStatus::VerifiedCompatible, ReviewStatus::Verified);

    ProvinceProvenance view = provenance_of(p, unapproved, nullptr);
    EXPECT_EQ(view.boundary_status, ReviewStatus::Verified);
    EXPECT_EQ(view.geometry[0].source->review.status, ReviewStatus::Draft);
    EXPECT_FALSE(view.historically_verified) << "a verified boundary on an unapproved source is not historical truth";

    EXPECT_FALSE(provenance_of(p, approved, nullptr).historically_verified)
        << "a manual drawing is approved for the game, not a historical reconstruction";

    p.geometry_source = GeometrySource::HistoricalReconstruction;
    EXPECT_TRUE(provenance_of(p, approved, nullptr).historically_verified);
    EXPECT_FALSE(provenance_of(p, unapproved, nullptr).historically_verified);

    Province draft = make("b", test::square(0, 0, 1));
    draft.generation_method = GenerationMethod::Automatic;
    draft.geometry_source = GeometrySource::GeneratedDraft;
    EXPECT_FALSE(provenance_of(draft, approved, nullptr).historically_verified)
        << "an automatic import from a modern dataset is never historically verified";
}

// 9. Missing provenance is explicit -------------------------------------------------------

TEST(ProvinceModel, MissingProvenanceIsReportedNotInvented) {
    Province p = make("a", test::square(0, 0, 1));
    p.source_refs.clear();
    p.names = {{"la", "Alpha"}};
    const sources::Registry registry;
    ProvinceProvenance none = provenance_of(p, registry, nullptr);
    EXPECT_TRUE(none.geometry.empty());
    for (const AttributeSource& a : none.attributes) EXPECT_EQ(a.state, AttributeProvenance::Missing) << a.field;
    EXPECT_NE(std::find(none.uncertainties.begin(), none.uncertainties.end(), "no geometry source recorded"),
              none.uncertainties.end());

    sources::ProvenanceFile file;
    sources::Claim defaults;
    defaults.kind = sources::ClaimKind::DesignChoice;
    file.defaults = defaults;
    sources::Claim name;
    name.subject = "province:a";
    name.field = "names.la";
    name.kind = sources::ClaimKind::Attested;
    file.claims.push_back(name);
    const ProvinceProvenance some = provenance_of(p, registry, &file);
    for (const AttributeSource& a : some.attributes) {
        EXPECT_EQ(a.state, a.field == "names.la" ? AttributeProvenance::Explicit : AttributeProvenance::Default) << a.field;
    }

    Province empty = make("b", test::square(0, 0, 1));
    empty.revision.history.clear();
    derive_dates(empty);
    EXPECT_EQ(empty.revision.created_at, "unknown");
    EXPECT_EQ(integrity(make_dataset({empty})).count("metadata.unknown"), 1u);
}

// Lifecycle: split, merge, retire ----------------------------------------------------------

TEST(ProvinceModel, SplitRetiresTheIdAndLinksTheSuccessors) {
    Dataset d = make_dataset({make("sicilia", test::square(0, 0, 2)), make("val_di_mazara", test::square(0, 0, 1)),
                              make("val_di_noto", test::square(1, 0, 1))});
    ASSERT_EQ(retire_province(d, "sicilia", RetireReason::Split, {"val_di_mazara", "val_di_noto"}, "github:x",
                              "split along the historical valli", kToday),
              "");
    EXPECT_EQ(d.find("sicilia"), nullptr);
    ASSERT_NE(d.find_retired("sicilia"), nullptr);
    EXPECT_EQ(d.find_retired("sicilia")->name, "Name sicilia");
    EXPECT_EQ(d.find("val_di_noto")->predecessors, std::vector<std::string>{"sicilia"});
    EXPECT_EQ(errors(integrity(d)), 0u);

    EXPECT_NE(retire_province(d, "val_di_noto", RetireReason::Merge, {"nowhere"}, "github:x", "x", kToday), "");
    EXPECT_NE(retire_province(d, "val_di_noto", RetireReason::Replace, {}, "github:x", "x", kToday), "");
    EXPECT_NE(retire_province(d, "val_di_noto", RetireReason::Merge, {"val_di_mazara"}, "github:x", "", kToday), "")
        << "a note is required";

    Dataset broken = d;
    broken.find("val_di_noto")->predecessors.push_back("ghost");
    EXPECT_EQ(integrity(broken).count("lineage.unknown_predecessor"), 1u);

    // A seed with a retired id is never turned into a new province.
    Dataset seeded = d;
    seeded.set.seeds.push_back({"sicilia", {0.5, 0.5}, "test", "Sicilia", ""});
    GenerateOptions options;
    options.today = kToday;
    const GenerateResult result = generate_drafts(seeded, {test::square(0, 0, 3)}, options);
    EXPECT_EQ(result.report.count("id.reused"), 1u);
    EXPECT_EQ(result.dataset.find("sicilia"), nullptr);
}

TEST(ProvinceModel, VerifiedProvinceCanBeRetiredOnlyByAPerson) {
    Province p = make("a", test::square(0, 0, 1));
    verify(p);
    Dataset d = make_dataset({p, make("b", test::square(1, 0, 1))});
    EXPECT_NE(retire_province(d, "a", RetireReason::Merge, {"b"}, "assistant:claude", "merge", kToday), "");
    EXPECT_EQ(retire_province(d, "a", RetireReason::Merge, {"b"}, "github:x", "merge", kToday), "");
}

TEST(ProvinceModel, SeaZonesAreNotCheckedAsLand) {
    Province sea = make("golfo", test::square(20, 0, 2));
    sea.kind = ProvinceKind::Sea;
    sea.sea = SeaInfo{};
    const Dataset d = make_dataset({make("a", test::square(0, 0, 1)), sea});
    CheckOptions options;
    options.today = kToday;
    const geo::MultiPolygon land{test::square(0, 0, 1)};
    options.land = &land;
    const ValidationResult result = validate_dataset(d, options);
    EXPECT_EQ(result.report.count("kind.not_supported"), 0u) << "sea zones are supported since phase 2.4";
    EXPECT_EQ(result.report.count("coverage.over_sea"), 0u) << "a sea zone is not land outside the coast";
    EXPECT_EQ(errors(result.report), 0u);
    // A sea zone without its sea attributes is an error, not a default.
    Dataset bare = d;
    bare.find("golfo")->sea.reset();
    EXPECT_EQ(validate_dataset(bare, options).report.count("sea.missing_info"), 1u);
}

// 10. Compatibility with the existing pilot data and with schema 1 -----------------------

TEST(ProvinceModel, SchemaOneIsReadAndMigratedWithABackup) {
    Report r;
    ProvincesFileExtras extras;
    const auto loaded = parse_provinces(kV1File, "v1", "test_set", r, &extras);
    ASSERT_TRUE(loaded.has_value());
    EXPECT_EQ(r.issues().size(), 0u) << (r.issues().empty() ? "" : r.issues().front().message);
    EXPECT_EQ(extras.schema, kProvincesSchemaV1);
    const Province& p = loaded->front();
    EXPECT_EQ(p.id, "milano");
    EXPECT_EQ(p.kind, ProvinceKind::Land);
    EXPECT_EQ(p.revision.created_at, "2026-10-01");
    EXPECT_EQ(p.revision.modified_at, "2026-10-05");

    const auto dir = test::temp_dir("province_migration") / "test_set";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    test::write_file(dir / "set.json",
                     R"({"schema":"aeternum-province-set/2","id":"test_set","name":"T","coverage":"partial","extent":[[0,0],[5,0],[5,5],[0,5]]})");
    test::write_file(dir / "provinces.geojson", kV1File);
    Report load;
    auto d = load_dataset(dir, load);
    ASSERT_TRUE(d.has_value());
    EXPECT_NE(save_provinces(*d), "") << "an old file is never rewritten silently";
    ASSERT_EQ(migrate_provinces_file(*d, "github:x", kToday), "");
    const auto backup = dir / "provinces.geojson.aeternum-provinces-1.bak";
    ASSERT_TRUE(std::filesystem::exists(backup));
    std::ifstream in(backup, std::ios::binary);
    const std::string original((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    EXPECT_EQ(original, kV1File) << "the original is kept byte for byte";

    Report again;
    const auto migrated = load_dataset(dir, again);
    ASSERT_TRUE(migrated.has_value());
    EXPECT_EQ(migrated->file_schema, kProvincesSchema);
    EXPECT_EQ(migrated->provinces.front().id, "milano");
    EXPECT_EQ(migrated->provinces.front().revision.history.back().action, HistoryAction::Migrated);
    EXPECT_EQ(migrated->provinces.front().revision.modified_at, kToday);
    EXPECT_EQ(migrate_provinces_file(*d, "github:x", kToday), "") << "already current: nothing to do";
}

TEST(ProvinceModel, ItalyPilotLoadsInTheModel) {
    Report load;
    const auto d = load_dataset(test::source_dir() / "data/world/provinces/italia_pilota", load);
    ASSERT_TRUE(d.has_value());
    EXPECT_EQ(load.issues().size(), 0u);
    EXPECT_EQ(d->file_schema, kProvincesSchema);
    ASSERT_EQ(d->provinces.size(), 46u);
    ASSERT_EQ(d->set.seeds.size(), 46u);
    for (const Seed& s : d->set.seeds) EXPECT_NE(d->find(s.id), nullptr) << s.id << ": pilot ids are preserved";
    EXPECT_EQ(errors(integrity(*d)), 0u);
    geo::IssueLog log;
    const auto registry = sources::load_registry(test::source_dir() / "data/sources/registry.json", log);
    ASSERT_TRUE(registry.has_value());
    const auto file = sources::load_provenance(test::source_dir() / "data/provenance/province_sets/italia_pilota.json", log);
    ASSERT_TRUE(file.has_value());
    for (const Province& p : d->provinces) {
        EXPECT_EQ(p.kind, ProvinceKind::Land);
        EXPECT_NE(p.revision.created_at, "unknown");
        const ProvinceProvenance view = provenance_of(p, *registry, &*file);
        EXPECT_FALSE(view.historically_verified) << p.id;
        ASSERT_FALSE(view.geometry.empty());
        EXPECT_NE(view.geometry[0].source, nullptr);
        for (const AttributeSource& a : view.attributes) EXPECT_NE(a.state, AttributeProvenance::Missing) << p.id << " " << a.field;
    }
}
