// Heraldic symbols, format 2 (docs/heraldry.md): historical status for 1444,
// years of use and attestation, external identifiers, licence terms, missing
// reasons, the choice of symbol by date and by part of the interface, and the
// inputs that make the asset pipeline reproducible. These are technical checks:
// they cannot certify that a symbol was in use in 1444; only a person can.

#include <gtest/gtest.h>

#include <fstream>
#include <set>

#include <nlohmann/json.hpp>

#include "game/emblems.hpp"
#include "heraldry/heraldry.hpp"
#include "provinces/sha256.hpp"
#include "test_support.hpp"
#include "world/campaign.hpp"

using namespace aeternum;
namespace fs = std::filesystem;
using nlohmann::json;

namespace {

heraldry::Registry real_registry() {
    geo::IssueLog log;
    auto r = heraldry::load_registry(test::source_dir() / "data/heraldry/heraldry.json", log);
    EXPECT_TRUE(r.has_value());
    EXPECT_EQ(log.error_count(), 0u);
    return r ? *r : heraldry::Registry{};
}

world::Campaign campaign() {
    geo::IssueLog log;
    auto c = world::load_campaign(test::source_dir() / "data/campaigns/world_1444/campaign.json", log);
    EXPECT_TRUE(c.has_value());
    return c ? *c : world::Campaign{};
}

json read_json(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    return json::parse(in, nullptr, false);
}

// A valid format-2 record around a real, decodable image copied into `root`.
struct Sample {
    fs::path root;
    json registry;
    json& symbol() { return registry["records"][0]["symbols"][0]; }
    void write() const {
        fs::create_directories(root / "data/heraldry");
        test::write_file(root / "data/heraldry/heraldry.json", registry.dump());
    }
    geo::IssueLog check(const std::vector<std::string>& nations = {"alfa"}) const {
        geo::IssueLog log;
        auto reg = heraldry::load_registry(root / "data/heraldry/heraldry.json", log);
        if (!reg) return log;
        heraldry::CheckOptions o;
        o.root = root;
        o.entities = nations;
        o.known = nations;
        heraldry::check_registry(*reg, o, log);
        return log;
    }
};

Sample sample(const std::string& name) {
    Sample s;
    s.root = test::temp_dir("heraldry2_" + name);
    const heraldry::Registry real = real_registry();
    const heraldry::Symbol* any = nullptr;
    for (const auto& [id, r] : real.records)
        if (!r.symbols.empty()) {
            any = &r.symbols.front();
            break;
        }
    EXPECT_NE(any, nullptr);
    const std::string file = "assets/heraldry/alfa/coat_of_arms.png";
    fs::create_directories(s.root / "assets/heraldry/alfa");
    fs::copy_file(test::source_dir() / any->file, s.root / file, fs::copy_options::overwrite_existing);
    std::ifstream in(s.root / file, std::ios::binary);
    const std::string bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    s.registry = {
        {"format", "aeternum.heraldry/2"},
        {"start_date", "1444-01-01"},
        {"records",
         json::array({{{"entity", "alfa"},
                       {"name", "Alfa"},
                       {"external_ids", {{"wikidata", "Q1"}, {"wikipedia_en", "Alfa"}, {"flags_repository", json::array()}}},
                       {"symbols",
                        json::array({{{"kind", "coat_of_arms"},
                                      {"role", "state"},
                                      {"status", "candidate"},
                                      {"historical_status", "RICOSTRUZIONE_DOCUMENTATA"},
                                      {"certainty", "medium"},
                                      {"file", file},
                                      {"width", any->width},
                                      {"height", any->height},
                                      {"sha256", provinces::sha256_hex(bytes)},
                                      {"period", "XV secolo"},
                                      {"used_from", "1400"},
                                      {"used_to", "1500"},
                                      {"historical_sources", json::array({{{"type", "primary"}, {"citation", "Stemmario"}, {"url", ""}}})},
                                      {"reviewed_by", "assistant:claude"},
                                      {"reviewed_on", "2026-10-27"},
                                      {"source",
                                       {{"repository", "Wikimedia Commons"},
                                        {"found_via", "search"},
                                        {"search_query", "alfa"},
                                        {"commons_title", "File:Alfa.svg"},
                                        {"description_url", "https://commons.wikimedia.org/wiki/File:Alfa.svg"},
                                        {"asset_url", "https://upload.wikimedia.org/alfa.png"},
                                        {"author", "Someone"},
                                        {"license", "CC BY-SA 4.0"},
                                        {"share_alike", true},
                                        {"attribution", "Someone, Alfa.svg, CC BY-SA 4.0"}}}}})},
                       {"rejected", json::array()}}})}};
    s.write();
    return s;
}

bool has(const geo::IssueLog& log, const std::string& code) {
    for (const auto& i : log.items())
        if (i.code == code) return true;
    return false;
}

}  // namespace

