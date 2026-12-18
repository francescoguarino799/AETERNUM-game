// Heraldic symbols (docs/heraldry.md): the twelve checks of phase 2.8, on small
// synthetic registries and on the real data/heraldry/heraldry.json.

#include <gtest/gtest.h>

#include <chrono>
#include <fstream>
#include <set>

#include <nlohmann/json.hpp>

#include "game/emblems.hpp"
#include "game/map_query.hpp"
#include "game/political_map.hpp"
#include "game/state_card.hpp"
#include "game/state_labels.hpp"
#include "heraldry/heraldry.hpp"
#include "test_support.hpp"
#include "world/campaign.hpp"
#include "world/world_map_io.hpp"

using namespace aeternum;
namespace fs = std::filesystem;

namespace {

std::optional<heraldry::Registry> real_registry() {
    geo::IssueLog log;
    auto r = heraldry::load_registry(test::source_dir() / "data/heraldry/heraldry.json", log);
    EXPECT_EQ(log.error_count(), 0u);
    return r;
}

std::vector<std::string> campaign_entities() {
    geo::IssueLog log;
    auto c = world::load_campaign(test::source_dir() / "data/campaigns/world_1444/campaign.json", log);
    std::vector<std::string> out;
    if (c)
        for (const world::Nation& n : c->nations) out.push_back(n.entity_id);
    return out;
}

// Every entity of the historical dataset (some are not nations of the campaign).
std::vector<std::string> dataset_entities() {
    std::ifstream in(test::source_dir() / "data/history/1444/entities.json");
    const auto j = nlohmann::json::parse(in, nullptr, false);
    std::vector<std::string> out;
    if (!j.is_discarded())
        for (const auto& e : j["entities"]) out.push_back(e.value("id", std::string{}));
    return out;
}

// One record with one symbol whose file is `file` (relative to the root).
std::string one_record(const std::string& entity, const std::string& file, const std::string& sha, int w, int h,
                       const std::string& license = "CC0", const std::string& status = "candidate",
                       const std::string& reviewer = "assistant:claude") {
    return R"({"start_date": "1444-01-01", "records": [{"entity": ")" + entity + R"(", "name": "Test", "symbols": [{
        "kind": "coat_of_arms", "role": "state", "status": ")" + status + R"(", "certainty": "medium",
        "file": ")" + file + R"(", "width": )" + std::to_string(w) + R"(, "height": )" + std::to_string(h) + R"(,
        "sha256": ")" + sha + R"(", "period": "XV secolo", "reviewed_by": ")" + reviewer + R"(",
        "source": {"article": "Test", "commons_title": "File:Test.svg", "description_url": "https://commons.wikimedia.org/wiki/File:Test.svg",
                   "author": "Someone", "license": ")" + license + R"("}}]}]})";
}

// A real asset copied into a scratch root, so the synthetic registries point at a decodable PNG.
struct Scratch {
    fs::path root;
    std::string file = "assets/heraldry/alfa/coat_of_arms.png";
    std::string sha;
    int width = 0, height = 0;
};
Scratch scratch(const std::string& name) {
    Scratch s;
    s.root = test::temp_dir("heraldry_" + name);
    auto reg = real_registry();
    const heraldry::Record* savoy = reg ? reg->find("savoia") : nullptr;
    const heraldry::Symbol* sym = savoy ? heraldry::primary_symbol(*savoy) : nullptr;
    if (!sym) return s;
    fs::create_directories(s.root / "assets/heraldry/alfa");
    fs::copy_file(test::source_dir() / sym->file, s.root / s.file, fs::copy_options::overwrite_existing);
    s.sha = sym->sha256;
    s.width = sym->width;
    s.height = sym->height;
    return s;
}

}  // namespace

// 1. inventory: every nation of the scenario has a record, and the real registry passes the check
TEST(Heraldry, H01_InventoryCoversEveryNation) {
    auto reg = real_registry();
    ASSERT_TRUE(reg.has_value());
    const auto nations = campaign_entities();
    ASSERT_EQ(nations.size(), 300u);
    heraldry::CheckOptions options;
    options.root = test::source_dir();
    options.entities = nations;
    options.known = dataset_entities();
    geo::IssueLog log;
    const heraldry::Coverage c = heraldry::check_registry(*reg, options, log);
    for (const geo::Issue& i : log.items())
        if (i.severity == geo::Severity::Error) ADD_FAILURE() << i.code << " " << i.message;
    EXPECT_EQ(c.entities, 300u);
    EXPECT_EQ(c.with_symbol + c.missing, 300u);
    EXPECT_EQ(c.verified, 0u) << "nothing is verified until a person reviews it";
    // A nation without record is an error.
    options.entities.push_back("stato_inesistente");
    geo::IssueLog missing;
    (void)heraldry::check_registry(*reg, options, missing);
    EXPECT_EQ(missing.count("heraldry.missing_nation"), 1u);
}

