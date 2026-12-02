// Dynamic political borders, the state card and the state names on the map
// (docs/political-map.md): the checks of phases 2.6 and 2.7 on a synthetic
// world, plus integration on the real world_1444 campaign.

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <map>
#include <optional>
#include <set>

#include "game/cartography.hpp"
#include "game/map_query.hpp"
#include "game/political_map.hpp"
#include "game/state_card.hpp"
#include "game/state_labels.hpp"
#include "geo/layer_builder.hpp"
#include "test_support.hpp"
#include "world/campaign.hpp"
#include "world/world_map_io.hpp"

using namespace aeternum;

namespace {

// 3x3 grid of one-degree provinces (a..k), an island held by the same state
// as the grid, an enclave in the middle held by another state, a province in
// two parts (one touching the grid, one an island) and an island nobody holds.
//
//   g h k        AAA AAA AAA
//   d e f        AAA BBB AAA      isola (6,0): AAA     doppia: (3,0) + (8,0): BBB
//   a b c        AAA AAA AAA      nessuno (12,0): no holder
struct World {
    world::WorldMap map;
    game::ProvinceEdges edges;
};

World make_world() {
    World w;
    geo::IssueLog log;
    geo::LayerBuilder land("land_10m", geo::LayerKind::Fill);
    land.add_polygons("land_10m:0", "", "Land", {test::square(0, 0, 4)}, log);
    int island = 1;
    for (const double lon : {6.0, 8.0, 12.0}) {
        land.add_polygons("land_10m:" + std::to_string(island++), "", "Minor island", {test::square(lon, 0, 1)}, log);
    }
    w.map.layers.push_back(land.finish());
    geo::LayerBuilder provinces("provinces", geo::LayerKind::Fill);
    const char* grid[3][3] = {{"a", "b", "c"}, {"d", "e", "f"}, {"g", "h", "k"}};
    std::vector<std::pair<std::string, std::vector<geo::Polygon>>> shapes;
    for (int row = 0; row < 3; ++row) {
        for (int col = 0; col < 3; ++col) shapes.push_back({grid[row][col], {test::square(col, row, 1)}});
    }
    shapes.push_back({"isola", {test::square(6, 0, 1)}});
    shapes.push_back({"doppia", {test::square(3, 0, 1), test::square(8, 0, 1)}});
    shapes.push_back({"nessuno", {test::square(12, 0, 1)}});
    for (const auto& [id, polygons] : shapes) {
        provinces.add_polygons(id, id, "set", polygons, log);
        world::ProvinceRecord r;
        r.id = id;
        r.name = "Provincia " + id;
        r.set_id = "set";
        r.feature = static_cast<std::uint32_t>(w.map.provinces.size());
        const geo::Polygon& first = polygons.front();
        r.label_point = {first.outer[0].lon + 0.5, first.outer[0].lat + 0.5};  // centre of the (first) square
        w.map.provinces.push_back(r);
    }
    w.map.layers.push_back(provinces.finish());
    EXPECT_EQ(log.error_count(), 0u);
    w.edges = game::shared_province_edges(w.map);
    return w;
}

constexpr const char* kCampaign = R"({
  "id": "test", "name": "Test", "status": "draft", "start_date": "1444-01-01",
  "nations": [
    {"tag": "AAA", "name": "Regno di Alfa", "color": "#806040", "government": "monarchia", "type": "kingdom",
     "capital": "a", "capital_name": "Alfopoli", "capital_note": "corte itinerante",
     "head": {"name": "Alfonso", "title": "re", "reign_start": "1430", "reign_end": "1450", "status": "draft", "confidence": "high",
              "sources": ["Wikipedia (en): Alfa"],
              "heir": {"name": "Alfonsino", "title": "principe", "relation": "figlio", "sources": ["Wikipedia (en): Alfa"]}},
     "religions": ["Religione Uno"], "cultures": ["Cultura Uno"], "languages": ["Lingua Uno"],
     "notes": "Regno di prova.", "status": "draft", "confidence": "high", "sources": ["Wikipedia (en): Alfa"]},
    {"tag": "BBB", "name": "Repubblica di Beta", "color": "#406080", "government": "repubblica oligarchica", "type": "republic",
     "overlord": "AAA", "status": "disputed", "confidence": "low", "sources": ["Wikipedia (en): Beta"]}
  ],
  "provinces": {
    "a": {"owner": "AAA", "attribution": "attributed", "confidence": "high"},
    "b": {"owner": "AAA", "attribution": "attributed", "confidence": "high"},
    "c": {"owner": "AAA", "attribution": "attributed", "confidence": "high"},
    "d": {"owner": "AAA", "attribution": "attributed", "confidence": "high"},
    "e": {"owner": "BBB", "attribution": "attributed", "confidence": "medium"},
    "f": {"owner": "AAA", "attribution": "attributed", "confidence": "high"},
    "g": {"owner": "AAA", "attribution": "attributed", "confidence": "high"},
    "h": {"owner": "AAA", "attribution": "attributed", "confidence": "high"},
    "k": {"owner": "AAA", "attribution": "uncertain", "confidence": "low"},
    "isola": {"owner": "AAA", "attribution": "attributed", "confidence": "medium"},
    "doppia": {"owner": "BBB", "attribution": "attributed", "confidence": "medium"},
    "nessuno": {"attribution": "no_polity_identified", "confidence": "low", "peoples": ["Popolo Uno"]}
  },
  "relations": [{"type": "vassal", "a": "BBB", "b": "AAA", "since": "1400", "status": "draft", "confidence": "medium"}]
})";

