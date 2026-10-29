// aeternum_export: the data of a region for the Godot 4 rendering prototype
// (prototype/godot4-render, docs/godot4-evaluation.md). The C++ simulation, the
// imported map and the courts are the same as the game's: this tool only reads
// them and writes files the prototype loads. Nothing in the game changes.
//
//   aeternum_export [--root DIR] [--out DIR] [--days N] [--bbox W,S,E,N] [--ppd N]
//
// Writes into --out (default prototype/godot4-render/data):
//   meta.json      region, grid sizes, sources
//   height.f32     ETOPO 2022 elevation in metres, float32, rows north to south
//                  (from the two ESRI ASCII extracts in .data/raw, see the prototype README)
//   slope.f32      land slope east and north, metres per degree, float32 pairs
//   ids.rgb8       province index + 1 (R low, G high byte; 0 = none) and owner number (B), rows north to south
//   land.u8        255 land, 0 sea or lake (Natural Earth 1:10m land minus lakes)
//   rivers.u8      Natural Earth 1:10m rivers, antialiased lines
//   borders.f32    shared province edges: lon, lat, lon, lat, left, right (float32)
//   world.json     provinces, nations with ruler and heir, armies, after --days of play
//
// Exit codes: 0 success, 1 missing data, 2 usage.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <optional>
#include <iostream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "game/cartography.hpp"
#include "game/court_view.hpp"
#include "sim/ai.hpp"
#include "sim/court_events.hpp"
#include "sim/diplomacy.hpp"
#include "sim/dynasty.hpp"
#include "sim/date.hpp"
#include "sim/currency.hpp"
#include "sim/economy.hpp"
#include "sim/goods.hpp"
#include "sim/merchants.hpp"
#include "sim/policy.hpp"
#include "sim/crises.hpp"
#include "sim/trade.hpp"
#include "sim/military.hpp"
#include "sim/simulation.hpp"
#include "world/campaign.hpp"
#include "world/world_map_io.hpp"

namespace fs = std::filesystem;
namespace sim = aeternum::sim;
using json = nlohmann::json;

