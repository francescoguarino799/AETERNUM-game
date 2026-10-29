#include "provinces/admin_units.hpp"

#include <algorithm>
#include <cstdint>
#include <optional>
#include <cmath>
#include <map>
#include <numeric>
#include <set>
#include <unordered_map>

#include "geo/clip.hpp"
#include "geo/geometry.hpp"

namespace aeternum::provinces {

namespace {

std::string continent_of(const std::string& ne_continent, geo::LonLat at) {
    if (ne_continent == "Europe") return "europe";
    if (ne_continent == "Asia") return "asia";
    if (ne_continent == "Africa") return "africa";
    if (ne_continent == "North America") return "north_america";
    if (ne_continent == "South America") return "south_america";
    if (ne_continent == "Oceania") return "oceania";
    if (ne_continent == "Antarctica") return "antarctica";
    // "Seven seas (open ocean)" and unknown: islands, by ocean (approximation, see docs/world.md).
    if (at.lat < -60) return "antarctica";
    if (at.lon >= 20 && at.lon < 60) return "africa";    // western Indian Ocean (Seychelles, Mauritius)
    if (at.lon >= 60 && at.lon < 100) return "asia";     // Maldives, Chagos
    if (at.lon >= -70 && at.lon < 20) return at.lat < 15 ? "africa" : "europe";  // Atlantic (Saint Helena, Azores)
    return "oceania";
}

// UTF-8 Latin letters folded to ASCII (enough for Natural Earth names).
std::string fold(std::string_view s) {
    static const std::pair<const char*, char> table[] = {
        {"à", 'a'}, {"á", 'a'}, {"â", 'a'}, {"ã", 'a'}, {"ä", 'a'}, {"å", 'a'}, {"ā", 'a'}, {"ă", 'a'}, {"ą", 'a'},
        {"ç", 'c'}, {"ć", 'c'}, {"č", 'c'}, {"ď", 'd'}, {"đ", 'd'}, {"è", 'e'}, {"é", 'e'}, {"ê", 'e'}, {"ë", 'e'},
        {"ē", 'e'}, {"ę", 'e'}, {"ě", 'e'}, {"ğ", 'g'}, {"ì", 'i'}, {"í", 'i'}, {"î", 'i'}, {"ï", 'i'}, {"ī", 'i'},
        {"ı", 'i'}, {"ł", 'l'}, {"ľ", 'l'}, {"ñ", 'n'}, {"ń", 'n'}, {"ň", 'n'}, {"ò", 'o'}, {"ó", 'o'}, {"ô", 'o'},
        {"õ", 'o'}, {"ö", 'o'}, {"ø", 'o'}, {"ō", 'o'}, {"ő", 'o'}, {"ř", 'r'}, {"ś", 's'}, {"š", 's'}, {"ş", 's'},
        {"ș", 's'}, {"ß", 's'}, {"ť", 't'}, {"ţ", 't'}, {"ț", 't'}, {"ù", 'u'}, {"ú", 'u'}, {"û", 'u'}, {"ü", 'u'},
        {"ū", 'u'}, {"ů", 'u'}, {"ű", 'u'}, {"ý", 'y'}, {"ÿ", 'y'}, {"ź", 'z'}, {"ż", 'z'}, {"ž", 'z'}, {"æ", 'a'},
        {"œ", 'o'}, {"þ", 't'}, {"ð", 'd'},
        // Upper-case Latin Extended-A.
        {"Ā", 'a'}, {"Ă", 'a'}, {"Ą", 'a'}, {"Ć", 'c'}, {"Č", 'c'}, {"Ď", 'd'}, {"Đ", 'd'}, {"Ē", 'e'}, {"Ę", 'e'},
        {"Ě", 'e'}, {"Ğ", 'g'}, {"Ī", 'i'}, {"İ", 'i'}, {"Ł", 'l'}, {"Ľ", 'l'}, {"Ń", 'n'}, {"Ň", 'n'}, {"Ō", 'o'},
        {"Ő", 'o'}, {"Ř", 'r'}, {"Ś", 's'}, {"Š", 's'}, {"Ş", 's'}, {"Ș", 's'}, {"Ť", 't'}, {"Ţ", 't'}, {"Ț", 't'},
        {"Ū", 'u'}, {"Ů", 'u'}, {"Ű", 'u'}, {"Ź", 'z'}, {"Ż", 'z'}, {"Ž", 'z'},
    };
    std::string out;
    for (std::size_t i = 0; i < s.size();) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        if (c < 0x80) {
            out += static_cast<char>(std::tolower(c));
            ++i;
            continue;
        }
        bool matched = false;
        for (const auto& [utf8, ascii] : table) {
            const std::string_view u(utf8);
            if (s.substr(i, u.size()) == u) {
                out += ascii;
                i += u.size();
                matched = true;
                break;
            }
        }
        if (matched) continue;
        // Uppercase accented letters: lower-case byte pairs differ by 0x20 in the second byte for Latin-1.
        if (c == 0xC3 && i + 1 < s.size()) {
            const char lower[3] = {static_cast<char>(0xC3), static_cast<char>(static_cast<unsigned char>(s[i + 1]) | 0x20), 0};
            const std::string folded = fold(lower);
            out += folded.empty() ? "_" : folded;
            i += 2;
            continue;
        }
        out += '_';
        ++i;
        while (i < s.size() && (static_cast<unsigned char>(s[i]) & 0xC0) == 0x80) ++i;
    }
    return out;
}

using Key = std::pair<long long, long long>;
struct KeyHash {
    std::size_t operator()(const std::pair<Key, Key>& e) const {
        const auto h = [](long long v) { return std::hash<long long>{}(v); };
        return h(e.first.first) ^ (h(e.first.second) << 1) ^ (h(e.second.first) << 7) ^ (h(e.second.second) << 13);
    }
};
Key quantize(geo::LonLat p) { return {std::llround(p.lon * 1e7), std::llround(p.lat * 1e7)}; }

double edge_km(geo::LonLat a, geo::LonLat b) {
    const double k = 111.32;
    const double dx = (b.lon - a.lon) * std::cos((a.lat + b.lat) * 0.5 * 3.14159265358979 / 180.0) * k;
    const double dy = (b.lat - a.lat) * k;
    return std::hypot(dx, dy);
}

double bounds_gap_km(const geo::Bounds& a, const geo::Bounds& b) {
    const double dx = std::max({0.0, a.min_lon - b.max_lon, b.min_lon - a.max_lon});
    const double dy = std::max({0.0, a.min_lat - b.max_lat, b.min_lat - a.max_lat});
    const double lat = (a.min_lat + a.max_lat) * 0.5;
    return std::hypot(dx * 111.32 * std::cos(lat * 3.14159265358979 / 180.0), dy * 111.32);
}

double median(std::vector<double> v) {
    if (v.empty()) return 0;
    std::sort(v.begin(), v.end());
    return v[v.size() / 2];
}

}  // namespace

