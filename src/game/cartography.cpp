#include "game/cartography.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <numeric>
#include <set>

namespace aeternum::game {

namespace {

std::uint64_t vertex_key(float lon, float lat) {
    std::uint32_t a = 0, b = 0;
    std::memcpy(&a, &lon, sizeof a);
    std::memcpy(&b, &lat, sizeof b);
    return (static_cast<std::uint64_t>(a) << 32) | b;
}

std::uint32_t fnv(const std::string& s) {
    std::uint32_t h = 2166136261u;
    for (const char c : s) h = (h ^ static_cast<std::uint8_t>(c)) * 16777619u;
    return h;
}

}  // namespace

ProvinceEdges shared_province_edges(const world::WorldMap& map) {
    ProvinceEdges out;
    const geo::MapLayer* layer = map.layer(world::layer_id::kProvinces);
    if (layer == nullptr) return out;
    out.neighbours.resize(layer->features.size());
    // (vertex, feature), sorted: the owners of a vertex are one equal range.
    std::vector<std::pair<std::uint64_t, std::uint32_t>> owners;
    owners.reserve(layer->vertex_count());
    for (std::uint32_t f = 0; f < layer->features.size(); ++f) {
        const geo::MapFeature& feature = layer->features[f];
        for (std::uint32_t r = feature.ring_first; r < feature.ring_first + feature.ring_count; ++r) {
            const geo::RingRange& ring = layer->rings[r];
            for (std::uint32_t v = ring.first; v < ring.first + ring.count; ++v) {
                owners.push_back({vertex_key(layer->coords[2 * v], layer->coords[2 * v + 1]), f});
            }
        }
    }
    std::sort(owners.begin(), owners.end());
    owners.erase(std::unique(owners.begin(), owners.end()), owners.end());
    auto range = [&](std::uint64_t key) {
        return std::equal_range(owners.begin(), owners.end(), std::make_pair(key, std::uint32_t{0}),
                                [](const auto& a, const auto& b) { return a.first < b.first; });
    };
    std::set<std::pair<std::uint32_t, std::uint32_t>> pairs;
    for (std::uint32_t f = 0; f < layer->features.size(); ++f) {
        const geo::MapFeature& feature = layer->features[f];
        for (std::uint32_t r = feature.ring_first; r < feature.ring_first + feature.ring_count; ++r) {
            const geo::RingRange& ring = layer->rings[r];
            for (std::uint32_t k = 0; k < ring.count; ++k) {
                const std::uint32_t i = ring.first + k, j = ring.first + (k + 1) % ring.count;
                const auto ru = range(vertex_key(layer->coords[2 * i], layer->coords[2 * i + 1]));
                if (ru.second - ru.first < 2) continue;
                const auto rv = range(vertex_key(layer->coords[2 * j], layer->coords[2 * j + 1]));
                if (rv.second - rv.first < 2) continue;
                for (auto a = ru.first; a != ru.second; ++a) {
                    if (a->second == f) continue;
                    for (auto b = rv.first; b != rv.second; ++b) {
                        if (b->second != a->second) continue;
                        out.segments.push_back({layer->vertex(i), layer->vertex(j), f, a->second});
                        pairs.insert({std::min(f, a->second), std::max(f, a->second)});
                    }
                }
            }
        }
    }
    for (const auto& [a, b] : pairs) {
        out.neighbours[a].push_back(b);
        out.neighbours[b].push_back(a);
    }
    for (auto& list : out.neighbours) std::sort(list.begin(), list.end());
    return out;
}

std::vector<geo::LonLat> group_borders(const ProvinceEdges& edges, const std::vector<std::string>& key) {
    std::vector<geo::LonLat> out;
    for (const SharedSegment& s : edges.segments) {
        if (s.left >= key.size() || s.right >= key.size()) continue;
        const std::string& a = key[s.left];
        const std::string& b = key[s.right];
        if (a == b || (a.empty() && b.empty())) continue;
        out.push_back(s.a);
        out.push_back(s.b);
    }
    return out;
}

std::vector<std::string> group_keys(const world::WorldMap& map, const world::Campaign* campaign, bool by_owner) {
    const geo::MapLayer* layer = map.layer(world::layer_id::kProvinces);
    std::vector<std::string> keys(layer != nullptr ? layer->features.size() : 0);
    for (const world::ProvinceRecord& p : map.provinces) {
        if (p.feature >= keys.size()) continue;
        std::string key = p.set_id + "/" + p.region;
        if (by_owner && campaign != nullptr) {
            if (const world::ProvinceState* state = campaign->state(p.id); state != nullptr && !state->owner.empty()) key = "owner/" + state->owner;
        }
        keys[p.feature] = key;
    }
    return keys;
}

std::vector<Rgba> atlas_colors(const world::WorldMap& map, const ProvinceEdges& edges) {
    // Inks of old printed atlases: earth tones, sage, slate and wine.
    static const Rgba palette[] = {
        {206, 172, 104, 255}, {188, 116, 82, 255},  {156, 152, 94, 255},  {136, 158, 120, 255}, {112, 134, 156, 255},
        {176, 118, 112, 255}, {146, 116, 146, 255}, {138, 84, 78, 255},   {214, 190, 138, 255}, {114, 138, 96, 255},
        {104, 140, 134, 255}, {166, 128, 92, 255},  {196, 158, 124, 255}, {128, 116, 154, 255},
    };
    constexpr std::size_t kColors = std::size(palette);
    const geo::MapLayer* layer = map.layer(world::layer_id::kProvinces);
    const std::size_t n = layer != nullptr ? layer->features.size() : 0;
    std::vector<int> choice(n, -1);
    std::vector<std::string> ids(n);
    for (const world::ProvinceRecord& p : map.provinces) {
        if (p.feature < n) ids[p.feature] = p.id;
    }
    std::vector<std::uint32_t> order(n);
    std::iota(order.begin(), order.end(), 0u);
    std::sort(order.begin(), order.end(), [&](std::uint32_t a, std::uint32_t b) {
        const std::size_t da = a < edges.neighbours.size() ? edges.neighbours[a].size() : 0;
        const std::size_t db = b < edges.neighbours.size() ? edges.neighbours[b].size() : 0;
        return da != db ? da > db : ids[a] < ids[b];
    });
    for (const std::uint32_t f : order) {
        bool used[kColors] = {};
        if (f < edges.neighbours.size()) {
            for (const std::uint32_t g : edges.neighbours[f]) {
                if (choice[g] >= 0) used[choice[g]] = true;
            }
        }
        const std::size_t start = fnv(ids[f]) % kColors;  // varied, but stable for an id
        for (std::size_t k = 0; k < kColors; ++k) {
            const std::size_t c = (start + k) % kColors;
            if (!used[c]) {
                choice[f] = static_cast<int>(c);
                break;
            }
        }
        if (choice[f] < 0) choice[f] = static_cast<int>(start);
    }
    std::vector<Rgba> colors(n);
    for (std::size_t f = 0; f < n; ++f) colors[f] = palette[static_cast<std::size_t>(choice[f])];
    return colors;
}

std::string to_upper(const std::string& text) {
    std::string out;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(text[i]);
        if (c < 0x80) {
            out += static_cast<char>(std::toupper(c));
        } else if (c == 0xC3 && i + 1 < text.size()) {
            // Latin-1 lower-case letters a0..be map to 80..9e (except ÷ and ÿ).
            const unsigned char d = static_cast<unsigned char>(text[i + 1]);
            out += static_cast<char>(c);
            out += static_cast<char>(d >= 0xA0 && d <= 0xBE && d != 0xB7 ? d - 0x20 : d);
            ++i;
        } else {
            out += static_cast<char>(c);
        }
    }
    return out;
}