// 1, 2, 8. every nation has a record of format 2: a symbol with a historical status, or a reason for its absence
TEST(HeraldrySymbols, EveryNationHasATraceableRecord) {
    const heraldry::Registry reg = real_registry();
    EXPECT_EQ(reg.format, 2);
    const world::Campaign c = campaign();
    ASSERT_EQ(c.nations.size(), 300u);
    std::size_t missing = 0;
    for (const world::Nation& n : c.nations) {
        const heraldry::Record* r = reg.find(n.entity_id);
        ASSERT_NE(r, nullptr) << n.entity_id;
        EXPECT_FALSE(r->external.wikidata.empty()) << n.entity_id << ": no Wikidata item";
        // Priority 2: a nation without a historical symbol is shown by an original emblem, and still says why it has no
        // historical one; the historical coverage is what is measured here.
        bool historical = false;
        for (const heraldry::Symbol& s : r->symbols) historical = historical || !s.source.from_original();
        if (!historical) {
            ++missing;
            if (r->missing()) EXPECT_EQ(heraldry::historical_status(*r), heraldry::HistoricalStatus::Missing);
            EXPECT_FALSE(r->missing_reason.empty()) << n.entity_id << ": no reason for the missing historical symbol";
        }
        for (const heraldry::Symbol& s : r->symbols) {
            EXPECT_NE(s.historical, heraldry::HistoricalStatus::Missing) << s.file;
            EXPECT_NE(s.historical, heraldry::HistoricalStatus::VerifiedHistorically) << s.file << ": no person has verified a symbol yet";
        }
    }
    EXPECT_GT(missing, 0u) << "the historical coverage is not complete and must not look complete";
    // No record for an entity that is not in the dataset.
    std::set<std::string> known;
    const json entities = read_json(test::source_dir() / "data/history/1444/entities.json");
    for (const auto& e : entities["entities"]) known.insert(e["id"].get<std::string>());
    for (const auto& [id, r] : reg.records) EXPECT_TRUE(known.contains(id)) << id;
}

// 3. the schema of format 2: each field is checked
TEST(HeraldrySymbols, SchemaOfFormatTwoIsEnforced) {
    {
        Sample s = sample("valid");
        const geo::IssueLog log = s.check();
        EXPECT_EQ(log.error_count(), 0u) << (log.items().empty() ? "" : log.items().front().message);
    }
    {
        Sample s = sample("no_status");
        s.symbol().erase("historical_status");
        s.write();
        EXPECT_TRUE(has(s.check(), "heraldry.historical_status"));
    }
    {
        Sample s = sample("bad_format");
        s.registry["format"] = "aeternum.heraldry/9";
        s.write();
        EXPECT_TRUE(has(s.check(), "heraldry.format"));
    }
    {
        Sample s = sample("assistant_verifies");
        s.symbol()["historical_status"] = "VERIFICATO_STORICAMENTE";
        s.write();
        EXPECT_TRUE(has(s.check(), "heraldry.verified_by")) << "only a person verifies for 1444";
    }
    {
        Sample s = sample("years");
        s.symbol()["used_from"] = "1500";
        s.symbol()["used_to"] = "1400";
        s.write();
        EXPECT_TRUE(has(s.check(), "heraldry.period_range"));
        s.symbol()["used_from"] = "later";
        s.write();
        EXPECT_TRUE(has(s.check(), "heraldry.period_range"));
        s.symbol()["used_from"] = "1500";
        s.symbol()["used_to"] = "1600";
        s.write();
        const geo::IssueLog log = s.check();
        EXPECT_TRUE(has(log, "heraldry.period_start")) << "a symbol of a later period is reported";
        EXPECT_EQ(log.error_count(), 0u) << "a warning: the review decides";
    }
    {
        Sample s = sample("no_review_date");
        s.symbol().erase("reviewed_on");
        s.write();
        EXPECT_TRUE(has(s.check(), "heraldry.review"));
    }
}

// 4, 5. provenance and licence terms of every shipped image; a missing licence is an error
TEST(HeraldrySymbols, ProvenanceAndLicenceTerms) {
    const heraldry::Registry reg = real_registry();
    for (const auto& [id, r] : reg.records)
        for (const heraldry::Symbol& s : r.symbols) {
            EXPECT_FALSE(s.reviewed_on.empty()) << s.file;
            const std::string& url = s.source.asset_url;
            // Phase 2.12: an archive image is asked of the archive's IIIF server (the region of the page), not of Commons.
            if (s.source.from_archive()) EXPECT_TRUE(url.rfind("https://", 0) == 0 && url.find("/default.jpg") != std::string::npos) << s.file << ": IIIF request";
            else if (s.source.from_project()) EXPECT_TRUE(url.empty()) << s.file << ": drawn by the project, nothing downloaded";
            else EXPECT_TRUE(url.rfind("https://", 0) == 0 && url.find(".wikimedia.org/") != std::string::npos) << s.file << ": exact URL of the image";
            EXPECT_FALSE(s.source.attribution.empty()) << s.file;
            EXPECT_EQ(s.source.share_alike, s.source.license.find("SA") != std::string::npos) << s.file;
            // Priority 2: an original emblem names no historical source (it has none); every other symbol names one.
            EXPECT_EQ(s.historical_sources.empty(), s.source.from_original()) << s.file;
        }
    for (const char* field : {"license", "attribution"}) {
        Sample s = sample(std::string("no_") + field);
        s.symbol()["source"].erase(field);
        s.write();
        const geo::IssueLog log = s.check();
        EXPECT_TRUE(has(log, std::string(field) == "license" ? "heraldry.license" : "heraldry.license_terms")) << field;
    }
    Sample s = sample("share_alike");
    s.symbol()["source"]["share_alike"] = false;  // CC BY-SA without its condition
    s.write();
    EXPECT_TRUE(has(s.check(), "heraldry.license_terms"));
}