world::Campaign campaign() {
    geo::IssueLog log;
    auto c = world::parse_campaign(kCampaign, "test", log);
    EXPECT_TRUE(c.has_value());
    EXPECT_EQ(log.error_count(), 0u);
    return *c;
}

std::uint32_t index_of(const world::WorldMap& map, const std::string& id) {
    for (std::uint32_t i = 0; i < map.provinces.size(); ++i) {
        if (map.provinces[i].id == id) return i;
    }
    ADD_FAILURE() << id;
    return 0;
}

// A click at the centre of a province, through the same pick as the game.
game::StateSelection click(const World& w, const world::Campaign& c, double lon, double lat) {
    const game::MapQuery query(w.map);
    return game::select_state(&c, w.map, query.pick({lon, lat}));
}

std::string row_value(const game::StateCard& card, const std::string& label) {
    const game::CardRow* r = game::find_row(card, label);
    return r == nullptr ? std::string("<assente>") : r->value;
}

bool same_card(const game::StateCard& x, const game::StateCard& y) {
    if (x.title != y.title || x.tag != y.tag || x.tabs.size() != y.tabs.size()) return false;
    auto rows_equal = [](const std::vector<game::CardRow>& a, const std::vector<game::CardRow>& b) {
        if (a.size() != b.size()) return false;
        for (std::size_t i = 0; i < a.size(); ++i) {
            if (a[i].label != b[i].label || a[i].value != b[i].value) return false;
        }
        return true;
    };
    if (!rows_equal(x.head.rows, y.head.rows) || !rows_equal(x.facts, y.facts) || !rows_equal(x.fact_notes, y.fact_notes)) return false;
    for (std::size_t t = 0; t < x.tabs.size(); ++t) {
        const auto& a = x.tabs[t].sections;
        const auto& b = y.tabs[t].sections;
        if (a.size() != b.size()) return false;
        for (std::size_t s = 0; s < a.size(); ++s) {
            if (a[s].rows.size() != b[s].rows.size()) return false;
            for (std::size_t r = 0; r < a[s].rows.size(); ++r) {
                if (a[s].rows[r].label != b[s].rows[r].label || a[s].rows[r].value != b[s].rows[r].value) return false;
            }
        }
    }
    return true;
}

}  // namespace

