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
        if (r->missing()) {
            ++missing;
            EXPECT_EQ(heraldry::historical_status(*r), heraldry::HistoricalStatus::Missing);
            EXPECT_FALSE(r->missing_reason.empty()) << n.entity_id << ": no reason for the missing symbol";
        }
        for (const heraldry::Symbol& s : r->symbols) {
            EXPECT_NE(s.historical, heraldry::HistoricalStatus::Missing) << s.file;
            EXPECT_NE(s.historical, heraldry::HistoricalStatus::VerifiedHistorically) << s.file << ": no person has verified a symbol yet";
        }
    }
    EXPECT_GT(missing, 0u) << "the coverage is not complete and must not look complete";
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
            EXPECT_TRUE(url.rfind("https://", 0) == 0 && url.find(".wikimedia.org/") != std::string::npos) << s.file << ": exact URL of the image";
            EXPECT_FALSE(s.source.attribution.empty()) << s.file;
            EXPECT_EQ(s.source.share_alike, s.source.license.find("SA") != std::string::npos) << s.file;
            EXPECT_FALSE(s.historical_sources.empty()) << s.file;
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
// Commons metadata in the snapshot, with the same original file.
TEST(HeraldrySymbols, PipelineInputsAreUnderVersionControl) {
    const json snap = read_json(test::source_dir() / "data/heraldry/commons_snapshot.json");
    ASSERT_FALSE(snap.is_discarded());
    const heraldry::Registry reg = real_registry();
    std::size_t images = 0;
    for (const auto& [id, r] : reg.records)
        for (const heraldry::Symbol& s : r.symbols) {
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
    EXPECT_NE(md.find("MANCANTE"), std::string::npos);
    // The checked-in inventory is the one these functions write.
    std::ifstream in(test::source_dir() / "data/heraldry/inventory.csv", std::ios::binary);
    const std::string on_disk((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    EXPECT_EQ(on_disk, csv) << "run aeternum_heraldry check --report";
}