// 2. association: records by stable id, files in the entity's folder, unknown ids and duplicates rejected
TEST(Heraldry, H02_SymbolsBelongToTheirEntity) {
    auto reg = real_registry();
    ASSERT_TRUE(reg.has_value());
    for (const auto& [id, rec] : reg->records) {
        EXPECT_EQ(rec.entity, id);
        for (const heraldry::Symbol& s : rec.symbols) EXPECT_EQ(s.file.rfind("assets/heraldry/" + id + "/", 0), 0u) << s.file;
    }
    const Scratch s = scratch("assoc");
    ASSERT_FALSE(s.sha.empty());
    geo::IssueLog log;
    auto wrong = heraldry::parse_registry(one_record("beta", s.file, s.sha, s.width, s.height), "test", log);
    ASSERT_TRUE(wrong.has_value());
    heraldry::CheckOptions options;
    options.root = s.root;
    options.entities = {"beta"};
    (void)heraldry::check_registry(*wrong, options, log);
    EXPECT_EQ(log.count("heraldry.association"), 1u) << "beta's record points at alfa's folder";
    // An image that no record names is reported.
    fs::copy_file(s.root / s.file, s.root / "assets/heraldry/alfa/stray.png", fs::copy_options::overwrite_existing);
    geo::IssueLog stray;
    (void)heraldry::check_registry(*wrong, options, stray);
    EXPECT_EQ(stray.count("heraldry.orphan_file"), 1u);
    geo::IssueLog unknown;
    options.entities = {"gamma"};
    (void)heraldry::check_registry(*wrong, options, unknown);
    EXPECT_EQ(unknown.count("heraldry.unknown_entity"), 1u);
    geo::IssueLog dup;
    (void)heraldry::parse_registry(R"({"records": [{"entity": "alfa"}, {"entity": "alfa"}]})", "test", dup);
    EXPECT_EQ(dup.count("heraldry.duplicate_record"), 1u);
}

// 3. images load: every primary symbol decodes to the size the registry records
TEST(Heraldry, H03_ImagesDecode) {
    auto reg = real_registry();
    ASSERT_TRUE(reg.has_value());
    std::size_t decoded = 0;
    for (const auto& [id, rec] : reg->records) {
        const heraldry::Symbol* s = heraldry::primary_symbol(rec);
        if (!s) continue;
        std::string error;
        const auto img = heraldry::decode_image(test::source_dir() / s->file, error);
        ASSERT_TRUE(img.has_value()) << error;
        EXPECT_EQ(img->width, s->width);
        EXPECT_EQ(img->height, s->height);
        EXPECT_EQ(img->rgba.size(), static_cast<std::size_t>(img->width) * static_cast<std::size_t>(img->height) * 4u);
        ++decoded;
    }
    EXPECT_GT(decoded, 0u);
}

// 4. the card shows the symbol of the selected state and its provenance
TEST(Heraldry, H04_CardShowsTheSymbol) {
    auto reg = real_registry();
    ASSERT_TRUE(reg.has_value());
    const game::CardSymbol savoy = game::card_symbol(&*reg, "savoia");
    EXPECT_TRUE(savoy.present);
    EXPECT_EQ(savoy.file.rfind("assets/heraldry/savoia/", 0), 0u);
    EXPECT_EQ(savoy.caption, "Stemma dello Stato");
    game::StateCard card;
    card.is_state = true;
    card.entity = "savoia";
    game::add_symbol_section(card, &*reg);
    ASSERT_FALSE(card.tabs.empty());
    EXPECT_EQ(card.tabs.back().title, "Simbolo");
    const game::CardRow* licence = game::find_row(card, "Licenza");
    ASSERT_NE(licence, nullptr);
    EXPECT_FALSE(licence->value.empty());
    ASSERT_NE(game::find_row(card, "Fonte"), nullptr);
    EXPECT_NE(game::find_row(card, "Fonte")->value.find("File:"), std::string::npos);
}