// 1. a click selects the holder of the province
TEST(PoliticalMap, P01_ClickSelectsTheHolder) {
    const World w = make_world();
    const world::Campaign c = campaign();
    const auto a = click(w, c, 0.5, 0.5);
    ASSERT_TRUE(a.province.has_value());
    EXPECT_EQ(w.map.provinces[*a.province].id, "a");
    EXPECT_TRUE(a.open);
    EXPECT_EQ(a.owner, "AAA");
    EXPECT_EQ(click(w, c, 1.5, 1.5).owner, "BBB") << "the enclave belongs to its own holder";
    EXPECT_FALSE(click(w, c, 20.0, 20.0).open) << "outside the provinces nothing is selected";
}

// 2. two provinces of the same state show the same state
TEST(PoliticalMap, P02_SameStateSameCard) {
    const World w = make_world();
    const world::Campaign c = campaign();
    game::PoliticalMap political(w.map, w.edges);
    political.rebuild(&c);
    const auto from_a = game::build_state_card(c, w.map, &political, click(w, c, 0.5, 0.5));
    const auto from_island = game::build_state_card(c, w.map, &political, click(w, c, 6.5, 0.5));
    EXPECT_EQ(from_a.title, "Regno di Alfa");
    EXPECT_TRUE(same_card(from_a, from_island)) << "the card describes the state, not the clicked province";
}

// 3. a province of another state updates the card
TEST(PoliticalMap, P03_OtherStateUpdatesTheCard) {
    const World w = make_world();
    const world::Campaign c = campaign();
    const auto alfa = game::build_state_card(c, w.map, nullptr, click(w, c, 0.5, 0.5));
    const auto beta = game::build_state_card(c, w.map, nullptr, click(w, c, 1.5, 1.5));
    EXPECT_EQ(beta.tag, "BBB");
    EXPECT_EQ(beta.title, "Repubblica di Beta");
    EXPECT_FALSE(same_card(alfa, beta));
    EXPECT_EQ(beta.color, (std::array<std::uint8_t, 3>{0x40, 0x60, 0x80})) << "the card's symbol is the state's political colour";
}

// 4. a province without holder causes no error
TEST(PoliticalMap, P04_ProvinceWithoutHolder) {
    const World w = make_world();
    const world::Campaign c = campaign();
    const auto s = click(w, c, 12.5, 0.5);
    ASSERT_TRUE(s.open);
    EXPECT_TRUE(s.owner.empty());
    const auto card = game::build_state_card(c, w.map, nullptr, s);
    EXPECT_FALSE(card.is_state);
    EXPECT_EQ(card.title, "Provincia nessuno");
    EXPECT_EQ(card.subtitle, "Nessuno Stato titolare alla data della campagna");
    EXPECT_EQ(row_value(card, "Popoli"), "Popolo Uno");
    world::Campaign empty;  // a campaign that does not even know the province
    EXPECT_FALSE(game::build_state_card(empty, w.map, nullptr, click(w, empty, 12.5, 0.5)).is_state);
}