// Phase 2.12: an image from an archive's own digitisation (no Commons file) needs the institution, the shelfmark, the
// place in the document and the rights checked for the reproduction; without them the check fails.
TEST(HeraldrySymbols, ArchiveImagesNameTheDocumentAndTheRightsChecked) {
    const auto archive = [](Sample& s) {
        json& src = s.symbol()["source"];
        src["found_via"] = "archive";
        src.erase("commons_title");
        src.erase("article");
        src["institution"] = "Schweizerisches Nationalmuseum, Zürich";
        src["shelfmark"] = "AG 2760";
        src["locator"] = "2r, VNGERN";
        src["rights_note"] = "Public Domain mark on the record";
        src["description_url"] = "https://www.e-codices.unifr.ch/en/list/one/snm/AG002760";
    };
    {
        Sample s = sample("archive_ok");
        archive(s);
        s.write();
        EXPECT_FALSE(has(s.check(), "heraldry.provenance")) << "an archive image needs no Commons file";
    }
    for (const char* field : {"shelfmark", "locator", "institution"}) {
        Sample s = sample(std::string("archive_no_") + field);
        archive(s);
        s.symbol()["source"].erase(field);
        s.write();
        EXPECT_TRUE(has(s.check(), "heraldry.provenance")) << field;
    }
    Sample s = sample("archive_no_rights");
    archive(s);
    s.symbol()["source"].erase("rights_note");
    s.write();
    EXPECT_TRUE(has(s.check(), "heraldry.license"));
}

// 8, 10. a nation without symbol: the placeholder, its reason, never another state's image
TEST(HeraldrySymbols, MissingSymbolsArePlaceholdersWithAReason) {
    Sample s = sample("missing");
    s.registry["records"][0]["symbols"] = json::array();
    s.write();
    EXPECT_TRUE(has(s.check(), "heraldry.missing_reason"));
    s.registry["records"][0]["missing_reason"] = "nessuna immagine d'epoca trovata";
    s.write();
    EXPECT_FALSE(has(s.check(), "heraldry.missing_reason"));

    const heraldry::Registry reg = real_registry();
    for (const world::Nation& n : campaign().nations) {
        const game::CardSymbol sym = game::card_symbol(&reg, n.entity_id);
        if (!sym.present) {
            EXPECT_EQ(sym.historical, heraldry::HistoricalStatus::Missing);
            EXPECT_NE(sym.status.find("provvisorio"), std::string::npos);
            EXPECT_TRUE(sym.file.empty()) << n.entity_id << ": no image of another state";
        } else {
            EXPECT_EQ(sym.file.rfind("assets/heraldry/" + n.entity_id + "/", 0), 0u) << n.entity_id << ": the symbol is the state's own";
            EXPECT_NE(sym.historical, heraldry::HistoricalStatus::Missing);
        }
    }
}

// 11. the model separates the state from the dynasty and the ruler, and allows symbols by date
TEST(HeraldrySymbols, StateSymbolDoesNotFollowTheRulerAndCanChangeByDate) {
    heraldry::Record r;
    heraldry::Symbol old_arms;
    old_arms.kind = heraldry::Kind::CoatOfArms;
    old_arms.certainty = heraldry::Certainty::Medium;
    old_arms.file = "old.png";
    old_arms.used_from = "1385";
    old_arms.used_to = "1485";
    heraldry::Symbol new_arms = old_arms;
    new_arms.file = "new.png";
    new_arms.used_from = "1485";
    new_arms.used_to = "";
    heraldry::Symbol house;
    house.kind = heraldry::Kind::CoatOfArms;
    house.role = heraldry::Role::Dynastic;
    house.certainty = heraldry::Certainty::High;
    house.file = "house.png";
    heraldry::Symbol banner;
    banner.kind = heraldry::Kind::Flag;
    banner.certainty = heraldry::Certainty::Low;
    banner.file = "banner.png";
    r.symbols = {old_arms, new_arms, house, banner};
    ASSERT_NE(heraldry::primary_symbol_at(r, 1444), nullptr);
    EXPECT_EQ(heraldry::primary_symbol_at(r, 1444)->file, "old.png");
    EXPECT_EQ(heraldry::primary_symbol_at(r, 1500)->file, "new.png");
    EXPECT_EQ(heraldry::primary_symbol(r)->role, heraldry::Role::State) << "the house's arms, even more certain, do not replace the state's";
    EXPECT_EQ(heraldry::symbol_for(r, heraldry::Kind::Flag)->file, "banner.png") << "a list of sides gets the banner";
    EXPECT_EQ(heraldry::symbol_for(r, heraldry::Kind::CoatOfArms)->role, heraldry::Role::State);

    // A new ruler in the campaign does not touch the symbol: it is read by entity id only.
    const heraldry::Registry reg = real_registry();
    world::Campaign c = campaign();
    world::Nation* ven = nullptr;
    for (world::Nation& n : c.nations)
        if (n.tag == "VEN") ven = &n;
    ASSERT_NE(ven, nullptr);
    const game::CardSymbol before = game::card_symbol(&reg, ven->entity_id);
    ven->ruler = "un altro doge";
    ven->head.name = "Altro";
    EXPECT_EQ(game::card_symbol(&reg, ven->entity_id).file, before.file);
}