namespace {

struct Region {
    double west = -10, south = 34, east = 30, north = 56;
};

// A grid over the region, `ppd` pixels per degree, row 0 at the north edge.
struct Grid {
    Region r;
    int ppd = 120, width = 0, height = 0;
    Grid(Region region, int pixels) : r(region), ppd(pixels) {
        width = static_cast<int>(std::lround((r.east - r.west) * ppd));
        height = static_cast<int>(std::lround((r.north - r.south) * ppd));
    }
    [[nodiscard]] double x(double lon) const { return (lon - r.west) * ppd; }
    [[nodiscard]] double y(double lat) const { return (r.north - lat) * ppd; }
};

// Fills a triangle given in pixel coordinates (pixel centres inside it).
template <class F>
void fill_triangle(const Grid& g, double x0, double y0, double x1, double y1, double x2, double y2, F&& set) {
    const int minx = std::max(0, static_cast<int>(std::floor(std::min({x0, x1, x2}))));
    const int maxx = std::min(g.width - 1, static_cast<int>(std::ceil(std::max({x0, x1, x2}))));
    const int miny = std::max(0, static_cast<int>(std::floor(std::min({y0, y1, y2}))));
    const int maxy = std::min(g.height - 1, static_cast<int>(std::ceil(std::max({y0, y1, y2}))));
    const double area = (x1 - x0) * (y2 - y0) - (x2 - x0) * (y1 - y0);
    if (std::abs(area) < 1e-12) return;
    for (int py = miny; py <= maxy; ++py)
        for (int px = minx; px <= maxx; ++px) {
            const double cx = px + 0.5, cy = py + 0.5;
            const double w0 = ((x1 - cx) * (y2 - cy) - (x2 - cx) * (y1 - cy)) / area;
            const double w1 = ((x2 - cx) * (y0 - cy) - (x0 - cx) * (y2 - cy)) / area;
            const double w2 = 1.0 - w0 - w1;
            if (w0 >= -1e-9 && w1 >= -1e-9 && w2 >= -1e-9) set(px, py);
        }
}

void rasterize_layer(const Grid& g, const aeternum::geo::MapLayer& layer, const std::function<void(std::uint32_t feature, int x, int y)>& set) {
    for (std::uint32_t f = 0; f < layer.features.size(); ++f) {
        const auto& feat = layer.features[f];
        if (feat.bounds.max_lon < g.r.west || feat.bounds.min_lon > g.r.east || feat.bounds.max_lat < g.r.south || feat.bounds.min_lat > g.r.north) continue;
        for (std::uint32_t k = feat.fill_first; k + 2 < feat.fill_first + feat.fill_count; k += 3) {
            const auto a = layer.vertex(layer.fill_indices[k]), b = layer.vertex(layer.fill_indices[k + 1]), c = layer.vertex(layer.fill_indices[k + 2]);
            fill_triangle(g, g.x(a.lon), g.y(a.lat), g.x(b.lon), g.y(b.lat), g.x(c.lon), g.y(c.lat), [&](int x, int y) { set(f, x, y); });
        }
    }
}

// Antialiased line of `width` pixels: coverage by distance to the segment.
void draw_line(const Grid& g, std::vector<std::uint8_t>& img, double x0, double y0, double x1, double y1, double width) {
    const double half = width * 0.5 + 0.7;
    const int minx = std::max(0, static_cast<int>(std::floor(std::min(x0, x1) - half)));
    const int maxx = std::min(g.width - 1, static_cast<int>(std::ceil(std::max(x0, x1) + half)));
    const int miny = std::max(0, static_cast<int>(std::floor(std::min(y0, y1) - half)));
    const int maxy = std::min(g.height - 1, static_cast<int>(std::ceil(std::max(y0, y1) + half)));
    const double dx = x1 - x0, dy = y1 - y0, len2 = std::max(1e-12, dx * dx + dy * dy);
    for (int py = miny; py <= maxy; ++py)
        for (int px = minx; px <= maxx; ++px) {
            const double cx = px + 0.5, cy = py + 0.5;
            const double t = std::clamp(((cx - x0) * dx + (cy - y0) * dy) / len2, 0.0, 1.0);
            const double ex = x0 + t * dx - cx, ey = y0 + t * dy - cy;
            const double d = std::sqrt(ex * ex + ey * ey);
            const double cover = std::clamp(width * 0.5 + 0.5 - d, 0.0, 1.0);
            auto& v = img[static_cast<std::size_t>(py) * static_cast<std::size_t>(g.width) + static_cast<std::size_t>(px)];
            v = std::max(v, static_cast<std::uint8_t>(cover * 255.0));
        }
}

template <class T>
bool write_raw(const fs::path& file, const std::vector<T>& data) {
    std::ofstream out(file, std::ios::binary);
    out.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size() * sizeof(T)));
    return static_cast<bool>(out);
}

// An ESRI ASCII grid: header, then rows from the north.
struct AsciiGrid {
    int cols = 0, rows = 0;
    double xll = 0, yll = 0, cell = 0, nodata = -99999;
    std::vector<float> values;
};
std::optional<AsciiGrid> read_ascii_grid(const fs::path& file, std::string& error) {
    std::ifstream in(file);
    if (!in) {
        error = "cannot open " + file.generic_string();
        return std::nullopt;
    }
    AsciiGrid g;
    std::string key;
    for (int k = 0; k < 6; ++k) {
        in >> key;
        double v = 0;
        in >> v;
        if (key == "ncols") g.cols = static_cast<int>(v);
        else if (key == "nrows") g.rows = static_cast<int>(v);
        else if (key == "xllcenter" || key == "xllcorner") g.xll = v;
        else if (key == "yllcenter" || key == "yllcorner") g.yll = v;
        else if (key == "cellsize") g.cell = v;
        else if (key == "nodata_value" || key == "NODATA_value") g.nodata = v;
    }
    if (g.cols <= 0 || g.rows <= 0 || g.cell <= 0) {
        error = file.generic_string() + ": bad header";
        return std::nullopt;
    }
    g.values.resize(static_cast<std::size_t>(g.cols) * static_cast<std::size_t>(g.rows));
    for (float& v : g.values)
        if (!(in >> v)) {
            error = file.generic_string() + ": truncated";
            return std::nullopt;
        }
    return g;
}

json person(const std::optional<aeternum::game::PersonView>& p) {
    if (!p) return nullptr;
    json traits = json::array();
    for (const auto& [name, what] : p->traits) traits.push_back({{"name", name}, {"effect", what}});
    return {{"name", p->name}, {"title", p->title}, {"age", p->age}, {"house", p->house}, {"reign", p->reign}, {"relation", p->relation},
            {"origin", p->origin}, {"full_name", p->identity.full_name}, {"religion", p->identity.religion}, {"culture", p->identity.culture}, {"sex", std::string(1, p->sex)}, {"historical", p->historical}, {"traits", traits}};
}

}  // namespace

