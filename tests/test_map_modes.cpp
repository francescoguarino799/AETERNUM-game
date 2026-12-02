// Strategic map phase (docs/cartography.md, docs/miniatures.md): the Natural
// Earth rasters are read as they are (or refused with the reason), the terrain
// shades the map by mode without touching the owners' colours, the thematic maps
// show the simulation's own data and say what is missing, the record of the
// provinces is kept in saves, the map-mode selector stays clear of the other
// controls, and the armies are smaller, fade into standards at the strategic
// zoom, stack without covering each other and stay easy to pick, all without
// changing the simulation.
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <fstream>

#include <nlohmann/json.hpp>

#include "game/hud.hpp"
#include "game/hud_chrome.hpp"
#include "game/miniatures.hpp"
#include "game/thematic.hpp"
#include "geodata/raster.hpp"
#include "render/terrain_style.hpp"
#include "sim/economy.hpp"
#include "sim/military.hpp"
#include "sim/save.hpp"
#include "test_support.hpp"
#include "world/world_map_io.hpp"

using namespace aeternum;
namespace fs = std::filesystem;
namespace gd = aeternum::geodata;

namespace {

// --- a baseline TIFF written by hand ------------------------------------------------------------

struct TiffSpec {
    int width = 4, height = 3, samples = 1;
    bool big_endian = false;
    int compression = 1, bits = 8, rows_per_strip = 1;
};

std::vector<std::uint8_t> make_tiff(const TiffSpec& t, const std::vector<std::uint8_t>& pixels) {
    std::vector<std::uint8_t> b;
    auto put16 = [&](std::uint32_t v) {
        if (t.big_endian) b.insert(b.end(), {static_cast<std::uint8_t>(v >> 8), static_cast<std::uint8_t>(v)});
        else b.insert(b.end(), {static_cast<std::uint8_t>(v), static_cast<std::uint8_t>(v >> 8)});
    };
    auto put32 = [&](std::uint32_t v) {
        if (t.big_endian) b.insert(b.end(), {static_cast<std::uint8_t>(v >> 24), static_cast<std::uint8_t>(v >> 16), static_cast<std::uint8_t>(v >> 8), static_cast<std::uint8_t>(v)});
        else b.insert(b.end(), {static_cast<std::uint8_t>(v), static_cast<std::uint8_t>(v >> 8), static_cast<std::uint8_t>(v >> 16), static_cast<std::uint8_t>(v >> 24)});
    };
    const std::uint32_t row = static_cast<std::uint32_t>(t.width * t.samples);
    const int strips = (t.height + t.rows_per_strip - 1) / t.rows_per_strip;
    b.insert(b.end(), {static_cast<std::uint8_t>(t.big_endian ? 'M' : 'I'), static_cast<std::uint8_t>(t.big_endian ? 'M' : 'I')});
    put16(42);
    put32(0);  // IFD offset, patched below
    const std::uint32_t data_at = static_cast<std::uint32_t>(b.size());
    b.insert(b.end(), pixels.begin(), pixels.end());
    // Arrays: bits per sample, strip offsets and counts.
    const std::uint32_t bits_at = static_cast<std::uint32_t>(b.size());
    for (int s = 0; s < t.samples; ++s) put16(static_cast<std::uint32_t>(t.bits));
    const std::uint32_t offsets_at = static_cast<std::uint32_t>(b.size());
    for (int s = 0; s < strips; ++s) put32(data_at + static_cast<std::uint32_t>(s * t.rows_per_strip) * row);
    const std::uint32_t counts_at = static_cast<std::uint32_t>(b.size());
    for (int s = 0; s < strips; ++s) put32(static_cast<std::uint32_t>(std::min(t.rows_per_strip, t.height - s * t.rows_per_strip)) * row);
    if (b.size() % 2) b.push_back(0);
    const std::uint32_t ifd = static_cast<std::uint32_t>(b.size());
    if (t.big_endian) {
        b[4] = static_cast<std::uint8_t>(ifd >> 24), b[5] = static_cast<std::uint8_t>(ifd >> 16), b[6] = static_cast<std::uint8_t>(ifd >> 8), b[7] = static_cast<std::uint8_t>(ifd);
    } else {
        b[4] = static_cast<std::uint8_t>(ifd), b[5] = static_cast<std::uint8_t>(ifd >> 8), b[6] = static_cast<std::uint8_t>(ifd >> 16), b[7] = static_cast<std::uint8_t>(ifd >> 24);
    }
    struct E {
        std::uint32_t tag, type, count, value;
    };
    const std::vector<E> entries = {
        {256, 3, 1, static_cast<std::uint32_t>(t.width)},
        {257, 3, 1, static_cast<std::uint32_t>(t.height)},
        {258, 3, static_cast<std::uint32_t>(t.samples), t.samples == 1 ? static_cast<std::uint32_t>(t.bits) : bits_at},
        {259, 3, 1, static_cast<std::uint32_t>(t.compression)},
        {262, 3, 1, t.samples == 1 ? 1u : 2u},
        {273, 4, static_cast<std::uint32_t>(strips), strips == 1 ? data_at : offsets_at},
        {277, 3, 1, static_cast<std::uint32_t>(t.samples)},
        {278, 3, 1, static_cast<std::uint32_t>(t.rows_per_strip)},
        {279, 4, static_cast<std::uint32_t>(strips), strips == 1 ? static_cast<std::uint32_t>(t.height) * row : counts_at},
        {284, 3, 1, 1},
    };
    put16(static_cast<std::uint32_t>(entries.size()));
    for (const E& e : entries) {
        put16(e.tag);
        put16(e.type);
        put32(e.count);
        if (e.type == 3 && e.count == 1) {
            put16(e.value);
            put16(0);
        } else {
            put32(e.value);
        }
    }
    put32(0);
    return b;
}

std::vector<std::uint8_t> ramp(std::size_t n) {
    std::vector<std::uint8_t> v(n);
    for (std::size_t i = 0; i < n; ++i) v[i] = static_cast<std::uint8_t>(i * 7 + 3);
    return v;
}

// --- the world and its rules ----------------------------------------------------------------------

sim::EconomyRules economy_rules() {
    geo::IssueLog log;
    auto r = sim::load_economy_rules(test::source_dir() / "data/rules/economy.json", log);
    EXPECT_TRUE(r.has_value());
    return r ? *r : sim::EconomyRules{};
}

game::ThemeRules theme_rules() {
    geo::IssueLog log;
    auto r = game::load_theme_rules(test::source_dir() / "data/rules/map_modes.json", log);
    EXPECT_TRUE(r.has_value()) << (log.items().empty() ? "" : log.items().front().message);
    return r ? *r : game::ThemeRules{};
}

const world::WorldMap& world_map() {
    static const std::optional<world::WorldMap> map = [] {
        std::string error;
        auto m = world::read_world_map(test::source_dir() / "data/geo/build/world.aegeo", error);
        EXPECT_TRUE(m.has_value()) << error;
        return m;
    }();
    return *map;
}

sim::Simulation world_game(const sim::EconomyRules& r, const std::string& player = "VEN") {
    geo::IssueLog log;
    auto c = world::load_campaign(test::source_dir() / "data/campaigns/world_1444/campaign.json", log);
    EXPECT_TRUE(c.has_value());
    sim::Setup setup;
    setup.scenario = "world_1444";
    setup.player = player;
    sim::Simulation s(std::move(*c), setup);
    sim::install_core_rules(s);
    sim::install_economy(s, r, &world_map());
    return s;
}

std::uint32_t province_index(const std::string& id) {
    const world::ProvinceRecord* p = world_map().province(id);
    EXPECT_NE(p, nullptr) << id;
    return p ? static_cast<std::uint32_t>(p - world_map().provinces.data()) : 0;
}

game::Rgba color_of(const game::ThematicMap& m, const std::string& id) { return m.colors.at(world_map().provinces[province_index(id)].feature); }

}  // namespace