// EDTF bounds: what a stored year can mean.
TEST(HeraldrySymbols, EdtfYears) {
    int a = 0, b = 0;
    ASSERT_TRUE(heraldry::edtf_years("1385", a, b));
    EXPECT_EQ(a, 1385);
    EXPECT_EQ(b, 1385);
    ASSERT_TRUE(heraldry::edtf_years("14XX", a, b));
    EXPECT_EQ(a, 1400);
    EXPECT_EQ(b, 1499);
    ASSERT_TRUE(heraldry::edtf_years("1507~", a, b));
    EXPECT_EQ(a, 1507);
    ASSERT_TRUE(heraldry::edtf_years("898", a, b));
    EXPECT_EQ(a, 898);
    EXPECT_FALSE(heraldry::edtf_years("", a, b));
    EXPECT_FALSE(heraldry::edtf_years("later", a, b));
}

// External databases are matched by identifier: a Wikidata item shared by several
// entities is reported, and the Flags Repository entries are those of the item.
TEST(HeraldrySymbols, ExternalIdentifiersAreExplicit) {
    const json ids = read_json(test::source_dir() / "data/heraldry/external_ids.json");
    const json flags = read_json(test::source_dir() / "data/heraldry/flags_repository.json");
    ASSERT_FALSE(ids.is_discarded());
    ASSERT_FALSE(flags.is_discarded());
    EXPECT_EQ(flags["license"]["metadata"], "CC BY-SA 4.0") << "the derived database keeps the repository's licence";
    EXPECT_EQ(flags["commit"].get<std::string>().size(), 40u) << "pinned to one commit";
    for (const auto& [entity, v] : flags["entities"].items()) EXPECT_EQ(v["wikidata"], ids["entities"][entity]["wikidata"]) << entity;
    const heraldry::Registry reg = real_registry();
    geo::IssueLog log;
    heraldry::CheckOptions o;
    o.root = test::source_dir();
    o.decode = false;
    for (const world::Nation& n : campaign().nations) o.entities.push_back(n.entity_id);
    const json entities = read_json(test::source_dir() / "data/history/1444/entities.json");
    for (const auto& e : entities["entities"]) o.known.push_back(e["id"].get<std::string>());  // as the CLI does
    const heraldry::Coverage c = heraldry::check_registry(reg, o, log);
    EXPECT_EQ(log.error_count(), 0u);
    EXPECT_EQ(c.with_wikidata, 300u);
    EXPECT_TRUE(has(log, "heraldry.shared_external_id")) << "svezia, norvegia and unione_kalmar cite the same article";
    EXPECT_GT(c.suspicious, 0u);
    std::size_t total = 0;
    for (const auto& [k, n] : c.by_historical) total += n;
    EXPECT_EQ(total, 300u) << "every nation has exactly one historical status";
}

// 13. the pipeline can run again without network: every shipped image has its
// Commons metadata in the snapshot, with the same original file (an archive image has everything in its decision,
// scripts/heraldry/review.js, and is not in the snapshot: phase 2.12).
TEST(HeraldrySymbols, PipelineInputsAreUnderVersionControl) {
    const json snap = read_json(test::source_dir() / "data/heraldry/commons_snapshot.json");
    ASSERT_FALSE(snap.is_discarded());
    const heraldry::Registry reg = real_registry();
    std::size_t images = 0;
    for (const auto& [id, r] : reg.records)
        for (const heraldry::Symbol& s : r.symbols) {
            if (s.source.from_archive() || s.source.from_project()) continue;  // not from Commons (build.js --check redraws the project's)
            ++images;
            bool found = false;
            for (const auto& [key, v] : snap["files"].items())
                if (key.rfind(id + "|", 0) == 0 && v["commons"]["sha1"] == s.source.original_sha1) found = true;
            EXPECT_TRUE(found) << s.file;
        }
    EXPECT_EQ(snap["files"].size(), images);
    EXPECT_GT(images, 100u);
}