// 5. missing data are shown as missing, never invented
TEST(PoliticalMap, P05_MissingDataAreNotInvented) {
    const World w = make_world();
    const world::Campaign c = campaign();
    const auto beta = game::build_state_card(c, w.map, nullptr, click(w, c, 1.5, 1.5));
    EXPECT_EQ(row_value(beta, "Nome"), game::kNotDocumented) << "no head of government in the data";
    EXPECT_EQ(row_value(beta, "Capitale"), game::kNotDocumented);
    EXPECT_EQ(row_value(beta, "Erede"), "<assente>") << "a republic has no heir row at all";
    EXPECT_EQ(row_value(beta, "Dinastia"), "<assente>") << "no dynasty field exists: none is shown";
    EXPECT_EQ(row_value(beta, "Religione"), "<assente>");
    const auto alfa = game::build_state_card(c, w.map, nullptr, click(w, c, 0.5, 0.5));
    EXPECT_EQ(row_value(alfa, "Erede"), "Alfonsino") << "a documented heir is shown";
    EXPECT_EQ(row_value(alfa, "Nome"), "Alfonso");
    EXPECT_EQ(row_value(alfa, "In carica"), "1430 – 1450");
    world::Campaign no_heir = c;
    no_heir.nations[0].head.heir_name.clear();
    EXPECT_EQ(row_value(game::build_state_card(no_heir, w.map, nullptr, click(w, no_heir, 0.5, 0.5)), "Erede"), game::kNotDocumented);
    world::Campaign doubtful = c;
    doubtful.nations[0].head.confidence = "low";
    const auto d = game::build_state_card(doubtful, w.map, nullptr, click(w, doubtful, 0.5, 0.5));
    const game::CardRow* name = game::find_row(d, "Nome");
    ASSERT_NE(name, nullptr);
    EXPECT_EQ(name->note, game::kUncertainData) << "a low-confidence ruler is marked as uncertain";
}

// 6. selecting does not change any geometry
TEST(PoliticalMap, P06_SelectionLeavesGeometryAlone) {
    const World w = make_world();
    world::Campaign c = campaign();
    const geo::MapLayer* layer = w.map.layer(world::layer_id::kProvinces);
    ASSERT_NE(layer, nullptr);
    const auto coords = layer->coords;
    const auto rings = layer->rings.size();
    game::PoliticalMap political(w.map, w.edges);
    political.rebuild(&c);
    const auto s = click(w, c, 0.5, 0.5);
    (void)game::build_state_card(c, w.map, &political, s);
    ASSERT_TRUE(political.set_owner(c, "e", "AAA").ok);
    EXPECT_EQ(layer->coords, coords);
    EXPECT_EQ(layer->rings.size(), rings);
}

// 7. a change of holder updates colours and borders, touching only that province
TEST(PoliticalMap, P07_OwnerChangeUpdatesColoursAndBorders) {
    const World w = make_world();
    world::Campaign c = campaign();
    game::PoliticalMap political(w.map, w.edges);
    political.rebuild(&c);
    const std::size_t before = political.border_segments();
    EXPECT_GT(before, 0u);
    const auto colour_before = game::political_color(c, *c.state("e"));
    const auto change = political.set_owner(c, "e", "AAA");
    ASSERT_TRUE(change.ok);
    EXPECT_EQ(change.before, "BBB");
    EXPECT_EQ(change.after, "AAA");
    EXPECT_EQ(c.state("e")->owner, "AAA") << "the campaign the game holds is the one changed";
    EXPECT_NE(game::political_color(c, *c.state("e")), colour_before);
    EXPECT_EQ(game::political_color(c, *c.state("e")), game::political_color(c, *c.state("a")));
    EXPECT_LT(political.border_segments(), before) << "the enclave's borders are gone";
    EXPECT_GT(change.borders_changed, 0u);
    EXPECT_LT(change.segments_rechecked, w.edges.segments.size()) << "only the segments of the province are re-examined";
    // The incremental result is exactly what a full rebuild gives.
    game::PoliticalMap full(w.map, w.edges);
    full.rebuild(&c);
    EXPECT_EQ(full.border_segments(), political.border_segments());
    for (std::uint32_t f = 0; f < w.map.provinces.size(); ++f) EXPECT_EQ(full.owner_of_feature(f), political.owner_of_feature(f));
    // Unknown provinces and nations are refused without touching anything.
    EXPECT_FALSE(political.set_owner(c, "zzz", "AAA").ok);
    EXPECT_FALSE(political.set_owner(c, "a", "ZZZ").ok);
    EXPECT_EQ(c.state("a")->owner, "AAA");
    // Removing a holder makes a border towards the neighbours (no holder is a side of its own).
    const std::size_t with_e = political.border_segments();
    ASSERT_TRUE(political.set_owner(c, "e", "").ok);
    EXPECT_GT(political.border_segments(), with_e);
    EXPECT_EQ(c.state("e")->attribution, "unresolved") << "no attribution is invented for the emptied province";
}