// --- rasters ----------------------------------------------------------------------------------

TEST(Terrain, BaselineTiffIsReadInBothByteOrdersAndStrips) {
    for (const bool big : {false, true})
        for (const int samples : {1, 3})
            for (const int rows : {1, 2, 3}) {
                TiffSpec t;
                t.big_endian = big;
                t.samples = samples;
                t.rows_per_strip = rows;
                const auto pixels = ramp(static_cast<std::size_t>(t.width * t.height * samples));
                std::string error;
                const auto r = gd::read_tiff(make_tiff(t, pixels), error);
                ASSERT_TRUE(r.has_value()) << error << " big " << big << " samples " << samples << " rows " << rows;
                EXPECT_EQ(r->width, 4);
                EXPECT_EQ(r->height, 3);
                EXPECT_EQ(r->channels, samples);
                EXPECT_EQ(r->pixels, pixels);
            }
}

TEST(Terrain, DamagedOrUnsupportedTiffIsRefusedWithTheReason) {
    TiffSpec t;
    const auto good = make_tiff(t, ramp(12));
    std::string error;
    EXPECT_FALSE(gd::read_tiff({}, error).has_value());
    EXPECT_FALSE(gd::read_tiff({'n', 'o', 't', ' ', 'a', ' ', 't', 'i', 'f'}, error).has_value());
    EXPECT_NE(error.find("TIFF"), std::string::npos);
    // Truncated: the directory or the strips fall outside the file.
    for (const std::size_t keep : {std::size_t{10}, good.size() / 2, good.size() - 7})
        EXPECT_FALSE(gd::read_tiff(std::vector<std::uint8_t>(good.begin(), good.begin() + static_cast<std::ptrdiff_t>(keep)), error).has_value()) << keep;
    TiffSpec lzw = t;
    lzw.compression = 5;
    EXPECT_FALSE(gd::read_tiff(make_tiff(lzw, ramp(12)), error).has_value());
    EXPECT_NE(error.find("compress"), std::string::npos);
    TiffSpec deep = t;
    deep.bits = 16;
    EXPECT_FALSE(gd::read_tiff(make_tiff(deep, ramp(24)), error).has_value());
    EXPECT_NE(error.find("8 bits"), std::string::npos);
}