// The inventory has one line per nation, with the columns of the brief.
TEST(HeraldrySymbols, InventoryListsEveryNation) {
    const heraldry::Registry reg = real_registry();
    std::vector<heraldry::NationInfo> nations;
    for (const world::Nation& n : campaign().nations) nations.push_back({n.entity_id, n.tag, n.name});
    const std::string md = heraldry::inventory_markdown(reg, nations);
    const std::string csv = heraldry::inventory_csv(reg, nations);
    std::size_t lines = 0;
    for (const char ch : csv) lines += ch == '\n' ? 1 : 0;
    EXPECT_EQ(lines, nations.size() + 1);
    EXPECT_EQ(csv.rfind("id,tag,official_name,display_name,wikidata,flags_repository,symbol,kind,role,period,source,license,certainty,historical_status,review",
                        0),
              0u);
    EXPECT_NE(md.find("| venezia | VEN |"), std::string::npos);
    // Priority 2: every nation has an emblem; those without a historical symbol are listed as originals, never as a
    // historical status.
    EXPECT_NE(md.find("ORIGINALE_AETERNUM"), std::string::npos);
    // The checked-in inventory is the one these functions write.
    std::ifstream in(test::source_dir() / "data/heraldry/inventory.csv", std::ios::binary);
    const std::string on_disk((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    EXPECT_EQ(on_disk, csv) << "run aeternum_heraldry check --report";
}

// Phase 2.12.1: every flag says what kind of insignia it is (data/heraldry/insignia.json), in the terms of the time;
// the card names it so, and calls "bandiera dello Stato" only a flag recorded as one.
TEST(HeraldrySymbols, EveryFlagSaysWhatKindOfInsigniaItIs) {
    const heraldry::Registry r = real_registry();
    int flags = 0, state_flags = 0;
    for (const auto& [id, rec] : r.records)
        for (const heraldry::Symbol& s : rec.symbols) {
            EXPECT_TRUE(heraldry::insignia_fits(s.kind, s.insignia)) << id << " " << s.file;
            if (s.kind != heraldry::Kind::Flag) {
                EXPECT_FALSE(heraldry::is_flag_insignia(s.insignia)) << id << " " << s.file;
                continue;
            }
            ++flags;
            EXPECT_TRUE(heraldry::is_flag_insignia(s.insignia)) << id << " " << s.file << ": a flag without its kind of insignia";
            EXPECT_FALSE(s.insignia_note.empty()) << id << " " << s.file;
            state_flags += s.insignia == heraldry::Insignia::StateFlag ? 1 : 0;
            if (s.role == heraldry::Role::Dynastic)
                EXPECT_NE(s.insignia, heraldry::Insignia::StateFlag) << id << ": a house's banner is not the flag of the state";
        }
    EXPECT_GT(flags, 0);
    EXPECT_LT(state_flags, flags) << "most flags of 1444 are banners of arms, battle standards or flags of the charts";
    // The card names the kind: the Ottoman flag is the one the Catalan Atlas gives them, not a national flag.
    const game::CardSymbol ott = game::card_symbol(&r, "ottomano");
    ASSERT_TRUE(ott.present);
    EXPECT_EQ(ott.caption.rfind("Bandiera attribuita dalle carte nautiche", 0), 0u) << ott.caption;
    const game::CardSymbol eng = game::card_symbol(&r, "inghilterra");
    EXPECT_EQ(eng.caption.rfind("Stendardo del sovrano", 0), 0u) << eng.caption;
    game::StateCard card;
    card.is_state = true;
    card.entity = "lituania";
    game::add_symbol_section(card, &r);
    ASSERT_FALSE(card.tabs.empty());
    bool kind_row = false;
    for (const game::CardRow& row : card.tabs.back().sections.front().rows) kind_row = kind_row || (row.label == "Tipo d'insegna" && row.value == "insegna di battaglia");
    EXPECT_TRUE(kind_row) << "the Lithuanian banners of Grunwald are battle standards";
}

TEST(HeraldrySymbols, AnInsigniaThatDoesNotFitTheKindIsRefused) {
    {
        Sample s = sample("insignia_ok");
        s.symbol()["insignia"] = "arms";
        s.write();
        EXPECT_EQ(s.check().error_count(), 0u);
    }
    {
        Sample s = sample("insignia_banner_on_arms");
        s.symbol()["insignia"] = "royal_banner";
        s.write();
        EXPECT_TRUE(has(s.check(), "heraldry.insignia")) << "a coat of arms is not a banner";
    }
    {
        Sample s = sample("insignia_unknown");
        s.symbol()["insignia"] = "national_flag_1444";
        s.write();
        EXPECT_TRUE(has(s.check(), "heraldry.insignia"));
    }
}

// Phase 2.12.1: the provisional mark (no documented symbol) is the state's map colour framed by dashes of two inks:
// opaque, 3:2, nothing inside but the colour.
TEST(HeraldrySymbols, TheProvisionalMarkIsTheMapColourInADashedFrame) {
    const std::array<std::uint8_t, 3> colour{40, 120, 200};
    const game::ProvisionalMark m = game::provisional_mark(colour);
    ASSERT_EQ(m.width, game::kProvisionalMarkWidth);
    ASSERT_EQ(m.height, game::kProvisionalMarkHeight);
    ASSERT_EQ(m.rgba.size(), static_cast<std::size_t>(m.width * m.height * 4));
    const auto at = [&](int x, int y) {
        const std::size_t i = (static_cast<std::size_t>(y) * static_cast<std::size_t>(m.width) + static_cast<std::size_t>(x)) * 4;
        return std::array<std::uint8_t, 4>{m.rgba[i], m.rgba[i + 1], m.rgba[i + 2], m.rgba[i + 3]};
    };
    int light = 0, dark = 0;
    for (int y = 0; y < m.height; ++y)
        for (int x = 0; x < m.width; ++x) {
            const auto p = at(x, y);
            EXPECT_EQ(p[3], 255);
            const bool edge = x == 0 || y == 0 || x == m.width - 1 || y == m.height - 1;
            const std::array<std::uint8_t, 3> rgb{p[0], p[1], p[2]};
            if (edge) {
                EXPECT_NE(rgb, colour) << "the frame is never the colour";
                light += rgb == game::kProvisionalLight ? 1 : 0;
                dark += rgb == game::kProvisionalDark ? 1 : 0;
            }
        }
    EXPECT_GT(light, 10);
    EXPECT_GT(dark, 10);
    const auto centre = at(m.width / 2, m.height / 2);
    EXPECT_EQ((std::array<std::uint8_t, 3>{centre[0], centre[1], centre[2]}), colour);
}

// Phase 2.12.1: no approval is simulated. A symbol is verified only by a person's decision in human_review.json, and
// the assistant's proposals are not decisions.
TEST(HeraldrySymbols, NoApprovalIsSimulated) {
    std::ifstream in(test::source_dir() / "data/heraldry/human_review.json");
    const json human = json::parse(in, nullptr, false);
    ASSERT_FALSE(human.is_discarded());
    std::set<std::string> approved;
    for (const json& d : human.value("decisions", json::array())) {
        // P2-R: an acceptance for use in the game is the owner's (never a made-up person) and certifies nothing historical.
        if (d.value("scope", std::string{}) == "in_game_use") {
            EXPECT_EQ(d.value("authority", std::string{}), "project_owner");
            EXPECT_EQ(d.value("reviewer", std::string{}), "project_owner");
            continue;
        }
        if (d.value("decision", std::string{}) == "approved") {
            const std::string who = d.value("reviewer", std::string{});
            EXPECT_TRUE(who.rfind("person:", 0) == 0 || who.rfind("github:", 0) == 0) << who;
            EXPECT_GT(who.size(), 7u) << "a reviewer with a name";
            approved.insert(d.value("entity", std::string{}));
        }
    }
    const heraldry::Registry r = real_registry();
    for (const auto& [id, rec] : r.records)
        for (const heraldry::Symbol& s : rec.symbols) {
            if (s.status != heraldry::Status::Verified && s.historical != heraldry::HistoricalStatus::VerifiedHistorically) continue;
            EXPECT_TRUE(approved.contains(id)) << id << ": verified without a person's decision";
            EXPECT_EQ(s.reviewed_by.rfind("assistant", 0), std::string::npos) << id;
        }
    std::ifstream pin(test::source_dir() / "data/heraldry/review_proposals.json");
    const json proposals = json::parse(pin, nullptr, false);
    ASSERT_FALSE(proposals.is_discarded());
    EXPECT_EQ(proposals.value("proposed_by", std::string{}), "assistant:claude");
    for (const json& p : proposals.value("proposals", json::array()))
        EXPECT_NE(p.value("proposed_decision", std::string{}), "approved") << "a proposal says approve, never approved";
}

// Phase 2.12.2: every symbol says where its image comes from as a design; a document of the time, a modern drawing
// from sources, an original design (never historical) or a provisional asset. The project's own drawings are
// reconstructions from a cited blazon, with their SVG; an original design claiming a documented status is refused.
TEST(HeraldrySymbols, EverySymbolDeclaresItsDesignType) {
    const heraldry::Registry r = real_registry();
    int historical = 0, project = 0;
    for (const auto& [id, rec] : r.records)
        for (const heraldry::Symbol& s : rec.symbols) {
            EXPECT_NE(s.design, heraldry::DesignType::Unstated) << id << " " << s.file;
            if (s.design == heraldry::DesignType::AiOriginal) {
                EXPECT_NE(s.historical, heraldry::HistoricalStatus::DocumentedReconstruction) << id;
                EXPECT_NE(s.historical, heraldry::HistoricalStatus::VerifiedHistorically) << id;
            }
            historical += s.design == heraldry::DesignType::Historical ? 1 : 0;
            if (s.source.from_original()) {  // Priority 2: an original emblem of the project, declared as such
                EXPECT_EQ(s.design, heraldry::DesignType::AiOriginal) << id;
                continue;
            }
            if (s.source.from_project()) {
                ++project;
                // ED-3.9: a drawing of the project from a sourced blazon; an image generated with Figma AI says so.
                EXPECT_EQ(s.design, s.source.from_figma() ? heraldry::DesignType::AiReconstruction : heraldry::DesignType::HistoricalReconstruction)
                    << id << ": drawn from a blazon a source gives";
                if (s.source.from_figma()) {  // Figma studio: traced back to the file and node, never documented before a person's review
                    EXPECT_EQ(s.source.figma_file_url.rfind("https://www.figma.com/design/", 0), 0u) << id;
                    EXPECT_FALSE(s.source.figma_node.empty() || s.source.generation_prompt.empty()) << id;
                    EXPECT_NE(s.historical, heraldry::HistoricalStatus::DocumentedReconstruction) << id;
                } else {
                    EXPECT_EQ(s.source.generation_model.rfind("nessuno", 0), 0u) << id << ": no image model was used";
                }
            }
        }
    EXPECT_GE(historical, 6) << "the archive cutout and the armorials and objects reproduced on Commons";
    EXPECT_GE(project, 2);
    {
        Sample s = sample("design_unknown");
        s.symbol()["design_type"] = "ancient_original";
        s.write();
        EXPECT_TRUE(has(s.check(), "heraldry.design_type"));
    }
    {
        Sample s = sample("ai_as_history");
        s.symbol()["design_type"] = "ai_original";  // the sample's symbol is a documented reconstruction
        s.write();
        EXPECT_TRUE(has(s.check(), "heraldry.design_type")) << "an original design is never a historical symbol";
    }
}

// Phase 2.12.2: emblems and seals (mostly dark lines on a transparent ground) are drawn on a light plate; arms and
// flags are not.
TEST(HeraldrySymbols, EmblemsAndSealsAreDrawnOnALightPlate) {
    const heraldry::Registry r = real_registry();
    const game::CardSymbol mon = game::card_symbol(&r, "ashikaga");
    ASSERT_TRUE(mon.present);
    EXPECT_TRUE(mon.plate) << "the mon of the Ashikaga, black lines";
    const game::CardSymbol seal = game::card_symbol(&r, "moscovia");
    ASSERT_TRUE(seal.present);
    EXPECT_TRUE(seal.plate);
    EXPECT_FALSE(game::card_symbol(&r, "savoia").plate);
    EXPECT_FALSE(game::card_symbol(&r, "genova").plate);
    EXPECT_FALSE(game::card_symbol(&r, "san_marino").plate);
}

// --- Priority 2: the original emblems of AETERNUM (scripts/heraldry/originals.js) -------------------------------------

namespace {

// The sample's symbol turned into an original emblem of the project, declared as such in every field.
void make_original(Sample& s) {
    json& sym = s.symbol();
    sym["design_type"] = "ai_original";
    sym["historical_status"] = "NON_VERIFICATO";
    sym["certainty"] = "low";
    sym["period"] = "emblema originale AETERNUM: nessun periodo storico";
    sym["used_from"] = "";
    sym["used_to"] = "";
    sym["historical_sources"] = json::array();
    sym["source"] = {{"repository", "AETERNUM (emblema originale del progetto)"}, {"found_via", "aeternum_original"},
                     {"author", "AETERNUM"}, {"license", "Opera del progetto"}, {"share_alike", false},
                     {"attribution", "AETERNUM, emblema originale"}, {"design_file", "assets/heraldry/alfa/original.svg"},
                     {"design_rationale", "forma, colore, figura"}, {"generation_tool", "scripts/heraldry/originals.js"},
                     {"generation_model", "nessuno"}, {"license_status", "opera originale del progetto"}};
    s.registry["records"][0]["missing_reason"] = "nessuna immagine d'epoca";
    s.write();
}

}  // namespace

TEST(HeraldryP2, AnOriginalEmblemIsDeclaredAndNeverPassesForHistorical) {
    Sample s = sample("p2_original");
    make_original(s);
    EXPECT_FALSE(has(s.check(), "heraldry.original")) << "a well-declared original";
    EXPECT_FALSE(has(s.check(), "heraldry.provenance")) << "an original needs no page nor downloaded URL";
    s.symbol()["historical_status"] = "RICOSTRUZIONE_DOCUMENTATA";  // an original that claims a documented status
    s.write();
    EXPECT_TRUE(has(s.check(), "heraldry.design_type"));
    EXPECT_TRUE(has(s.check(), "heraldry.original"));
    make_original(s);
    s.symbol()["historical_sources"] = json::array({{{"type", "primary"}, {"citation", "Stemmario"}, {"url", "https://example.org"}}});
    s.write();
    EXPECT_TRUE(has(s.check(), "heraldry.original")) << "an original names no historical source";
    make_original(s);
    s.symbol()["design_type"] = "historical_reconstruction";  // the original's channel with a historical design type
    s.write();
    EXPECT_TRUE(has(s.check(), "heraldry.original"));
}

TEST(HeraldryP2, TheOriginalBannerInsigniaBelongsToOriginalsOnly) {
    Sample s = sample("p2_banner");
    s.symbol()["kind"] = "flag";
    s.symbol()["insignia"] = "original_banner";  // on a historical (Commons) flag
    s.write();
    EXPECT_TRUE(has(s.check(), "heraldry.original"));
    make_original(s);
    s.symbol()["kind"] = "flag";
    s.symbol()["insignia"] = "royal_banner";  // an original banner that claims a historical insignia
    s.write();
    EXPECT_TRUE(has(s.check(), "heraldry.original"));
    s.symbol()["insignia"] = "original_banner";
    s.write();
    EXPECT_FALSE(has(s.check(), "heraldry.original"));
}

TEST(HeraldryP2, AHistoricalSymbolAlwaysComesBeforeAnOriginal) {
    heraldry::Record r;
    heraldry::Symbol original, house;
    original.role = heraldry::Role::State;
    original.design = heraldry::DesignType::AiOriginal;
    original.file = "original.png";
    house.role = heraldry::Role::Dynastic;  // only the house's arms, of the lowest certainty
    house.certainty = heraldry::Certainty::Low;
    house.design = heraldry::DesignType::HistoricalReconstruction;
    house.file = "house.png";
    r.symbols = {original, house};
    ASSERT_NE(heraldry::primary_symbol(r), nullptr);
    EXPECT_EQ(heraldry::primary_symbol(r)->file, "house.png");
    r.symbols = {original};
    EXPECT_EQ(heraldry::primary_symbol(r)->file, "original.png") << "the original when nothing historical is there";
}

TEST(HeraldryP2, EveryNationHasAnEmblemAndTheOriginalsSaySoInTheInterface) {
    const heraldry::Registry reg = real_registry();
    std::set<std::string> original_images;
    int originals = 0;
    for (const world::Nation& n : campaign().nations) {
        const heraldry::Record* r = reg.find(n.entity_id);
        ASSERT_NE(r, nullptr) << n.entity_id;
        const heraldry::Symbol* p = heraldry::primary_symbol(*r);
        ASSERT_NE(p, nullptr) << n.entity_id << ": no emblem at all";
        EXPECT_TRUE(fs::exists(test::source_dir() / p->file)) << p->file;
        if (p->design != heraldry::DesignType::AiOriginal) continue;
        ++originals;
        EXPECT_TRUE(original_images.insert(p->sha256).second) << n.entity_id << ": the same image as another original";
        EXPECT_TRUE(fs::exists(test::source_dir() / p->source.design_file)) << p->source.design_file;
        const game::CardSymbol c = game::card_symbol(&reg, n.entity_id);
        EXPECT_TRUE(c.present);
        EXPECT_NE(c.caption.find("originale AETERNUM"), std::string::npos) << n.entity_id << ": " << c.caption;
        EXPECT_NE(c.status.find("non storico"), std::string::npos) << n.entity_id << ": " << c.status;
        EXPECT_EQ(c.status.find("verificato"), std::string::npos) << n.entity_id << ": no person has approved it";
    }
    EXPECT_EQ(originals, 158);
}

// --- P2-R: the project owner's acceptance of every symbol for use in the game -----------------------------------------

TEST(HeraldryP2R, EverySymbolIsAcceptedForUseAndNoneIsCertifiedHistorically) {
    const heraldry::Registry reg = real_registry();
    int accepted = 0, originals = 0;
    for (const world::Nation& n : campaign().nations) {
        const heraldry::Record* r = reg.find(n.entity_id);
        ASSERT_NE(r, nullptr) << n.entity_id;
        for (const heraldry::Symbol& s : r->symbols) {
            SCOPED_TRACE(s.file);
            EXPECT_TRUE(s.usage.approved);
            EXPECT_EQ(s.usage.authority, "project_owner");
            EXPECT_EQ(s.usage.reviewer, "project_owner") << "no person's name is made up";
            EXPECT_EQ(s.usage.scope, "in_game_use");
            EXPECT_FALSE(s.usage.date.empty());
            // Acceptance for use is not a historical verification: nothing became verified.
            EXPECT_NE(s.status, heraldry::Status::Verified);
            EXPECT_NE(s.historical, heraldry::HistoricalStatus::VerifiedHistorically);
            if (s.source.from_original()) {
                ++originals;
                EXPECT_EQ(s.historical, heraldry::HistoricalStatus::Unverified);
                EXPECT_EQ(s.source.license_status.rfind("pending_owner_decision", 0), 0u) << "the licence is a separate decision";
            }
            accepted += s.usage.approved ? 1 : 0;
        }
        // The interface says "accepted", and for a historical symbol that its history is still to be verified.
        const game::CardSymbol c = game::card_symbol(&reg, n.entity_id);
        const heraldry::Symbol* p = heraldry::primary_symbol(*r);
        ASSERT_NE(p, nullptr);
        EXPECT_NE(c.status.find("accettato"), std::string::npos) << n.entity_id << ": " << c.status;
        if (p->source.from_original()) EXPECT_NE(c.status.find("non storico"), std::string::npos) << n.entity_id;
        else EXPECT_NE(c.status.find("verifica storica da fare"), std::string::npos) << n.entity_id << ": " << c.status;
    }
    EXPECT_EQ(accepted, 328);
    EXPECT_EQ(originals, 158);
}

TEST(HeraldryP2R, AnAcceptanceWithoutScopeDateOrAuthorityIsRefused) {
    Sample s = sample("p2r_usage");
    s.symbol()["usage_approval"] = {{"status", "approved"}, {"authority", "project_owner"}, {"scope", "in_game_use"}, {"reviewer", "project_owner"}, {"date", "2026-12-02"}};
    s.write();
    EXPECT_FALSE(has(s.check(), "heraldry.usage"));
    s.symbol()["usage_approval"]["reviewer"] = "assistant:claude";  // not the owner, not a person
    s.write();
    EXPECT_TRUE(has(s.check(), "heraldry.usage"));
    s.symbol()["usage_approval"]["reviewer"] = "project_owner";
    s.symbol()["usage_approval"]["scope"] = "historical";
    s.write();
    EXPECT_TRUE(has(s.check(), "heraldry.usage"));
}