geo::MultiPolygon split_pinches(const geo::MultiPolygon& input) {
    // A ring that passes twice through the same vertex (e.g. a region wrapped
    // around an enclave) is split there into simple loops: counter-clockwise
    // loops are outer rings, clockwise ones holes of the outer that holds them.
    std::vector<geo::Ring> loops;
    auto split = [&](geo::Ring ring) {
        std::vector<geo::Ring> pending{std::move(ring)};
        while (!pending.empty()) {
            geo::Ring r = std::move(pending.back());
            pending.pop_back();
            std::map<Key, std::size_t> seen;
            bool cut = false;
            for (std::size_t i = 0; i < r.size() && !cut; ++i) {
                const auto [it, inserted] = seen.emplace(quantize(r[i]), i);
                if (inserted) continue;
                const std::size_t a = it->second, b = i;
                geo::Ring inner(r.begin() + static_cast<std::ptrdiff_t>(a), r.begin() + static_cast<std::ptrdiff_t>(b));
                geo::Ring outer(r.begin(), r.begin() + static_cast<std::ptrdiff_t>(a));
                outer.insert(outer.end(), r.begin() + static_cast<std::ptrdiff_t>(b), r.end());
                if (inner.size() >= 3) pending.push_back(std::move(inner));
                if (outer.size() >= 3) pending.push_back(std::move(outer));
                cut = true;
            }
            if (!cut) loops.push_back(std::move(r));
        }
    };
    for (const geo::Polygon& p : input) {
        split(p.outer);
        for (const geo::Ring& h : p.holes) {
            split(geo::Ring(h));
        }
    }
    geo::MultiPolygon out;
    std::vector<geo::Ring> holes;
    for (geo::Ring& r : loops) {
        const double area = geo::signed_area_deg2(r);
        if (area > 0) out.push_back(geo::Polygon{std::move(r), {}});
        else if (area < 0) holes.push_back(std::move(r));
    }
    for (geo::Ring& h : holes) {
        geo::Polygon* owner = nullptr;
        double owner_area = 0;
        for (geo::Polygon& p : out) {
            if (!geo::point_in_ring(h[h.size() / 2], p.outer)) continue;
            const double a = geo::signed_area_deg2(p.outer);
            if (owner == nullptr || a < owner_area) {
                owner = &p;
                owner_area = a;
            }
        }
        if (owner != nullptr) owner->holes.push_back(std::move(h));
    }
    return out;
}