TEST(Terrain, DownsampleAveragesAndImageFileRoundTrips) {
    gd::Raster r{4, 2, 1, {0, 10, 20, 30, 40, 50, 60, 70}};
    const gd::Raster half = gd::downsample(r, 2, 1);
    ASSERT_EQ(half.pixels.size(), 2u);
    EXPECT_EQ(half.pixels[0], 25);  // (0 + 10 + 40 + 50) / 4
    EXPECT_EQ(half.pixels[1], 45);
    std::string error;
    const auto back = gd::decode_image(gd::encode_image(r), error);
    ASSERT_TRUE(back.has_value()) << error;
    EXPECT_EQ(back->pixels, r.pixels);
    EXPECT_EQ(back->width, 4);
    auto bytes = gd::encode_image(r);
    bytes.pop_back();
    EXPECT_FALSE(gd::decode_image(bytes, error).has_value());
    EXPECT_NE(error.find("truncated"), std::string::npos);
    EXPECT_FALSE(gd::read_image_file(test::temp_dir("terrain") / "missing.aetimg", error).has_value());
}

TEST(Terrain, WorldFilesAndCoastDistance) {
    // The Natural Earth 1:50m world file: 1/30 degree, first pixel centre at -179.98333, 89.98333.
    const gd::WorldFile ne{1.0 / 30, -1.0 / 30, -179.98333333333333, 89.98333333333333};
    EXPECT_TRUE(gd::covers_the_world(ne, 10800, 5400));
    EXPECT_FALSE(gd::covers_the_world(ne, 10000, 5400));
    EXPECT_FALSE(gd::covers_the_world({1.0 / 30, -1.0 / 30, -170.0, 89.98}, 10800, 5400));
    EXPECT_TRUE(gd::is_water_colour(251, 251, 251));
    EXPECT_FALSE(gd::is_water_colour(233, 219, 202));  // the Sahara of the colour raster
    // A strip of land in column 0: distance grows away from it, and wraps around the date line.
    const int w = 10, h = 3;
    std::vector<std::uint8_t> water(static_cast<std::size_t>(w * h), 1);
    for (int y = 0; y < h; ++y) water[static_cast<std::size_t>(y * w)] = 0;
    const auto d = gd::coast_distance(water, w, h);
    EXPECT_EQ(d[0], 0);
    EXPECT_EQ(d[1], 1);
    EXPECT_EQ(d[4], 4);
    EXPECT_EQ(d[9], 1);  // next to column 0 across the wrap
    EXPECT_EQ(d[5], 5);
}

TEST(Terrain, RealRastersWhenDownloaded) {
    const gd::TerrainSources src = gd::default_terrain_sources(test::source_dir() / "data/geo/raw");
    if (!fs::exists(src.relief) || !fs::exists(src.land_colour) || !fs::exists(src.ocean_bottom))
        GTEST_SKIP() << "Natural Earth rasters not downloaded (scripts/fetch_natural_earth)";
    const auto out = test::temp_dir("terrain_real");
    const gd::TerrainBuild b = gd::build_terrain(src, out, 512);
    ASSERT_TRUE(b.ok) << b.error;
    std::string error;
    const auto land = gd::read_image_file(out / "land.aetimg", error);
    const auto sea = gd::read_image_file(out / "sea.aetimg", error);
    ASSERT_TRUE(land && sea) << error;
    EXPECT_EQ(land->width, 512);
    EXPECT_EQ(land->height, 256);
    auto at = [&](const gd::Raster& r, double lon, double lat, int c) {
        const int x = std::clamp(static_cast<int>((lon + 180) / 360 * r.width), 0, r.width - 1);
        const int y = std::clamp(static_cast<int>((90 - lat) / 180 * r.height), 0, r.height - 1);
        return r.at(x, y, c);
    };
    EXPECT_EQ(at(*sea, -35, 30, 2), 255);  // mid Atlantic: water
    EXPECT_EQ(at(*sea, 10, 24, 2), 0);     // Sahara: land
    EXPECT_GT(at(*sea, -35, 30, 1), 10);   // far from any coast
    EXPECT_LT(at(*land, 88, 32, 3), at(*land, 10, 24, 3) + 40);  // Tibet's relief raster is not flat land
}