// 5. selecting another state changes the symbol (real world and campaign)
TEST(Heraldry, H05_SelectionUpdatesTheSymbol) {
    std::string error;
    const auto map = world::read_world_map(test::source_dir() / "data/geo/build/world.aegeo", error);
    if (!map) GTEST_SKIP() << "real data not imported: " << error;
    geo::IssueLog log;
    auto c = world::load_campaign(test::source_dir() / "data/campaigns/world_1444/campaign.json", log);
    ASSERT_TRUE(c.has_value());
    auto reg = real_registry();
    ASSERT_TRUE(reg.has_value());
    const game::MapQuery query(*map);
    auto symbol_at = [&](double lon, double lat) {
        const auto card = game::build_state_card(*c, *map, nullptr, game::select_state(&*c, *map, query.pick({lon, lat})));
        return game::card_symbol(&*reg, card.entity);
    };
    const auto venice = symbol_at(11.95, 45.6);
    const auto florence = symbol_at(11.25, 43.77);
    EXPECT_TRUE(venice.present);
    EXPECT_TRUE(florence.present);
    EXPECT_NE(venice.file, florence.file);
    EXPECT_EQ(venice.file.rfind("assets/heraldry/venezia/", 0), 0u);
    EXPECT_EQ(florence.file.rfind("assets/heraldry/firenze/", 0), 0u);
}

// 6. proportions are kept: flags stay wide, arms stay tall
TEST(Heraldry, H06_AspectRatioIsKept) {
    const heraldry::Fit flag = heraldry::fit_image(500, 250, 76, 76);
    EXPECT_FLOAT_EQ(flag.width, 76.0f);
    EXPECT_FLOAT_EQ(flag.height, 38.0f);
    const heraldry::Fit arms = heraldry::fit_image(250, 352, 76, 76);
    EXPECT_FLOAT_EQ(arms.height, 76.0f);
    EXPECT_NEAR(arms.width / arms.height, 250.0f / 352.0f, 1e-4);
    const heraldry::Fit none = heraldry::fit_image(0, 10, 76, 76);
    EXPECT_EQ(none.width, 0.0f);
}

// 7. map emblems follow the zoom: none at small sizes, bounded at large ones, the selected state first
TEST(Heraldry, H07_MapEmblemsRespectZoomLimits) {
    EXPECT_EQ(game::map_emblem_height(game::kStateLabelMin, false), 0.0f);
    EXPECT_EQ(game::map_emblem_height(game::kEmblemMinLabel - 0.1f, false), 0.0f);
    EXPECT_GT(game::map_emblem_height(game::kEmblemMinLabel, false), 0.0f);
    EXPECT_GT(game::map_emblem_height(game::kStateLabelMin, true), 0.0f) << "the selected state shows its emblem with its name";
    EXPECT_EQ(game::map_emblem_height(game::kStateLabelMin - 1.0f, true), 0.0f);
    float last = 0;
    for (float size = game::kEmblemMinLabel; size <= game::kStateLabelMax; size += 0.5f) {
        const float h = game::map_emblem_height(size, false);
        EXPECT_GE(h, last);
        EXPECT_GE(h, game::kEmblemMinHeight);
        EXPECT_LE(h, game::kEmblemMaxHeight);
        last = h;
    }
}