// 8. the card follows its province when the holder changes
TEST(PoliticalMap, P08_CardFollowsTheChangedProvince) {
    const World w = make_world();
    world::Campaign c = campaign();
    game::PoliticalMap political(w.map, w.edges);
    political.rebuild(&c);
    game::StateSelection s = click(w, c, 1.5, 1.5);
    s.tab = 2;
    EXPECT_EQ(s.owner, "BBB");
    ASSERT_TRUE(political.set_owner(c, "e", "AAA").ok);
    EXPECT_TRUE(game::refresh_selection(s, c, w.map));
    EXPECT_EQ(s.owner, "AAA");
    EXPECT_EQ(s.tab, 0) << "another state opens on its overview";
    EXPECT_EQ(game::build_state_card(c, w.map, &political, s).title, "Regno di Alfa");
    EXPECT_FALSE(game::refresh_selection(s, c, w.map)) << "nothing changed the second time";
    game::StateSelection other = click(w, c, 0.5, 0.5);
    ASSERT_TRUE(political.set_owner(c, "k", "BBB").ok);
    EXPECT_FALSE(game::refresh_selection(other, c, w.map)) << "a change elsewhere leaves the shown state alone";
}

// 9. enclaves, islands, multipart provinces and discontinuous territory
TEST(PoliticalMap, P09_EnclavesIslandsAndDiscontinuousTerritory) {
    const World w = make_world();
    const world::Campaign c = campaign();
    game::PoliticalMap political(w.map, w.edges);
    political.rebuild(&c);
    const auto alfa = political.parts_of("AAA");
    ASSERT_EQ(alfa.size(), 2u) << "grid ring + island";
    EXPECT_EQ(alfa[0].size(), 8u) << "the ring around the enclave is one piece";
    EXPECT_EQ(alfa[1], (std::vector<std::uint32_t>{index_of(w.map, "isola")}));
    const auto beta = political.parts_of("BBB");
    EXPECT_EQ(beta.size(), 2u) << "the enclave and the two-part province are not contiguous";
    EXPECT_EQ(political.features_of("BBB").size(), 2u) << "a province in two parts is one feature";
    // The enclave is fully bordered: its four sides are international borders.
    const auto outline = political.outline_of("BBB");
    auto on_segment = [&](geo::LonLat a, geo::LonLat b) {
        for (std::size_t i = 0; i + 1 < outline.size(); i += 2) {
            if ((outline[i] == a && outline[i + 1] == b) || (outline[i] == b && outline[i + 1] == a)) return true;
        }
        return false;
    };
    EXPECT_TRUE(on_segment({1, 1}, {2, 1}) && on_segment({2, 1}, {2, 2}) && on_segment({2, 2}, {1, 2}) && on_segment({1, 2}, {1, 1}));
    EXPECT_TRUE(on_segment({3, 0}, {3, 1})) << "the two-part province borders the grid where it touches it";
    // An island nobody holds has no neighbours, hence no political border.
    for (const auto& s : w.edges.segments) EXPECT_NE(s.left, index_of(w.map, "nessuno"));
    const auto card = game::build_state_card(c, w.map, &political, click(w, c, 0.5, 0.5));
    EXPECT_EQ(row_value(card, "Territorio discontinuo"), "2 parti non contigue");
    EXPECT_EQ(row_value(card, "Province"), "9");
}