TEST(Terrain, ModesShadeTheMapWithoutTouchingThePoliticalColours) {
    using render::MapMode;
    const render::TerrainStyle political = render::terrain_style(MapMode::Political, true);
    const render::TerrainStyle physical = render::terrain_style(MapMode::Physical, true);
    EXPECT_EQ(political.landcover, 0.0f);  // the owners' colours are never mixed with the land raster
    EXPECT_GT(physical.landcover, 0.3f);
    EXPECT_GT(physical.relief, political.relief);
    for (const MapMode m : {MapMode::Economy, MapMode::Religion, MapMode::Evolution}) {
        const render::TerrainStyle t = render::terrain_style(m, true);
        EXPECT_TRUE(render::thematic(m));
        EXPECT_EQ(t.landcover, 0.0f);
        EXPECT_LT(t.relief, political.relief);  // data colours stay readable
        EXPECT_EQ(t.hatch_alpha, 0.0f);
    }
    EXPECT_EQ(render::terrain_style(MapMode::Physical, false).relief, 0.0f);
    EXPECT_FALSE(render::thematic(MapMode::Political));
    // The appended modes keep the numbers of the old ones.
    EXPECT_EQ(static_cast<int>(MapMode::Seas), 5);
    EXPECT_EQ(static_cast<int>(MapMode::Economy), 6);
}

// --- thematic maps --------------------------------------------------------------------------

TEST(MapModes, RulesAreReadAndBrokenOnesRefused) {
    const game::ThemeRules r = theme_rules();
    EXPECT_EQ(r.economy_colors.size(), r.economy_bounds.size() + 1);
    EXPECT_GE(r.religion_colors.size(), 22u);
    const auto dir = test::temp_dir("map_modes");
    std::ifstream in(test::source_dir() / "data/rules/map_modes.json");
    auto j = nlohmann::json::parse(in);
    j["economy"]["colors"][0] = {300, 0, 0};
    std::ofstream(dir / "bad.json") << j.dump();
    geo::IssueLog log;
    EXPECT_FALSE(game::load_theme_rules(dir / "bad.json", log).has_value());
    EXPECT_TRUE(log.has_errors());
    geo::IssueLog missing;
    EXPECT_FALSE(game::load_theme_rules(dir / "none.json", missing).has_value());
}

TEST(MapModes, EconomyShowsTheDevelopmentOfTheSimulation) {
    const sim::EconomyRules er = economy_rules();
    const game::ThemeRules tr = theme_rules();
    sim::Simulation game = world_game(er);
    const sim::GameState& s = game.state();
    const game::ThemeContext ctx{world_map(), &s.campaign, &s, &er};
    const game::ThematicMap m = game::thematic_map(game::Theme::Economy, ctx, tr);
    EXPECT_EQ(m.colors.size(), world_map().layer(world::layer_id::kProvinces)->features.size());
    EXPECT_GT(m.with_data, 1000u);
    EXPECT_GT(m.without_data, 0u);  // provinces without owner in the scenario
    std::size_t counted = 0;
    for (const game::LegendEntry& e : m.legend) counted += e.provinces;
    EXPECT_EQ(counted, m.with_data + m.without_data);
    // Venice: its colour is its development's class; the tooltip says the same number and real income.
    const std::string id = "venezia";
    const int d = s.provinces.at(id).development;
    EXPECT_EQ(color_of(m, id), tr.economy_colors[game::economy_class(tr, d)]);
    const auto rows = game::theme_rows(game::Theme::Economy, ctx, province_index(id));
    ASSERT_GE(rows.size(), 2u);
    EXPECT_EQ(rows[0].value, std::to_string(d));
    EXPECT_NE(rows[1].value.find(sim::format_money(sim::province_income(s, er, id).income())), std::string::npos);
    // Phase 2.4: trade is what the simulation has. This game has no trade network installed: the row says there is
    // no market, never "not simulated" (the project simulates trade) and never an invented one.
    EXPECT_EQ(rows.back().label, "Commercio");
    EXPECT_EQ(rows.back().value, "nessun mercato in questa partita");
    EXPECT_TRUE(rows.back().missing);
    // A province without owner has no data, and says it.
    for (std::uint32_t i = 0; i < world_map().provinces.size(); ++i) {
        const world::ProvinceState* ps = s.campaign.state(world_map().provinces[i].id);
        if (ps && ps->owner.empty()) {
            EXPECT_EQ(m.colors[world_map().provinces[i].feature], tr.no_data);
            EXPECT_TRUE(game::theme_rows(game::Theme::Economy, ctx, i).front().missing);
            break;
        }
    }
    // Without a game running there is no development: everything is "no data".
    const game::ThemeContext scenario_only{world_map(), &s.campaign, nullptr, &er};
    EXPECT_EQ(game::thematic_map(game::Theme::Economy, scenario_only, tr).with_data, 0u);
}