int main(int argc, char** argv) {
    std::vector<std::string> args(argv + 1, argv + argc);
    fs::path root = fs::current_path();
    fs::path out;
    int days = 120, ppd = 120;
    Region region;
    for (std::size_t i = 0; i < args.size(); ++i) {
        auto value = [&]() -> std::string { return i + 1 < args.size() ? args[++i] : std::string{}; };
        if (args[i] == "--root") root = value();
        else if (args[i] == "--out") out = value();
        else if (args[i] == "--days") days = std::stoi(value());
        else if (args[i] == "--ppd") ppd = std::clamp(std::stoi(value()), 10, 240);
        else if (args[i] == "--bbox") {
            std::stringstream ss(value());
            char c = 0;
            ss >> region.west >> c >> region.south >> c >> region.east >> c >> region.north;
        } else {
            std::cout << "usage: aeternum_export [--root DIR] [--out DIR] [--days N] [--bbox W,S,E,N] [--ppd N]\n";
            return args[i] == "--help" ? 0 : 2;
        }
    }
    if (out.empty()) out = root / "prototype/godot4-render/data";
    fs::create_directories(out);
    const fs::path raw = root / "prototype/godot4-render/.data/raw";

    std::string error;
    const auto map = aeternum::world::read_world_map(root / "data/geo/build/world.aegeo", error);
    if (!map) {
        std::cerr << "world map: " << error << " (run aeternum_import)\n";
        return 1;
    }
    const Grid g(region, ppd);
    std::cout << "region " << region.west << "," << region.south << " .. " << region.east << "," << region.north << ": " << g.width << "x" << g.height << " px\n";

    // --- elevation: the two ETOPO extracts side by side -------------------------------------
    // The 30 arc-second extracts when they were downloaded, else the 60 arc-second ones.
    const bool fine = fs::exists(raw / "etopo30_w.asc") && fs::exists(raw / "etopo30_e.asc");
    const std::string prefix = fine ? "etopo30" : "etopo";
    const auto west = read_ascii_grid(raw / (prefix + "_w.asc"), error);
    const auto east = west ? read_ascii_grid(raw / (prefix + "_e.asc"), error) : std::nullopt;
    std::cout << "elevation: ETOPO 2022 " << (fine ? "30" : "60") << " arc-second" << "\n";
    if (!west || !east) {
        std::cerr << "elevation: " << error << "\n";
        return 1;
    }
    if (west->rows != east->rows || std::abs(west->yll - east->yll) > 1e-6 || std::abs(west->cell - east->cell) > 1e-9) {
        std::cerr << "elevation: the two extracts do not line up\n";
        return 1;
    }
    const int hcols = west->cols + east->cols, hrows = west->rows;
    std::vector<float> height(static_cast<std::size_t>(hcols) * static_cast<std::size_t>(hrows));
    for (int y = 0; y < hrows; ++y) {
        for (int x = 0; x < west->cols; ++x)
            height[static_cast<std::size_t>(y * hcols + x)] = west->values[static_cast<std::size_t>(y * west->cols + x)];
        for (int x = 0; x < east->cols; ++x)
            height[static_cast<std::size_t>(y * hcols + west->cols + x)] = east->values[static_cast<std::size_t>(y * east->cols + x)];
    }
    write_raw(out / "height.f32", height);
    const double h_west = west->xll - west->cell / 2, h_north = west->yll + west->cell * (hrows - 0.5);
    // Slope of the land (metres per degree east and north), for the shading: one texture read
    // in the prototype instead of four. The sea floor counts as flat.
    std::vector<float> slope(static_cast<std::size_t>(hcols) * static_cast<std::size_t>(hrows) * 2, 0.0f);
    auto hat = [&](int x, int y) {
        x = std::clamp(x, 0, hcols - 1);
        y = std::clamp(y, 0, hrows - 1);
        return std::max(0.0f, height[static_cast<std::size_t>(y * hcols + x)]);
    };
    for (int y = 0; y < hrows; ++y)
        for (int x = 0; x < hcols; ++x) {
            const std::size_t i = static_cast<std::size_t>(y * hcols + x) * 2;
            slope[i] = static_cast<float>((hat(x + 1, y) - hat(x - 1, y)) / (2.0 * west->cell));
            slope[i + 1] = static_cast<float>((hat(x, y - 1) - hat(x, y + 1)) / (2.0 * west->cell));
        }
    write_raw(out / "slope.f32", slope);

    // --- provinces, land, rivers -----------------------------------------------------------
    const aeternum::geo::MapLayer* provinces = map->layer(aeternum::world::layer_id::kProvinces);
    const aeternum::geo::MapLayer* land = map->layer(aeternum::world::layer_id::kLand10m);
    const aeternum::geo::MapLayer* lakes = map->layer(aeternum::world::layer_id::kLakes10m);
    const aeternum::geo::MapLayer* rivers = map->layer(aeternum::world::layer_id::kRivers10m);
    if (!provinces || !land) {
        std::cerr << "world map without provinces or land layers\n";
        return 1;
    }
    const std::size_t px = static_cast<std::size_t>(g.width) * static_cast<std::size_t>(g.height);
    std::vector<std::uint16_t> ids(px, 0);
    std::map<std::uint32_t, std::uint32_t> province_of_feature;
    for (std::uint32_t i = 0; i < map->provinces.size(); ++i) province_of_feature[map->provinces[i].feature] = i;
    std::set<std::uint32_t> present;
    std::vector<std::uint32_t> exported;  // province index by exported id - 1
    std::map<std::uint32_t, std::uint16_t> export_id;
    rasterize_layer(g, *provinces, [&](std::uint32_t f, int x, int y) {
        const auto it = province_of_feature.find(f);
        if (it == province_of_feature.end()) return;
        auto [e, fresh] = export_id.emplace(it->second, static_cast<std::uint16_t>(exported.size() + 1));
        if (fresh) exported.push_back(it->second);
        ids[static_cast<std::size_t>(y) * static_cast<std::size_t>(g.width) + static_cast<std::size_t>(x)] = e->second;
    });
    std::vector<std::uint8_t> landmask(px, 0);
    rasterize_layer(g, *land, [&](std::uint32_t, int x, int y) { landmask[static_cast<std::size_t>(y) * static_cast<std::size_t>(g.width) + static_cast<std::size_t>(x)] = 255; });
    if (lakes) rasterize_layer(g, *lakes, [&](std::uint32_t, int x, int y) { landmask[static_cast<std::size_t>(y) * static_cast<std::size_t>(g.width) + static_cast<std::size_t>(x)] = 0; });
    write_raw(out / "land.u8", landmask);
    std::vector<std::uint8_t> river(px, 0);
    std::size_t river_segments = 0;
    if (rivers)
        for (const auto& feat : rivers->features) {
            if (feat.bounds.max_lon < region.west || feat.bounds.min_lon > region.east || feat.bounds.max_lat < region.south || feat.bounds.min_lat > region.north) continue;
            for (std::uint32_t k = feat.outline_first; k + 1 < feat.outline_first + feat.outline_count; k += 2) {
                const auto a = rivers->vertex(rivers->outline_indices[k]), b = rivers->vertex(rivers->outline_indices[k + 1]);
                draw_line(g, river, g.x(a.lon), g.y(a.lat), g.x(b.lon), g.y(b.lat), 1.6);
                ++river_segments;
            }
        }
    write_raw(out / "rivers.u8", river);
    // Borders between two provinces of the region as segments (the exact edges of the map, the
    // same as the game draws): lon, lat, lon, lat, index + 1 left, index + 1 right.
    const aeternum::game::ProvinceEdges edges = aeternum::game::shared_province_edges(*map);
    std::vector<float> border;
    for (const auto& seg : edges.segments) {
        const auto l = province_of_feature.find(seg.left), r = province_of_feature.find(seg.right);
        if (l == province_of_feature.end() || r == province_of_feature.end()) continue;
        const auto el = export_id.find(l->second), erit = export_id.find(r->second);
        if (el == export_id.end() || erit == export_id.end()) continue;
        border.insert(border.end(), {static_cast<float>(seg.a.lon), static_cast<float>(seg.a.lat), static_cast<float>(seg.b.lon), static_cast<float>(seg.b.lat),
                                     static_cast<float>(el->second), static_cast<float>(erit->second)});
    }
    write_raw(out / "borders.f32", border);
    std::cout << border.size() / 6 << " border segments" << "\n";

    // --- the simulation, as aeternum_sim run installs it -----------------------------------
    aeternum::geo::IssueLog issues;
    auto campaign = aeternum::world::load_campaign(root / "data/campaigns/world_1444/campaign.json", issues);
    if (!campaign) {
        std::cerr << "campaign not loaded\n";
        return 1;
    }
    sim::Setup setup;
    setup.scenario = "world_1444";
    setup.player = "VEN";
    sim::Simulation s(std::move(*campaign), setup);
    sim::install_core_rules(s);
    (void)sim::schedule_documented_events(s);
    const auto er = sim::load_economy_rules(root / "data/rules/economy.json", issues);
    const auto mr = er ? sim::load_military_rules(root / "data/rules/military.json", issues, &*er) : std::nullopt;
    auto dr = sim::load_diplomacy_rules(root / "data/rules/diplomacy.json", issues);
    auto dyn = sim::load_dynasty_rules(root / "data/rules/dynasty.json", root / "data/rules/names.json", issues);
    if (!er || !mr || !dr || !dyn) {
        for (const auto& i : issues.items()) std::cerr << i.message << "\n";
        return 1;
    }
    auto graph = std::make_shared<sim::MovementGraph>(sim::MovementGraph::from_world(*map));
    sim::install_economy(s, *er, &*map);
    if (const auto cr = sim::load_currency_rules(root / "data/rules/currencies.json", issues)) sim::install_currencies(s, *cr);
    const auto tr = sim::load_trade_rules(root / "data/rules/trade.json", issues);
    const auto merchants = sim::load_merchant_rules(root / "data/rules/merchants.json", issues);
    if (const auto gr = sim::load_goods_rules(root / "data/rules/goods.json", issues)) {
        const auto policy = sim::load_policy_rules(root / "data/rules/trade_policy.json", issues);
        sim::install_goods(s, *gr, &*map, tr ? &*tr : nullptr, tr && merchants ? &*merchants : nullptr, tr && merchants && policy ? &*policy : nullptr);
        if (tr && merchants) sim::install_merchants(s, *merchants, *gr, *tr);
        if (tr && merchants && policy) sim::install_policy(s, *policy, *gr);
        if (const auto crises = sim::load_crisis_rules(root / "data/rules/crises.json", issues)) sim::install_crises(s, *crises, *gr);
    }
    sim::install_economic_ai(s, *er);
    sim::install_military(s, *mr, graph);
    sim::install_military_ai(s, *er, *mr, graph);
    dr->dynasty = std::make_shared<const sim::DynastyRules>(std::move(*dyn));
    sim::install_dynasties(s, *dr->dynasty);
    sim::install_diplomacy(s, *dr);
    sim::install_diplomatic_ai(s, *dr, *mr, graph);
    s.advance(days);
    const sim::GameState& st = s.state();

    json jp = json::array();
    std::set<std::string> owners;
    for (std::size_t e = 0; e < exported.size(); ++e) {
        const auto& p = map->provinces[exported[e]];
        const auto* ps = st.campaign.state(p.id);
        const auto pe = st.provinces.find(p.id);
        const sim::Ledger income = sim::province_income(st, *er, p.id);
        json o = {{"i", e + 1}, {"id", p.id}, {"name", p.name}, {"label", {p.label_point.lon, p.label_point.lat}}, {"area_km2", p.area_km2},
                  {"owner", ps ? ps->owner : ""}, {"controller", ps ? ps->controller : ""}, {"attribution", ps ? ps->attribution : ""},
                  {"development", pe == st.provinces.end() ? -1 : pe->second.development}, {"coastal", pe != st.provinces.end() && pe->second.coastal},
                  {"income", static_cast<double>(income.income()) / 1000.0}, {"status", p.boundary_status}};
        if (ps && !ps->owner.empty()) owners.insert(ps->owner);
        jp.push_back(std::move(o));
    }
    json jn = json::array();
    std::map<std::string, int> owner_number;  // 1.. in the order of world.json
    for (const std::string& tag : owners) {
        const aeternum::world::Nation* n = st.campaign.nation(tag);
        if (!n) continue;
        const aeternum::game::CourtView court = aeternum::game::court_view(st, *dr->dynasty, tag);
        const auto c = st.countries.find(tag);
        json allies = json::array(), wars = json::array();
        for (const auto& rel : st.campaign.relations) {
            const std::string other = rel.a == tag ? rel.b : (rel.b == tag ? rel.a : std::string{});
            if (other.empty()) continue;
            if (rel.type == "alliance") allies.push_back(other);
            if (rel.type == "war") wars.push_back(other);
        }
        owner_number[tag] = static_cast<int>(jn.size()) + 1;
        jn.push_back({{"tag", tag}, {"name", n->name}, {"color", {n->color[0], n->color[1], n->color[2]}}, {"government", n->government}, {"type", n->entity_type},
                      {"religion", n->religions.empty() ? "" : n->religions.front()}, {"culture", n->cultures.empty() ? "" : n->cultures.front()},
                      {"capital", n->capital}, {"capital_name", n->capital_name}, {"law", court.law}, {"ruler", person(court.ruler)}, {"heir", person(court.heir)},
                      {"no_heir", court.no_heir}, {"treasury", c == st.countries.end() ? 0.0 : static_cast<double>(c->second.treasury) / 1000.0},
                      {"currency", c == st.countries.end() ? "" : c->second.currency},
                      {"treasury_account", static_cast<double>(sim::treasury_account(st, tag)) / 1000.0},
                      {"stability", c == st.countries.end() ? 0 : c->second.stability}, {"allies", allies}, {"wars", wars}});
    }
    // Province and owner in one pixel: R, G = province index + 1 (little endian), B = owner number
    // (0 = none; at most 255 states in a region). One read gives both borders in the prototype.
    std::vector<std::uint8_t> rgb(px * 3, 0);
    std::vector<std::uint8_t> owner_of(exported.size() + 1, 0);
    for (std::size_t e = 0; e < exported.size(); ++e) {
        const auto* ps = st.campaign.state(map->provinces[exported[e]].id);
        if (ps && owner_number.count(ps->owner)) owner_of[e + 1] = static_cast<std::uint8_t>(std::min(255, owner_number[ps->owner]));
    }
    for (std::size_t i = 0; i < px; ++i) {
        rgb[i * 3] = static_cast<std::uint8_t>(ids[i] & 0xFF);
        rgb[i * 3 + 1] = static_cast<std::uint8_t>(ids[i] >> 8);
        rgb[i * 3 + 2] = owner_of[ids[i]];
    }
    write_raw(out / "ids.rgb8", rgb);
    if (owner_number.size() > 255) std::cerr << "warning: more than 255 states in the region: owners above 255 share a number\n";
    json ja = json::array();
    for (const auto& [id, a] : st.armies) {
        const auto* where = map->province(a.province);
        if (!where || !export_id.count(static_cast<std::uint32_t>(where - map->provinces.data()))) continue;
        std::map<std::string, int> mix;
        for (const auto& r : a.regiments) mix[r.type] += 1;
        const auto cmd = st.commanders.find(a.commander);
        ja.push_back({{"id", id}, {"owner", a.owner}, {"province", a.province}, {"men", a.men()}, {"regiments", mix},
                      {"commander", cmd == st.commanders.end() ? "" : cmd->second.name}, {"moving", a.moving()}, {"destination", a.order.destination}});
    }
    const json world = {{"date", sim::format_iso(st.date())}, {"player", st.player}, {"provinces", jp}, {"nations", jn}, {"armies", ja}};
    std::ofstream(out / "world.json") << world.dump(1);
    const json meta = {
        {"region", {{"west", region.west}, {"south", region.south}, {"east", region.east}, {"north", region.north}}},
        {"grid", {{"width", g.width}, {"height", g.height}, {"ppd", ppd}}},
        {"height", {{"width", hcols}, {"height", hrows}, {"west", h_west}, {"north", h_north}, {"cell", west->cell}, {"unit", "m"}}},
        {"sources",
         {{"elevation", "NOAA NCEI ETOPO 2022 60 arc-second ice surface, extract from ERDDAP oceanwatch.pifsc.noaa.gov (ETOPO_2022_v1_60s); free use and redistribution"},
          {"land, lakes, rivers", "Natural Earth 1:10m 5.1.2, public domain, from data/geo/build/world.aegeo"},
          {"provinces, owners, courts, armies", "AETERNUM: world_1444 campaign after " + std::to_string(days) + " days of the simulation"}}}};
    std::ofstream(out / "meta.json") << meta.dump(1);
    std::cout << exported.size() << " provinces, " << jn.size() << " states, " << ja.size() << " armies, " << river_segments << " river segments; date "
              << sim::format_iso(st.date()) << "\n";
    return 0;
}