// 10. the card reads the campaign, not a copy
TEST(PoliticalMap, P10_CardReadsTheCampaignModel) {
    const World w = make_world();
    world::Campaign c = campaign();
    const auto s = click(w, c, 0.5, 0.5);
    const auto first = game::build_state_card(c, w.map, nullptr, s);
    EXPECT_EQ(row_value(first, "Capitale"), c.nation("AAA")->capital_name);
    EXPECT_EQ(row_value(first, "Forma di governo"), c.nation("AAA")->government);
    EXPECT_EQ(row_value(first, "Sede del potere"), c.nation("AAA")->capital_note);
    EXPECT_EQ(row_value(first, "Signore di"), "Repubblica di Beta") << "relations come from the campaign";
    // Change the model: the next card shows the change, nothing cached it.
    c.nations[0].head.name = "Alfonso II";
    c.nations[0].capital_name = "Nuova Alfopoli";
    const auto second = game::build_state_card(c, w.map, nullptr, s);
    EXPECT_EQ(row_value(second, "Nome"), "Alfonso II");
    EXPECT_EQ(row_value(second, "Capitale"), "Nuova Alfopoli");
}

// --- integration on the real campaign the game loads -----------------------------------------

TEST(PoliticalMapRealData, WorldCampaignStatesAndBorders) {
    std::string error;
    const auto map = world::read_world_map(test::source_dir() / "data/geo/build/world.aegeo", error);
    if (!map) GTEST_SKIP() << "real data not imported: " << error;
    geo::IssueLog log;
    auto c = world::load_campaign(test::source_dir() / "data/campaigns/world_1444/campaign.json", log);
    ASSERT_TRUE(c.has_value());
    const auto edges = game::shared_province_edges(*map);
    game::PoliticalMap political(*map, edges);
    political.rebuild(&*c);
    EXPECT_GT(political.border_segments(), 1000u);
    const game::MapQuery query(*map);
    // Venice: a documented doge, a republic (no heir row), a capital of its time.
    const auto venice = game::select_state(&*c, *map, query.pick({11.95, 45.6}));
    ASSERT_TRUE(venice.open);
    const world::Nation* ven = c->nation(venice.owner);
    ASSERT_NE(ven, nullptr);
    EXPECT_EQ(ven->entity_id, "venezia");
    const auto card = game::build_state_card(*c, *map, &political, venice);
    EXPECT_EQ(card.title, "Repubblica di Venezia");
    EXPECT_EQ(row_value(card, "Nome"), "Francesco Foscari");
    EXPECT_EQ(row_value(card, "Titolo"), "doge");
    EXPECT_EQ(row_value(card, "Erede"), "<assente>");
    EXPECT_EQ(row_value(card, "Capitale"), "Venezia");
    EXPECT_NE(row_value(card, "Territorio discontinuo").find("parti non contigue"), std::string::npos)
        << "Terraferma, Dalmazia, Albania veneta and Crete are not contiguous";
    // France: a kingdom whose heir is not in the dataset is shown as undocumented.
    const auto france = game::build_state_card(*c, *map, &political, game::select_state(&*c, *map, query.pick({2.35, 48.85})));
    EXPECT_EQ(france.title, "Regno di Francia");
    EXPECT_EQ(row_value(france, "Erede"), game::kNotDocumented);
    // A province without holder.
    const auto ohio = game::build_state_card(*c, *map, &political, game::select_state(&*c, *map, query.pick({-82.9, 40.3})));
    EXPECT_FALSE(ohio.is_state);
    // A change of holder at runtime: Padova to Milan, then back.
    const std::size_t before = political.border_segments();
    const std::string milan = c->provinces.at("milano").owner;
    ASSERT_TRUE(political.set_owner(*c, "padova", milan).ok);
    EXPECT_NE(political.border_segments(), before);
    ASSERT_TRUE(political.set_owner(*c, "padova", ven->tag).ok);
    EXPECT_EQ(political.border_segments(), before);
}

// --- state names on the map (phase 2.7) ---------------------------------------------------

namespace {

// Glyph-free metrics for tests: every character is 0.6 em wide.
const game::MeasureText kFakeMeasure = [](const std::string& text, float size) {
    return 0.6f * size * static_cast<float>(text.size());
};

std::vector<game::StateLabelAnchor> anchors_of(const std::vector<game::StateLabelAnchor>& all, const std::string& tag) {
    std::vector<game::StateLabelAnchor> out;
    for (const auto& a : all) {
        if (a.tag == tag) out.push_back(a);
    }
    return out;
}

}  // namespace