TEST(MapModes, ReligionIsTheCourtsOfTheOwnersAndSaysWhatIsMissing) {
    const sim::EconomyRules er = economy_rules();
    const game::ThemeRules tr = theme_rules();
    sim::Simulation game = world_game(er);
    const sim::GameState& s = game.state();
    const game::ThemeContext ctx{world_map(), &s.campaign, &s, &er};
    const game::ThematicMap m = game::thematic_map(game::Theme::Religion, ctx, tr);
    const world::Nation* ven = s.campaign.nation("VEN");
    ASSERT_NE(ven, nullptr);
    ASSERT_FALSE(ven->religions.empty());
    EXPECT_EQ(color_of(m, "venezia"), game::religion_color(tr, ven->religions.front()));
    // Legend: most provinces first, every religion present with its count.
    ASSERT_GE(m.legend.size(), 5u);
    EXPECT_GE(m.legend[0].provinces, m.legend[1].provinces);
    EXPECT_FALSE(m.notes.empty());
    const auto rows = game::theme_rows(game::Theme::Religion, ctx, province_index("venezia"));
    ASSERT_EQ(rows.size(), 2u);
    EXPECT_EQ(rows[0].value, ven->religions.front());
    EXPECT_TRUE(rows[1].missing);  // the religion of the population is not in the data
    // A religion not in the rules gets a stable colour of its own.
    EXPECT_EQ(game::religion_color(tr, "Culto inventato per il test"), game::religion_color(tr, "Culto inventato per il test"));
    EXPECT_NE(game::religion_color(tr, "Culto inventato per il test"), game::religion_color(tr, "Altro culto del test"));
}

TEST(MapModes, EvolutionFollowsWhatHappensAndTheChartIsBuiltFromIt) {
    const sim::EconomyRules er = economy_rules();
    const game::ThemeRules tr = theme_rules();
    sim::Simulation game = world_game(er);
    sim::GameState& s = game.state();
    const game::ThemeContext ctx{world_map(), &s.campaign, &s, &er};
    EXPECT_EQ(color_of(game::thematic_map(game::Theme::Evolution, ctx, tr), "venezia"), tr.unchanged);
    // Two investments a year apart.
    s.countries["VEN"].treasury = 1'000'000'000;
    const int before = s.provinces.at("venezia").development;
    ASSERT_TRUE(sim::invest_in_province(s, er, "VEN", "venezia").ok);
    s.today += 365;
    ASSERT_TRUE(sim::invest_in_province(s, er, "VEN", "venezia").ok);
    s.today += 30;
    const game::ThematicMap grown = game::thematic_map(game::Theme::Evolution, ctx, tr);
    EXPECT_EQ(color_of(grown, "venezia"), tr.development_colors[1]);  // +2
    const game::ProvinceSeries all = game::development_series(s, s.campaign, "venezia", game::range_start_day(s, game::HistoryRange::Game));
    EXPECT_EQ(all.start, before);
    EXPECT_EQ(all.end, before + 2);
    EXPECT_TRUE(all.recorded);
    EXPECT_EQ(all.points.size(), 6u);  // start, two steps of two points, today
    EXPECT_EQ(all.events.size(), 2u);
    const game::ProvinceSeries year = game::development_series(s, s.campaign, "venezia", game::range_start_day(s, game::HistoryRange::OneYear));
    EXPECT_EQ(year.start, before + 1);  // the first investment is older than a year
    EXPECT_EQ(year.events.size(), 1u);
    // An occupation, then the peace: the colour says it, the record keeps both.
    geo::IssueLog military_log;
    const auto mr = sim::load_military_rules(test::source_dir() / "data/rules/military.json", military_log, &er);
    ASSERT_TRUE(mr.has_value());
    ASSERT_TRUE(sim::declare_war(s, *mr, "MIL", "VEN").ok);
    s.campaign.provinces["padova"].controller = "MIL";
    sim::record_province_change(s, "padova", {s.today, "controller", 0, 0, "", "MIL"});
    EXPECT_EQ(color_of(game::thematic_map(game::Theme::Evolution, ctx, tr), "padova"), tr.occupied);
    ASSERT_TRUE(sim::make_peace(s, "MIL", "VEN").ok);
    EXPECT_TRUE(s.campaign.provinces["padova"].controller.empty());
    EXPECT_EQ(color_of(game::thematic_map(game::Theme::Evolution, ctx, tr), "padova"), tr.control_changed);
    ASSERT_EQ(s.province_history.at("padova").changes.size(), 2u);
    EXPECT_EQ(s.province_history.at("padova").changes.back().to, "");  // the peace's liberation was recorded by make_peace
    // The province panel (phase 2.7): a section with the span and the chart.
    game::CardChart chart;
    const game::CardSection sec = game::evolution_section(s, s.campaign, "venezia", game::HistoryRange::TenYears, chart);
    EXPECT_EQ(sec.title, "Evoluzione dello sviluppo");
    EXPECT_EQ(chart.section, "Evoluzione dello sviluppo");
    EXPECT_GE(chart.points.size(), 2u);
    ASSERT_FALSE(sec.rows.empty());
    EXPECT_NE(sec.rows.front().note.find("10 anni"), std::string::npos);
}