// 8. missing or broken files are reported, never a crash
TEST(Heraldry, H08_MissingAssetsDoNotCrash) {
    const Scratch s = scratch("missing");
    ASSERT_FALSE(s.sha.empty());
    std::string error;
    EXPECT_FALSE(heraldry::decode_image(s.root / "assets/heraldry/alfa/none.png", error).has_value());
    EXPECT_FALSE(error.empty());
    test::write_file(s.root / "assets/heraldry/alfa/broken.png", "not an image");
    error.clear();
    EXPECT_FALSE(heraldry::decode_image(s.root / "assets/heraldry/alfa/broken.png", error).has_value());
    geo::IssueLog log;
    auto reg = heraldry::parse_registry(one_record("alfa", "assets/heraldry/alfa/none.png", s.sha, 1, 1), "test", log);
    ASSERT_TRUE(reg.has_value());
    heraldry::CheckOptions options;
    options.root = s.root;
    options.entities = {"alfa"};
    (void)heraldry::check_registry(*reg, options, log);
    EXPECT_EQ(log.count("heraldry.missing_file"), 1u);
    geo::IssueLog broken;
    auto bad = heraldry::parse_registry(one_record("alfa", "assets/heraldry/alfa/broken.png", "x", 1, 1), "test", broken);
    (void)heraldry::check_registry(*bad, options, broken);
    EXPECT_EQ(broken.count("heraldry.unreadable"), 1u);
    geo::IssueLog garbage;
    EXPECT_FALSE(heraldry::parse_registry("{not json", "test", garbage).has_value());
    EXPECT_TRUE(garbage.has_errors());
    // No registry at all: every state gets the placeholder.
    EXPECT_FALSE(game::card_symbol(nullptr, "savoia").present);
}

// 9. a documented symbol and the provisional placeholder are told apart
TEST(Heraldry, H09_HistoricalAndProvisionalAreDistinct) {
    auto reg = real_registry();
    ASSERT_TRUE(reg.has_value());
    const game::CardSymbol real = game::card_symbol(&*reg, "savoia");
    const game::CardSymbol none = game::card_symbol(&*reg, "stato_inesistente");
    EXPECT_TRUE(real.present);
    // P2-R: accepted for use in the game by the owner, its history still to be verified (never "verificato").
    EXPECT_NE(real.status.find("verifica storica da fare"), std::string::npos) << real.status;
    EXPECT_EQ(real.status.find("verificato"), std::string::npos) << real.status;
    EXPECT_FALSE(none.present);
    EXPECT_EQ(none.caption, "Simbolo non documentato");
    EXPECT_NE(none.status.find("provvisorio"), std::string::npos);
    // Arms of the ruling house are shown as such, never as the state's.
    heraldry::Record house;
    heraldry::Symbol arms;
    arms.role = heraldry::Role::Dynastic;
    arms.kind = heraldry::Kind::CoatOfArms;
    house.symbols.push_back(arms);
    heraldry::Symbol ruler;
    ruler.role = heraldry::Role::Ruler;
    ruler.certainty = heraldry::Certainty::High;
    house.symbols.push_back(ruler);
    ASSERT_NE(heraldry::primary_symbol(house), nullptr);
    EXPECT_EQ(heraldry::primary_symbol(house)->role, heraldry::Role::Dynastic) << "a ruler's personal arms never stand for the state";
    heraldry::Record only_ruler;
    only_ruler.symbols.push_back(ruler);
    EXPECT_EQ(heraldry::primary_symbol(only_ruler), nullptr);
}