std::vector<LabelCandidate> label_candidates(const world::WorldMap& map, double ppd, bool sea_zones) {
    std::vector<LabelCandidate> out;
    if (sea_zones) {
        for (const world::SeaZoneRecord& z : map.sea_zones) {
            const double side_px = std::sqrt(std::max(z.area_km2, 1.0)) / 111.32 * ppd;
            if (side_px < 55) continue;
            LabelCandidate c;
            c.text = z.category == "ocean" ? to_upper(z.name) : z.name;
            c.uppercase = z.category == "ocean";
            c.at = z.label_point;
            c.kind = LabelKind::SeaZone;
            c.size = static_cast<float>(std::clamp(side_px / 14.0, 11.0, 19.0));
            c.tracking = c.uppercase ? 2.5f : 1.0f;
            c.priority = 850 + std::log10(z.area_km2 + 1);
            out.push_back(std::move(c));
        }
    }
    for (const world::MapLabel& l : map.labels) {
        if (sea_zones && (l.kind == "ocean" || l.kind == "sea")) continue;  // the zones are named instead
        LabelCandidate c;
        c.text = l.text;
        c.at = l.at;
        if (l.kind == "continent") {
            if (ppd > 14) continue;
            c.kind = LabelKind::Continent;
            c.size = 30;
            c.tracking = 6;
            c.uppercase = true;
            c.priority = 1000;
        } else if (l.kind == "ocean") {
            if (ppd > 60) continue;
            c.kind = LabelKind::Ocean;
            c.size = 24;
            c.tracking = 5;
            c.uppercase = true;
            c.priority = 900;
        } else if (l.kind == "sea") {
            const double needed = l.rank <= 1 ? 3.0 : (l.rank == 2 ? 7.0 : 14.0);
            if (ppd < needed) continue;
            c.kind = LabelKind::Sea;
            c.size = l.rank <= 1 ? 17 : 14;
            c.tracking = 2;
            c.priority = 800 - l.rank * 40 + std::log10(l.area_km2 + 1);
        } else if (l.kind == "range" || l.kind == "desert") {
            const double needed = l.rank <= 2 ? 6.0 : (l.rank <= 4 ? 12.0 : 30.0);
            if (ppd < needed) continue;
            c.kind = l.kind == "range" ? LabelKind::Range : LabelKind::Desert;
            c.size = l.rank <= 2 ? 14 : 12;
            c.tracking = 3;
            c.uppercase = true;
            c.priority = 500 - l.rank * 30 + std::log10(l.area_km2 + 1);
        } else {
            continue;
        }
        if (c.uppercase) c.text = to_upper(c.text);
        out.push_back(std::move(c));
    }
    // Province names once the province is large enough on screen.
    for (const world::ProvinceRecord& p : map.provinces) {
        const double side_px = std::sqrt(std::max(p.area_km2, 1.0)) / 111.32 * ppd;
        if (side_px < 70) continue;
        LabelCandidate c;
        c.text = p.name;
        c.at = p.label_point;
        c.kind = LabelKind::Province;
        c.province = p.id;
        c.size = static_cast<float>(std::clamp(side_px / 9.0, 11.0, 19.0));
        c.tracking = 1;
        c.priority = 100 + std::log10(p.area_km2 + 1) * 10;
        out.push_back(std::move(c));
    }
    return out;
}