geo::MultiPolygon snap_to_file_grid(const geo::MultiPolygon& input, double spike_tolerance) {
    auto snap_ring = [spike_tolerance](const geo::Ring& ring) {
        // With a tolerance above the default (sea zones), consecutive vertices
        // closer than a tenth of it also merge: one grid step apart they can
        // make a long neighbouring edge cross in exact arithmetic.
        const double merge = spike_tolerance > 1e-6 ? spike_tolerance / 10 : 0.0;
        geo::Ring out;
        for (const geo::LonLat& p : ring) {
            const geo::LonLat q{static_cast<double>(std::llround(p.lon * 1e7)) / 1e7, static_cast<double>(std::llround(p.lat * 1e7)) / 1e7};
            if (out.empty() || (out.back() != q && (std::abs(out.back().lon - q.lon) > merge || std::abs(out.back().lat - q.lat) > merge))) {
                out.push_back(q);
            }
        }
        if (out.size() > 1 && out.front() == out.back()) out.pop_back();
        // Spikes A-B-A collapse to A, repeatedly (also across the ring start).
        bool changed = true;
        while (changed && out.size() >= 3) {
            changed = false;
            for (std::size_t i = 0; i < out.size() && out.size() >= 3; ++i) {
                const std::size_t prev = (i + out.size() - 1) % out.size(), next = (i + 1) % out.size();
                // Within the tolerance the two ends of a spike are the same point (source rounding).
                if (std::abs(out[prev].lon - out[next].lon) < spike_tolerance && std::abs(out[prev].lat - out[next].lat) < spike_tolerance) {
                    const std::size_t first = std::min(i, next), second = std::max(i, next);
                    out.erase(out.begin() + static_cast<std::ptrdiff_t>(second));
                    out.erase(out.begin() + static_cast<std::ptrdiff_t>(first));
                    changed = true;
                    break;
                }
                if (out[i] == out[next]) {
                    out.erase(out.begin() + static_cast<std::ptrdiff_t>(next));
                    changed = true;
                    break;
                }
            }
        }
        return out;
    };
    geo::MultiPolygon out;
    for (const geo::Polygon& p : input) {
        geo::Polygon q{snap_ring(p.outer), {}};
        if (q.outer.size() < 3 || geo::signed_area_deg2(q.outer) == 0.0) continue;
        for (const geo::Ring& h : p.holes) {
            geo::Ring r = snap_ring(h);
            if (r.size() >= 3 && geo::signed_area_deg2(r) != 0.0) q.holes.push_back(std::move(r));
        }
        out.push_back(std::move(q));
    }
    return split_pinches(out);
}