// 10. provenance and licences are kept for every image; only people verify
TEST(Heraldry, H10_ProvenanceAndLicences) {
    auto reg = real_registry();
    ASSERT_TRUE(reg.has_value());
    std::size_t images = 0;
    for (const auto& [id, rec] : reg->records) {
        for (const heraldry::Symbol& s : rec.symbols) {
            ++images;
            // Phase 2.12.2: a drawing of the project has no third-party licence; it names its SVG, its choices, the tool,
            // the image model (none) and what is known of its rights, and rests on a source with a page.
            if (s.source.from_project()) {
                EXPECT_TRUE(fs::exists(test::source_dir() / s.source.design_file)) << s.file << ": its SVG source";
                EXPECT_FALSE(s.source.design_rationale.empty() || s.source.generation_tool.empty() || s.source.generation_model.empty() || s.source.license_status.empty()) << s.file;
                EXPECT_NE(s.design, heraldry::DesignType::Historical) << s.file;
                // Priority 2: an original emblem rests on no source at all, and says so; a reconstruction rests on one.
                if (s.source.from_original()) {
                    EXPECT_EQ(s.design, heraldry::DesignType::AiOriginal) << s.file;
                    EXPECT_EQ(s.historical, heraldry::HistoricalStatus::Unverified) << s.file;
                    EXPECT_TRUE(s.historical_sources.empty()) << s.file << ": an original names no historical source";
                    continue;
                }
                bool sourced = false;
                for (const heraldry::HistoricalSource& h : s.historical_sources) sourced = sourced || h.url.rfind("https://", 0) == 0;
                EXPECT_TRUE(sourced) << s.file;
                continue;
            }
            EXPECT_TRUE(heraldry::licence_ok(s.source.license)) << s.file << " " << s.source.license;
            if (s.source.from_archive()) {  // phase 2.12: the archive, the document, the place in it, the rights checked
                EXPECT_FALSE(s.source.institution.empty() || s.source.shelfmark.empty() || s.source.locator.empty() || s.source.rights_note.empty()) << s.file;
                EXPECT_EQ(s.source.description_url.rfind("https://", 0), 0u) << s.file;
                EXPECT_FALSE(s.source.conversion.empty()) << s.file << ": what the project did to the image";
                continue;
            }
            EXPECT_FALSE(s.source.commons_title.empty()) << s.file;
            EXPECT_EQ(s.source.description_url.rfind("https://commons.wikimedia.org/", 0), 0u) << s.file;
            // How it was found: the infobox of the cited article, a Commons search, or a
            // Flags Repository entry (by Wikidata item), named.
            const bool via_flags = s.source.found_via == "flags_repository" && !s.source.flags_repository_id.empty();
            EXPECT_FALSE(s.source.article.empty() && s.source.search_query.empty() && !via_flags) << s.file;
            EXPECT_FALSE(s.period.empty()) << s.file;
            EXPECT_EQ(s.status, heraldry::Status::Candidate) << s.file;
            EXPECT_EQ(s.reviewed_by, "assistant:claude");
        }
        for (const heraldry::Rejection& r : rec.rejected) EXPECT_FALSE(r.reason.empty()) << id << " " << r.file;
    }
    EXPECT_GT(images, 0u);
    EXPECT_TRUE(heraldry::licence_ok("Public domain"));
    EXPECT_TRUE(heraldry::licence_ok("CC BY-SA 4.0"));
    EXPECT_FALSE(heraldry::licence_ok("CC BY-NC-SA 4.0"));
    EXPECT_FALSE(heraldry::licence_ok("CC BY-ND 4.0"));
    EXPECT_FALSE(heraldry::licence_ok(""));
    EXPECT_FALSE(heraldry::licence_ok("Fair use"));
    const Scratch s = scratch("licence");
    ASSERT_FALSE(s.sha.empty());
    heraldry::CheckOptions options;
    options.root = s.root;
    options.entities = {"alfa"};
    geo::IssueLog nc;
    (void)heraldry::check_registry(*heraldry::parse_registry(one_record("alfa", s.file, s.sha, s.width, s.height, "CC BY-NC 4.0"), "t", nc),
                                   options, nc);
    EXPECT_EQ(nc.count("heraldry.license"), 1u);
    geo::IssueLog self;
    (void)heraldry::check_registry(
        *heraldry::parse_registry(one_record("alfa", s.file, s.sha, s.width, s.height, "CC0", "verified", "assistant:claude"), "t", self),
        options, self);
    EXPECT_EQ(self.count("heraldry.verified_by"), 1u);
    geo::IssueLog person;
    (void)heraldry::check_registry(
        *heraldry::parse_registry(one_record("alfa", s.file, s.sha, s.width, s.height, "CC0", "verified", "person:Archivista"), "t", person),
        options, person);
    EXPECT_EQ(person.error_count(), 0u);
    geo::IssueLog tampered;
    (void)heraldry::check_registry(*heraldry::parse_registry(one_record("alfa", s.file, "00", s.width, s.height), "t", tampered), options,
                                   tampered);
    EXPECT_EQ(tampered.count("heraldry.sha256"), 1u);
}

// 11. no slowdown: the per-frame work is a lookup; decoding happens once per image
TEST(Heraldry, H11_LookupsAreCheapAndDecodingIsBounded) {
    auto reg = real_registry();
    ASSERT_TRUE(reg.has_value());
    const auto nations = campaign_entities();
    const auto t0 = std::chrono::steady_clock::now();
    std::size_t present = 0;
    for (int frame = 0; frame < 100; ++frame)
        for (const std::string& id : nations) present += game::card_symbol(&*reg, id).present ? 1u : 0u;
    const double lookup_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    EXPECT_GT(present, 0u);
    // The app caches the symbols by tag; even uncached, 300 lookups must fit well inside a frame.
    EXPECT_LT(lookup_ms / 100.0, 4.0) << "per 300 states";
    const auto t1 = std::chrono::steady_clock::now();
    std::size_t decoded = 0;
    for (const auto& [id, rec] : reg->records) {
        const heraldry::Symbol* s = heraldry::primary_symbol(rec);
        std::string error;
        if (s && heraldry::decode_image(test::source_dir() / s->file, error)) ++decoded;
    }
    const double decode_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t1).count();
    // The app decodes at most 4 images per frame: the average must stay a few milliseconds.
    EXPECT_LT(decode_ms / static_cast<double>(std::max<std::size_t>(decoded, 1)), 8.0);
}