std::vector<std::size_t> place_labels(const std::vector<ScreenBox>& boxes, const std::vector<double>& priority, float margin) {
    std::vector<std::size_t> order(boxes.size());
    std::iota(order.begin(), order.end(), std::size_t{0});
    std::stable_sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) { return priority[a] > priority[b]; });
    std::vector<std::size_t> kept;
    for (const std::size_t i : order) {
        const ScreenBox& b = boxes[i];
        bool free = true;
        for (const std::size_t k : kept) {
            const ScreenBox& o = boxes[k];
            if (b.x0 - margin < o.x1 && b.x1 + margin > o.x0 && b.y0 - margin < o.y1 && b.y1 + margin > o.y0) {
                free = false;
                break;
            }
        }
        if (free) kept.push_back(i);
    }
    return kept;
}

bool label_fits(const ScreenBox& box, float view_w, float view_h, float margin, const std::vector<ScreenBox>& panels,
                const std::vector<ScreenBox>& markers, bool state_name) {
    if (box.x0 < margin || box.y0 < margin || box.x1 > view_w - margin || box.y1 > view_h - margin) return false;
    const auto overlaps = [&](const ScreenBox& o) { return o.x1 > o.x0 && o.y1 > o.y0 && box.x0 < o.x1 && box.x1 > o.x0 && box.y0 < o.y1 && box.y1 > o.y0; };
    for (const ScreenBox& p : panels)
        if (overlaps(p)) return false;
    if (!state_name)
        for (const ScreenBox& m : markers)
            if (overlaps(m)) return false;
    return true;
}

}  // namespace aeternum::game