TEST(MapModes, ShowingAMapNeverChangesTheGameOrThePoliticalColours) {
    const sim::EconomyRules er = economy_rules();
    const game::ThemeRules tr = theme_rules();
    sim::Simulation game = world_game(er);
    game.run(60);
    const std::uint64_t before = game.checksum();
    const auto political = game::political_colors(world_map(), &game.state().campaign);
    const game::ThemeContext ctx{world_map(), &game.state().campaign, &game.state(), &er};
    for (const game::Theme t : {game::Theme::Economy, game::Theme::Religion, game::Theme::Evolution, game::Theme::Economy}) {
        const game::ThematicMap m = game::thematic_map(t, ctx, tr);
        for (std::uint32_t i = 0; i < world_map().provinces.size(); i += 97) (void)game::theme_rows(t, ctx, i);
        EXPECT_FALSE(m.legend.empty());
        EXPECT_FALSE(m.title.empty());
    }
    EXPECT_EQ(game.checksum(), before);
    EXPECT_EQ(game::political_colors(world_map(), &game.state().campaign), political);
}

TEST(MapModes, ProvinceHistoryIsSavedAndOlderSavesStartWithout) {
    const sim::EconomyRules er = economy_rules();
    sim::Simulation game = world_game(er);
    sim::GameState& s = game.state();
    s.countries["VEN"].treasury = 1'000'000'000;
    ASSERT_TRUE(sim::invest_in_province(s, er, "VEN", "venezia").ok);
    sim::record_province_change(s, "padova", {s.today, "controller", 0, 0, "", "MIL"});
    const auto dir = test::temp_dir("map_modes_save");
    std::string error;
    ASSERT_TRUE(sim::write_save(game, {}, dir / "h.json", error)) << error;
    std::vector<std::string> warnings;
    auto back = sim::load_save(dir / "h.json", test::source_dir(), error, warnings);
    ASSERT_TRUE(back.has_value()) << error;
    ASSERT_EQ(back->state().province_history.size(), 2u);
    const sim::ProvinceTimeline& t = back->state().province_history.at("venezia");
    EXPECT_EQ(t.initial_development, s.province_history.at("venezia").initial_development);
    ASSERT_EQ(t.changes.size(), 1u);
    EXPECT_EQ(t.changes[0].kind, "development");
    EXPECT_EQ(back->state().province_history.at("padova").changes[0].to, "MIL");
    // Format 6 (before the record): it loads, with an empty history and the conversion said.
    std::ifstream in(dir / "h.json");
    auto root = nlohmann::json::parse(in);
    in.close();
    root["meta"]["format"] = 6;
    root["state"].erase("province_history");
    std::ofstream(dir / "old.json") << root.dump();
    warnings.clear();
    auto old = sim::load_save(dir / "old.json", test::source_dir(), error, warnings);
    ASSERT_TRUE(old.has_value()) << error;
    EXPECT_TRUE(old->state().province_history.empty());
    EXPECT_FALSE(warnings.empty());
    // The record has a limit: the oldest changes go, the initial value stays.
    for (int k = 0; k < static_cast<int>(sim::kProvinceHistoryMax) + 10; ++k) sim::record_province_change(s, "roma", {s.today + k, "development", 5 + k, 6 + k, "", ""});
    EXPECT_EQ(s.province_history.at("roma").changes.size(), sim::kProvinceHistoryMax);
    EXPECT_EQ(s.province_history.at("roma").initial_development, 5);
}