TEST(StateLabels, OneLabelPerStateInsideItsTerritory) {
    const World w = make_world();
    const world::Campaign c = campaign();
    game::PoliticalMap political(w.map, w.edges);
    political.rebuild(&c);
    const game::MapQuery query(w.map);
    const auto all = game::state_label_anchors(c, w.map, political, query);
    ASSERT_EQ(anchors_of(all, "AAA").size(), 1u) << "the small island gets no second label";
    ASSERT_EQ(anchors_of(all, "BBB").size(), 1u);
    for (const auto& a : all) {
        EXPECT_EQ(a.text, c.nation(a.tag)->name) << "the name comes from the campaign";
        const auto hit = query.pick(a.at);
        ASSERT_TRUE(hit.province.has_value()) << a.tag;
        EXPECT_EQ(c.state(w.map.provinces[*hit.province].id)->owner, a.tag) << "the anchor lies inside the territory";
    }
    // The ring of Alfa has its centre in the Beta enclave: the anchor moved into Alfa.
    const auto alfa = anchors_of(all, "AAA").front();
    EXPECT_FALSE(alfa.at.lon > 1 && alfa.at.lon < 2 && alfa.at.lat > 1 && alfa.at.lat < 2);
    EXPECT_TRUE(anchors_of(all, "ZZZ").empty());
}

TEST(StateLabels, LargeDetachedPartsGetASecondLabelOnly) {
    World w = make_world();
    for (auto& p : w.map.provinces) p.area_km2 = p.id == "isola" ? 400000.0 : 100000.0;
    const world::Campaign c = campaign();
    game::PoliticalMap political(w.map, w.edges);
    political.rebuild(&c);
    const auto alfa = anchors_of(game::state_label_anchors(c, w.map, political, game::MapQuery(w.map)), "AAA");
    ASSERT_EQ(alfa.size(), 2u) << "an island at least a third of the mainland is labelled too";
    EXPECT_TRUE(alfa[0].primary);
    EXPECT_FALSE(alfa[1].primary);
    EXPECT_NEAR(alfa[1].at.lon, 6.5, 0.6);
}

TEST(StateLabels, SizeFollowsTheZoomSmoothlyAndSmallStatesWait) {
    game::StateLabelAnchor a;
    a.tag = "AAA";
    a.text = "Regno di Alfa";
    a.width_deg = 6;
    a.height_deg = 3;
    a.area_km2 = 150000;
    EXPECT_FALSE(game::layout_state_label(a, 1.0, kFakeMeasure).visible) << "panoramic zoom: too small to read";
    float last = 0;
    bool seen = false;
    for (double ppd = 1.0; ppd < 200.0; ppd *= 1.02) {
        const auto l = game::layout_state_label(a, ppd, kFakeMeasure);
        if (!l.visible) {
            EXPECT_FALSE(seen) << "once visible it stays visible when zooming in";
            continue;
        }
        EXPECT_GE(l.size, game::kStateLabelMin);
        EXPECT_LE(l.size, game::kStateLabelMax);
        if (seen) EXPECT_LE(l.size, last * 1.25f) << "no jump between close zoom levels";
        EXPECT_GE(l.size, last) << "never shrinks when zooming in";
        last = l.size;
        seen = true;
    }
    EXPECT_TRUE(seen);
    EXPECT_EQ(last, game::kStateLabelMax) << "close zoom reaches the largest size, not more";
}