std::string slug(std::string_view text) {
    std::string out;
    for (const char c : fold(text)) {
        const bool ok = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
        if (ok) out += c;
        else if (!out.empty() && out.back() != '_') out += '_';
    }
    while (!out.empty() && out.back() == '_') out.pop_back();
    return out;
}

std::string group_key(const std::vector<AdminUnit>& units, const std::vector<std::size_t>& members) {
    std::vector<std::string> codes;
    for (const std::size_t i : members) codes.push_back(units[i].code);
    std::sort(codes.begin(), codes.end());
    std::string key;
    for (const std::string& c : codes) key += (key.empty() ? "" : ",") + c;
    return key;
}

std::optional<std::vector<AdminUnit>> load_admin_units(const geodata::Paths& paths, const std::string& dataset_id,
                                                       geo::IssueLog& log) {
    const auto manifest = geodata::load_manifest(paths.manifest(), log);
    if (!manifest) return std::nullopt;
    struct Country {
        std::string continent, name_it;
    };
    std::map<std::string, Country> countries;
    if (const auto c = geodata::load_dataset(paths, *manifest, "countries_50m", {"ADM0_A3", "CONTINENT", "NAME_IT"}, log)) {
        for (const geo::Feature& f : c->features) countries[f.property("ADM0_A3")] = {f.property("CONTINENT"), f.property("NAME_IT")};
    }
    const auto document = geodata::load_dataset(
        paths, *manifest, dataset_id, {"adm1_code", "name", "name_it", "name_en", "gn_name", "region", "adm0_a3", "admin"}, log);
    if (!document) return std::nullopt;
    std::vector<AdminUnit> units;
    geo::IssueLog quiet;
    for (const geo::Feature& f : document->features) {
        AdminUnit u;
        u.code = f.property("adm1_code");
        // Natural Earth leaves "name" empty for a few units: English, GeoNames, then the code.
        u.name = f.property("name");
        if (u.name.empty()) u.name = f.property("name_en");
        if (u.name.empty()) u.name = f.property("gn_name");
        if (u.name.empty()) u.name = f.property("admin") + " " + f.property("adm1_code");
        u.name_it = f.property("name_it");
        u.region = f.property("region");
        u.country = f.property("adm0_a3");
        u.country_name = f.property("admin");
        u.geometry = split_pinches(geodata::clean_polygons(f, u.code, quiet));
        if (u.code.empty() || u.geometry.empty()) continue;
        u.area_km2 = geo::area_km2(u.geometry);
        const auto it = countries.find(u.country);
        const geo::Bounds b = geo::bounds_of(u.geometry);
        u.continent_id = continent_of(it == countries.end() ? "" : it->second.continent,
                                      {(b.min_lon + b.max_lon) * 0.5, (b.min_lat + b.max_lat) * 0.5});
        if (it != countries.end()) u.country_name_it = it->second.name_it;
        units.push_back(std::move(u));
    }
    for (const geo::Issue& i : quiet.items()) {
        if (i.severity == geo::Severity::Error) log.warn(i.code, "admin units: " + i.message);
    }
    return units;
}