TEST(MapModes, SelectorStandsClearOfTheOtherControls) {
    // Phase 2.9: the selector on the components (game::map_lens_layout), at every size and scale (200% by geometry).
    for (const auto& [w, h] : {std::pair{1280.0f, 720.0f}, std::pair{1366.0f, 768.0f}, std::pair{1600.0f, 900.0f}, std::pair{1920.0f, 1080.0f},
                               std::pair{2560.0f, 1440.0f}, std::pair{3840.0f, 2160.0f}}) {
        for (const float scale : {0.85f, 1.0f, 1.25f, 1.5f, 2.0f}) {
            const float lw = w / scale, lh = h / scale;
            SCOPED_TRACE(std::to_string(static_cast<int>(w)) + "x" + std::to_string(static_cast<int>(h)) + " at " + std::to_string(scale));
            const game::ChromeLayout l = game::layout_chrome(lw, lh, 6, 4, 2.0);
            const game::LensLayout lens = game::map_lens_layout(l, lw, 5);
            ASSERT_EQ(lens.buttons.size(), 5u) << "every mode keeps its button";
            const game::ScreenBox compass{lw - 86 - 44, lh - 96 - 44, lw - 86 + 44, lh - 96 + 44};
            EXPECT_TRUE(lens.frame.x0 >= 0 && lens.frame.y0 >= l.top_bar.y1 && lens.frame.x1 <= lw && lens.frame.y1 <= lh) << "inside the window, under the bar";
            EXPECT_FALSE(game::overlaps(lens.frame, l.minimap_frame));
            EXPECT_FALSE(game::overlaps(lens.frame, l.rail));
            // Above the compass whenever the window is at least the tokens' smallest (1280x720 at 100%, 640x360 logical).
            if (lh >= 480) EXPECT_FALSE(game::overlaps(lens.frame, compass));
            // The names fit from 1280x720 at 125%: below, icons alone (each still a target of 44 units).
            if (lh >= 576) EXPECT_TRUE(lens.labels);
            for (std::size_t i = 0; i < lens.buttons.size(); ++i) {
                const game::ScreenBox& b = lens.buttons[i];
                EXPECT_TRUE(b.x0 >= lens.frame.x0 && b.x1 <= lens.frame.x1 && b.y0 >= lens.frame.y0 && b.y1 <= lens.frame.y1);
                EXPECT_GE(b.x1 - b.x0, 44.0f);
                EXPECT_GE(b.y1 - b.y0, 44.0f);
                if (i > 0) EXPECT_FALSE(game::overlaps(b, lens.buttons[i - 1]));
            }
            // With a panel open on the right the column stands beside it, not over it.
            const float panel = lw - 440;
            const game::LensLayout beside = game::map_lens_layout(l, panel, 5);
            EXPECT_LE(beside.frame.x1, panel);
        }
    }
}

// --- armies --------------------------------------------------------------------------------

TEST(ArmyPresence, FiguresAreAboutAThirdSmallerAtEveryZoom) {
    std::string error;
    const auto m = game::load_model_manifest(test::source_dir() / "assets/armies/models/manifest.json", error);
    ASSERT_TRUE(m.has_value()) << error;
    game::FormationRules before;  // the first version of the manifest
    before.figure_pixels_min = 20, before.figure_pixels_max = 66, before.figure_pixels_per_doubling = 9;
    for (const double ppd : {3.0, 6.0, 9.0, 20.0, 40.0, 80.0, 400.0}) {
        const float now = game::figure_pixels(ppd, m->formation), then = game::figure_pixels(ppd, before);
        EXPECT_GE(now / then, 0.6f) << ppd;
        EXPECT_LE(now / then, 0.75f) << ppd;
    }
    EXPECT_LT(m->formation.banner_scale, 1.0f);
}

TEST(ArmyPresence, FiguresFadeIntoStandardsWithoutAJump) {
    game::FormationRules r;
    EXPECT_EQ(game::strategic_blend(r.symbols_from_ppd + 1, r), 0.0f);
    EXPECT_EQ(game::strategic_blend(r.symbols_to_ppd - 1, r), 1.0f);
    float last = 0;
    for (double ppd = r.symbols_from_ppd + 0.5; ppd >= r.symbols_to_ppd - 0.5; ppd -= 0.01) {
        const float b = game::strategic_blend(ppd, r);
        EXPECT_GE(b, last - 1e-6f);  // only towards the standards as the view widens
        EXPECT_LE(b - last, 0.02f) << ppd;  // no step: a hundredth of a degree changes it by little
        last = b;
    }
}