// 12. the registry is the one the tools write: the start date matches the campaign
TEST(Heraldry, H12_RegistryMatchesTheScenario) {
    auto reg = real_registry();
    ASSERT_TRUE(reg.has_value());
    geo::IssueLog log;
    auto c = world::load_campaign(test::source_dir() / "data/campaigns/world_1444/campaign.json", log);
    ASSERT_TRUE(c.has_value());
    EXPECT_EQ(reg->start_date, c->start_date);
    std::set<std::string> kinds;
    for (const auto& [id, rec] : reg->records)
        for (const heraldry::Symbol& s : rec.symbols) kinds.insert(std::string(heraldry::to_string(s.kind)));
    EXPECT_TRUE(kinds.contains("flag"));
    EXPECT_TRUE(kinds.contains("emblem")) << "non-European traditions keep their own kind of symbol";
}

// --- phase 2.10: the review of the symbols already in the game ----------------------------------------------------

TEST(HeraldryReview, EverySymbolShownHasItsFileItsLicenceAndANameToCredit) {
    const auto reg = real_registry();
    ASSERT_TRUE(reg.has_value());
    int shown = 0, symbols = 0, originals = 0;
    std::map<std::string, std::set<std::string>> by_sha;  // image -> entities
    for (const std::string& entity : campaign_entities()) {
        const heraldry::Record* r = reg->find(entity);
        if (r == nullptr) continue;
        const heraldry::Symbol* p = heraldry::primary_symbol(*r);
        if (p != nullptr && p->design != heraldry::DesignType::AiOriginal) ++shown;  // historical symbols; originals below
        for (const heraldry::Symbol& s : r->symbols) {
            if (s.source.from_original()) {
                ++originals;
                continue;
            }
            ++symbols;
            SCOPED_TRACE(entity + " " + s.file);
            EXPECT_TRUE(fs::exists(test::source_dir() / s.file));
            EXPECT_FALSE(s.source.license.empty()) << "a licence for every image";
            EXPECT_FALSE(s.source.commons_title.empty() && !(s.source.from_archive() && !s.source.shelfmark.empty()) && !(s.source.from_project() && !s.source.design_file.empty())) << "its origin";
            // Phase 2.10: a name to credit (the author, or the first uploader of an own work).
            EXPECT_FALSE(s.source.author.empty());
            EXPECT_NE(s.historical, heraldry::HistoricalStatus::VerifiedHistorically) << "only a person verifies; none has yet";
            by_sha[s.sha256].insert(entity);
        }
    }
    // 112 and 140 before the Commons search of phase 2.10, which added 15 states with one symbol each; phase 2.11 added
    // Serbia (the Wernigeroder armorial, converted from GIF) and Vijayanagara (the varaha); phase 2.12 Hungary (the
    // Zurich armorial, cut out of e-codices' own digitisation); phase 2.12.2 nine European states whose arms a page
    // documents (seven Commons drawings, two drawings of the project).
    // Figma studio (phase 2.12.2): Norway, Silesia, Inner Austria drawn with Figma AI from their documented blazons.
    EXPECT_EQ(shown, 142);
    EXPECT_EQ(symbols, 170);
    // Priority 2: every other nation of the campaign has an original emblem of the project, one each.
    EXPECT_EQ(originals, 158);
    EXPECT_EQ(shown + originals, static_cast<int>(campaign_entities().size()));
    // The same image for two states only where the registry says why: the house of Habsburg's lands, the Palaiologoi's
    // appanage. Any other pair is a mapping to look at.
    const std::set<std::set<std::string>> allowed = {{"austria", "austria_anteriore"}, {"bizantino", "morea"}};
    for (const auto& [sha, entities] : by_sha)
        if (entities.size() > 1) EXPECT_TRUE(allowed.contains(entities)) << sha;
}