IslandAttachment attach_uncovered_land(std::vector<AdminUnit>& units, const geo::MultiPolygon& land, double max_km) {
    IslandAttachment out;
    geo::MultiPolygon all;
    for (const AdminUnit& u : units) {
        for (geo::Polygon polygon : u.geometry) {
            geo::normalize_orientation(polygon);
            all.push_back(std::move(polygon));
        }
    }
    const geo::MultiPolygon covered = geo::clip_union(all);
    geo::MultiPolygon land_n = land;
    for (geo::Polygon& p : land_n) geo::normalize_orientation(p);
    const geo::MultiPolygon pieces = geo::clip_difference(geo::clip_union(land_n), covered);

    // Grid of unit vertices (0.25 degree cells) for nearest-unit queries.
    constexpr double kCell = 0.25;
    auto cell_of = [](double v) { return static_cast<long long>(std::floor(v / kCell)); };
    std::unordered_map<long long, std::vector<std::pair<std::uint32_t, geo::LonLat>>> grid;
    auto cell_key = [](long long x, long long y) { return x * 1000003LL + y; };
    for (std::uint32_t i = 0; i < units.size(); ++i) {
        for (const geo::Polygon& polygon : units[i].geometry) {
            for (const geo::LonLat& v : polygon.outer) grid[cell_key(cell_of(v.lon), cell_of(v.lat))].push_back({i, v});
        }
    }
    std::map<std::uint32_t, geo::MultiPolygon> extra;
    for (const geo::Polygon& piece : pieces) {
        const double area = geo::polygon_area_km2(piece);
        if (area < 0.001) continue;  // numerical dust
        ++out.pieces;
        const geo::LonLat q = piece.outer.front();
        const double cos_lat = std::max(0.05, std::cos(q.lat * 3.14159265358979 / 180.0));
        const int reach = static_cast<int>(std::ceil(max_km / (111.32 * cos_lat * kCell))) + 1;
        double best = max_km;
        std::optional<std::uint32_t> owner;
        const long long cx = cell_of(q.lon), cy = cell_of(q.lat);
        // Rings of cells outwards; stop once the ring is farther than the best hit.
        for (int r = 0; r <= reach; ++r) {
            if (owner && (r - 1) * kCell * 111.32 * cos_lat > best) break;
            for (long long x = cx - r; x <= cx + r; ++x) {
                for (long long y = cy - r; y <= cy + r; ++y) {
                    if (std::max(std::llabs(x - cx), std::llabs(y - cy)) != r) continue;
                    const auto it = grid.find(cell_key(x, y));
                    if (it == grid.end()) continue;
                    for (const auto& [unit, v] : it->second) {
                        for (const geo::LonLat& p : piece.outer) {
                            const double d = std::hypot((v.lon - p.lon) * 111.32 * cos_lat, (v.lat - p.lat) * 111.32);
                            if (d < best) {
                                best = d;
                                owner = unit;
                            }
                            if (piece.outer.size() > 64) break;  // large pieces: one probe vertex is enough
                        }
                    }
                }
            }
        }
        if (owner) {
            extra[*owner].push_back(piece);
            ++out.attached;
            out.attached_km2 += area;
        } else {
            ++out.left;
            out.left_km2 += area;
        }
    }
    for (auto& [i, add] : extra) {
        geo::MultiPolygon merged = units[i].geometry;
        for (geo::Polygon& p : merged) geo::normalize_orientation(p);
        merged.insert(merged.end(), add.begin(), add.end());
        units[i].geometry = split_pinches(geo::clip_union(merged));
        units[i].area_km2 = geo::area_km2(units[i].geometry);
    }
    return out;
}