TEST(ArmyPresence, StandardsOfAStateCloseTogetherBecomeOne) {
    const std::vector<game::MarkerInput> in = {
        {3, 100, 100, "VEN", 3000}, {1, 110, 104, "VEN", 9000}, {2, 112, 100, "MIL", 4000}, {4, 300, 100, "VEN", 1000}};
    const auto groups = game::group_markers(in, 26);
    ASSERT_EQ(groups.size(), 3u);
    const game::MarkerGroup* ven = nullptr;
    for (const game::MarkerGroup& g : groups)
        if (g.owner == "VEN" && g.ids.size() == 2) ven = &g;
    ASSERT_NE(ven, nullptr);
    EXPECT_EQ(ven->ids.front(), 1u);  // the strongest is the one a click picks
    EXPECT_EQ(ven->men, 12000);
    EXPECT_GT(ven->x, 100.0f);
    EXPECT_LT(ven->x, 110.0f);
    // The same groups whatever the order the armies come in.
    std::vector<game::MarkerInput> shuffled(in.rbegin(), in.rend());
    const auto again = game::group_markers(shuffled, 26);
    ASSERT_EQ(again.size(), groups.size());
    for (std::size_t i = 0; i < groups.size(); ++i) EXPECT_EQ(again[i].ids, groups[i].ids);
}

TEST(ArmyPresence, ArmiesOfAProvinceStackWithoutCoveringEachOther) {
    const std::vector<float> widths = {30, 20, 40, 25, 30};
    const auto off = game::stack_offsets(widths, 5, 12, 3);
    ASSERT_EQ(off.size(), widths.size());
    for (std::size_t a = 0; a < widths.size(); ++a)
        for (std::size_t b = a + 1; b < widths.size(); ++b) {
            if (off[a].dy != off[b].dy) continue;  // another row
            const float a0 = off[a].dx - widths[a] / 2, a1 = off[a].dx + widths[a] / 2, b0 = off[b].dx - widths[b] / 2, b1 = off[b].dx + widths[b] / 2;
            EXPECT_TRUE(a1 <= b0 || b1 <= a0) << a << " " << b;
        }
    EXPECT_EQ(off[3].dy, -12.0f);  // the fourth starts the second row, behind
    // One army stands on the province's point.
    const auto one = game::stack_offsets({30}, 5, 12, 3);
    EXPECT_EQ(one[0].dx, 0.0f);
    EXPECT_EQ(one[0].dy, 0.0f);
    EXPECT_EQ(game::stack_offsets(widths, 5, 12, 3)[2].dx, off[2].dx);  // deterministic
}

TEST(ArmyPresence, SidesHitBoxesAndTheSimulationUntouched) {
    world::Campaign c;
    c.start_date = "1444-01-01";
    c.relations.push_back({"alliance", "AAA", "BBB", "", "", "", ""});
    c.relations.push_back({"war", "AAA", "CCC", "", "", "", ""});
    c.relations.push_back({"alliance", "AAA", "DDD", "", "", "", ""});
    c.relations.push_back({"war", "DDD", "AAA", "", "", "", ""});
    sim::Simulation game(c, sim::Setup{});
    const sim::GameState& s = game.state();
    EXPECT_EQ(game::army_side(s, "AAA", "AAA"), game::ArmySide::Own);
    EXPECT_EQ(game::army_side(s, "AAA", "BBB"), game::ArmySide::Ally);
    EXPECT_EQ(game::army_side(s, "AAA", "CCC"), game::ArmySide::Enemy);
    EXPECT_EQ(game::army_side(s, "AAA", "DDD"), game::ArmySide::Enemy);  // a war counts before an alliance
    EXPECT_EQ(game::army_side(s, "AAA", "EEE"), game::ArmySide::Other);
    EXPECT_EQ(game::army_side(s, "", "AAA"), game::ArmySide::Other);
    // A tiny figure still gets a box big enough to click, and no bigger than that.
    const game::HitBox small = game::army_hit_box(200, 195, 205, 3, 11, 24);
    EXPECT_FLOAT_EQ(small.x1 - small.x0, 22);
    EXPECT_FLOAT_EQ(small.y1 - small.y0, 24);
    EXPECT_FLOAT_EQ(small.y1, 205);
    const game::HitBox big = game::army_hit_box(200, 100, 205, 40, 11, 24);
    EXPECT_FLOAT_EQ(big.x1 - big.x0, 80);
    EXPECT_FLOAT_EQ(big.y0, 100);
    // Drawing reads the armies: grouping and stacking leave the game as it was.
    const sim::EconomyRules er = economy_rules();
    sim::Simulation world = world_game(er);
    world.run(40);
    const std::uint64_t before = world.checksum();
    std::vector<game::MarkerInput> in;
    for (const auto& [id, a] : world.state().armies) in.push_back({id, static_cast<float>(id % 50), 0, a.owner, 1000});
    (void)game::group_markers(in, 26);
    for (const auto& [id, a] : world.state().armies) (void)game::army_side(world.state(), "VEN", a.owner);
    EXPECT_EQ(world.checksum(), before);
}