TEST(StateLabels, LongNamesWrapInsteadOfBeingCut) {
    game::StateLabelAnchor a;
    a.text = "Confederazione Qara Qoyunlu";
    a.width_deg = 8;
    a.height_deg = 8;
    a.area_km2 = 500000;
    const auto l = game::layout_state_label(a, 30.0, kFakeMeasure);
    ASSERT_TRUE(l.visible);
    ASSERT_EQ(l.lines.size(), 2u) << "a square territory takes the long name on two lines";
    EXPECT_EQ(l.lines[0] + " " + l.lines[1], game::to_upper(a.text)) << "nothing is cut";
    a.height_deg = 1.5;
    a.width_deg = 30;
    const auto flat = game::layout_state_label(a, 30.0, kFakeMeasure);
    ASSERT_TRUE(flat.visible);
    EXPECT_EQ(flat.lines.size(), 1u) << "a long, flat territory keeps one line";
    EXPECT_EQ(game::map_label_text("Confederazione elvetica (otto cantoni)"), "Confederazione elvetica");
    EXPECT_EQ(game::map_label_text("Regno di Francia"), "Regno di Francia");
}

TEST(StateLabels, FollowNamesAndHoldersOfTheCampaign) {
    const World w = make_world();
    world::Campaign c = campaign();
    game::PoliticalMap political(w.map, w.edges);
    political.rebuild(&c);
    const game::MapQuery query(w.map);
    ASSERT_TRUE(political.set_owner(c, "e", "AAA").ok);
    ASSERT_TRUE(political.set_owner(c, "doppia", "AAA").ok);
    const auto all = game::state_label_anchors(c, w.map, political, query);
    EXPECT_TRUE(anchors_of(all, "BBB").empty()) << "a state with no province has no label";
    c.nations[0].name = "Impero di Alfa";
    const auto renamed = game::state_label_anchors(c, w.map, political, query);
    ASSERT_EQ(anchors_of(renamed, "AAA").size(), 1u);
    EXPECT_EQ(anchors_of(renamed, "AAA").front().text, "Impero di Alfa");
}

TEST(StateLabelsRealData, EveryLabelInsideItsStateAndCheapPerFrame) {
    std::string error;
    const auto map = world::read_world_map(test::source_dir() / "data/geo/build/world.aegeo", error);
    if (!map) GTEST_SKIP() << "real data not imported: " << error;
    geo::IssueLog log;
    const auto c = world::load_campaign(test::source_dir() / "data/campaigns/world_1444/campaign.json", log);
    ASSERT_TRUE(c.has_value());
    const auto edges = game::shared_province_edges(*map);
    game::PoliticalMap political(*map, edges);
    political.rebuild(&*c);
    const game::MapQuery query(*map);
    const auto start = std::chrono::steady_clock::now();
    const auto anchors = game::state_label_anchors(*c, *map, political, query);
    const double build_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    std::set<std::string> holders;
    for (const auto& [id, s] : c->provinces) {
        if (!s.owner.empty()) holders.insert(s.owner);
    }
    std::map<std::string, int> per_state;
    for (const auto& a : anchors) {
        ++per_state[a.tag];
        const auto hit = query.pick(a.at);
        ASSERT_TRUE(hit.province.has_value()) << a.tag << " " << a.text;
        EXPECT_EQ(c->state(map->provinces[*hit.province].id)->owner, a.tag) << a.text << " is labelled outside its territory";
    }
    EXPECT_EQ(per_state.size(), holders.size()) << "every state holding land has a name on the map";
    for (const auto& [tag, n] : per_state) EXPECT_LE(n, 3) << tag;
    // Per frame only the layout runs: all states at five zoom levels.
    const auto t0 = std::chrono::steady_clock::now();
    std::size_t visible = 0;
    for (const double ppd : {3.0, 8.0, 16.0, 40.0, 100.0}) {
        for (const auto& a : anchors) visible += game::layout_state_label(a, ppd, kFakeMeasure).visible ? 1u : 0u;
    }
    const double layout_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / 5.0;
    EXPECT_GT(visible, 0u);
    EXPECT_LT(layout_ms, 8.0) << "layout of every state label per frame";
    std::printf("state labels: %zu anchors built in %.1f ms; layout %.2f ms per frame\n", anchors.size(), build_ms, layout_ms);
}