std::vector<AdminGroup> group_admin_units(const std::vector<AdminUnit>& units, const std::vector<bool>& excluded,
                                          const AdminRules& rules, Report& report) {
    std::map<std::string, std::vector<std::size_t>> by_country;
    for (std::size_t i = 0; i < units.size(); ++i) {
        if (!excluded[i]) by_country[units[i].country].push_back(i);
    }
    std::vector<AdminGroup> out;
    std::size_t merged_tiny = 0, merged_islands = 0;
    for (const auto& [country, members] : by_country) {
        std::string mode;
        for (const auto& [c, m] : rules.country_mode) {
            if (c == country) mode = m;
        }
        const AdminUnit& first = units[members.front()];
        double total = 0;
        std::vector<double> areas;
        for (const std::size_t i : members) {
            total += units[i].area_km2;
            areas.push_back(units[i].area_km2);
        }
        // Step 1-2: initial groups.
        std::vector<std::vector<std::size_t>> groups;
        std::vector<std::string> group_rule;
        auto by_region = [&] {
            std::map<std::string, std::vector<std::size_t>> regions;
            for (const std::size_t i : members) regions[units[i].region].push_back(i);
            return regions;
        };
        bool regions_ok = false;
        if (mode.empty() && total >= rules.small_country_km2 && members.size() > 1 && median(areas) < rules.fragmented_median_km2) {
            const auto regions = by_region();
            bool all_named = regions.size() >= 2;
            std::vector<double> region_areas;
            for (const auto& [name, list] : regions) {
                all_named = all_named && !name.empty();
                double a = 0;
                for (const std::size_t i : list) a += units[i].area_km2;
                region_areas.push_back(a);
            }
            const double m = median(region_areas);
            regions_ok = all_named && m >= rules.region_min_median_km2 && m <= rules.region_max_median_km2;
        }
        if (mode == "country" || (mode.empty() && total < rules.small_country_km2)) {
            groups.push_back(members);
            group_rule.push_back("country");
        } else if (mode == "region" || (mode.empty() && regions_ok)) {
            for (const auto& [name, list] : by_region()) {
                groups.push_back(list);
                group_rule.push_back("region");
            }
        } else {
            for (const std::size_t i : members) {
                groups.push_back({i});
                group_rule.push_back("unit");
            }
        }

        // Step 3: shared border lengths between the groups of this country.
        std::vector<std::size_t> group_of(units.size(), SIZE_MAX);
        for (std::size_t g = 0; g < groups.size(); ++g) {
            for (const std::size_t i : groups[g]) group_of[i] = g;
        }
        std::unordered_map<std::pair<Key, Key>, std::pair<std::size_t, double>, KeyHash> edges;
        std::map<std::pair<std::size_t, std::size_t>, double> shared;
        for (const std::size_t i : members) {
            for (const geo::Polygon& polygon : units[i].geometry) {
                for (std::size_t r = 0; r <= polygon.holes.size(); ++r) {
                    const geo::Ring& ring = r == 0 ? polygon.outer : polygon.holes[r - 1];
                    for (std::size_t k = 0; k < ring.size(); ++k) {
                        const geo::LonLat a = ring[k], b = ring[(k + 1) % ring.size()];
                        Key ka = quantize(a), kb = quantize(b);
                        if (kb < ka) std::swap(ka, kb);
                        const auto [it, inserted] = edges.emplace(std::make_pair(ka, kb), std::make_pair(i, edge_km(a, b)));
                        if (!inserted && it->second.first != i) {
                            const std::size_t ga = group_of[it->second.first], gb = group_of[i];
                            if (ga != gb) shared[{std::min(ga, gb), std::max(ga, gb)}] += it->second.second;
                        }
                    }
                }
            }
        }
        std::vector<double> group_area(groups.size(), 0);
        std::vector<geo::Bounds> group_bounds(groups.size());
        for (std::size_t g = 0; g < groups.size(); ++g) {
            for (const std::size_t i : groups[g]) {
                group_area[g] += units[i].area_km2;
                group_bounds[g].extend(geo::bounds_of(units[i].geometry));
            }
        }
        std::vector<bool> alive(groups.size(), true);
        auto merge = [&](std::size_t from, std::size_t into) {
            for (const std::size_t i : groups[from]) groups[into].push_back(i);
            groups[from].clear();
            group_area[into] += group_area[from];
            group_bounds[into].extend(group_bounds[from]);
            alive[from] = false;
            group_rule[into] = "merged";
            std::map<std::pair<std::size_t, std::size_t>, double> next;
            for (const auto& [pair, len] : shared) {
                std::size_t a = pair.first == from ? into : pair.first;
                std::size_t b = pair.second == from ? into : pair.second;
                if (a == b) continue;
                next[{std::min(a, b), std::max(a, b)}] += len;
            }
            shared = std::move(next);
        };
        while (true) {
            // Smallest tiny group that has a land neighbour.
            std::size_t pick = SIZE_MAX;
            for (std::size_t g = 0; g < groups.size(); ++g) {
                if (!alive[g] || group_area[g] >= rules.tiny_km2) continue;
                bool has_neighbour = false;
                for (const auto& [pair, len] : shared) has_neighbour = has_neighbour || ((pair.first == g || pair.second == g) && len > 0.05);
                if (has_neighbour && (pick == SIZE_MAX || group_area[g] < group_area[pick])) pick = g;
            }
            if (pick == SIZE_MAX) break;
            std::size_t best = SIZE_MAX;
            double best_len = 0;
            for (const auto& [pair, len] : shared) {
                if (pair.first != pick && pair.second != pick) continue;
                const std::size_t other = pair.first == pick ? pair.second : pair.first;
                if (len > best_len) {
                    best_len = len;
                    best = other;
                }
            }
            merge(pick, best);
            ++merged_tiny;
        }
        // Isolated tiny groups (islets): nearest same-country group within reach.
        for (std::size_t g = 0; g < groups.size(); ++g) {
            if (!alive[g] || group_area[g] >= rules.tiny_km2) continue;
            std::size_t best = SIZE_MAX;
            double best_gap = rules.island_merge_km;
            for (std::size_t h = 0; h < groups.size(); ++h) {
                if (h == g || !alive[h] || group_area[h] < rules.tiny_km2) continue;
                const double gap = bounds_gap_km(group_bounds[g], group_bounds[h]);
                if (gap <= best_gap) {
                    best_gap = gap;
                    best = h;
                }
            }
            if (best != SIZE_MAX) {
                merge(g, best);
                ++merged_islands;
            }
        }

        // Emit.
        for (std::size_t g = 0; g < groups.size(); ++g) {
            if (!alive[g]) continue;
            AdminGroup group;
            group.units = groups[g];
            group.country = country;
            group.country_name = first.country_name_it.empty() ? first.country_name : first.country_name_it;
            group.continent_id = units[groups[g].front()].continent_id;
            group.area_km2 = group_area[g];
            group.rule = group_rule[g];
            const std::size_t largest = *std::max_element(groups[g].begin(), groups[g].end(), [&](std::size_t a, std::size_t b) {
                return units[a].area_km2 < units[b].area_km2;
            });
            const AdminUnit& main = units[largest];
            if (group.rule == "country") {
                group.name = first.country_name_it.empty() ? first.country_name : first.country_name_it;
                group.id = slug(first.country_name);
            } else if (group.rule == "region") {
                group.name = main.region;
                group.id = slug(country) + "_" + slug(main.region);
            } else {
                group.name = main.name_it.empty() ? main.name : main.name_it;
                group.id = slug(country) + "_" + slug(main.name);
            }
            out.push_back(std::move(group));
        }
    }
    // Unique, valid ids (collisions get the unit number).
    std::set<std::string> used;
    for (AdminGroup& g : out) {
        std::string id = g.id;
        if (id.empty() || id[0] < 'a' || id[0] > 'z') id = "p_" + id;
        if (id.size() > 56) id.resize(56);
        while (!id.empty() && id.back() == '_') id.pop_back();
        if (used.contains(id)) {
            std::string code = units[g.units.front()].code;
            const std::size_t dash = code.find('-');
            id += "_" + slug(dash == std::string::npos ? code : code.substr(dash + 1));
        }
        for (int n = 2; used.contains(id); ++n) id = g.id + "_" + std::to_string(n);
        used.insert(id);
        g.id = id;
    }
    report.note("admin units: " + std::to_string(units.size()) + " read, " + std::to_string(out.size()) +
                " provinces; tiny units merged into a neighbour: " + std::to_string(merged_tiny) +
                ", islets merged into the nearest province: " + std::to_string(merged_islands));
    return out;
}

}  // namespace aeternum::provinces
