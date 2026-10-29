#include "game/state_labels.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

#include "game/cartography.hpp"

namespace aeternum::game {

namespace {

constexpr double kKmPerDegree = 111.32;
constexpr float kTrackingEm = 0.12f;  // letter spacing of state names (small capitals)

struct Part {
    std::vector<std::uint32_t> features;
    double area_km2 = 0;
};

}  // namespace

std::string map_label_text(const std::string& name) {
    std::string out = name;
    if (const auto open = out.rfind(" ("); open != std::string::npos && !out.empty() && out.back() == ')') out.erase(open);
    return out;
}

std::vector<StateLabelAnchor> state_label_anchors(const world::Campaign& campaign, const world::WorldMap& map,
                                                  const PoliticalMap& political, const MapQuery& query) {
    std::vector<StateLabelAnchor> out;
    const geo::MapLayer* layer = map.layer(world::layer_id::kProvinces);
    if (layer == nullptr) return out;
    // Province record by feature, for areas and interior points.
    std::vector<const world::ProvinceRecord*> record(layer->features.size(), nullptr);
    for (const world::ProvinceRecord& p : map.provinces) {
        if (p.feature < record.size()) record[p.feature] = &p;
    }
    for (const world::Nation& nation : campaign.nations) {
        std::vector<Part> parts;
        for (auto& features : political.parts_of(nation.tag)) {
            Part part{std::move(features), 0};
            for (const std::uint32_t f : part.features) part.area_km2 += record[f] != nullptr ? record[f]->area_km2 : 0.0;
            parts.push_back(std::move(part));
        }
        if (parts.empty()) continue;
        std::stable_sort(parts.begin(), parts.end(), [](const Part& a, const Part& b) { return a.area_km2 > b.area_km2; });
        const double main_area = parts.front().area_km2;
        for (std::size_t i = 0; i < parts.size(); ++i) {
            const Part& part = parts[i];
            if (i > 0 && (part.area_km2 < main_area / 3.0 || part.area_km2 < 50000.0 || i > 2)) continue;
            // Area-weighted centre of the provinces' interior points...
            double lon = 0, lat = 0, weight = 0;
            geo::Bounds box;
            for (const std::uint32_t f : part.features) {
                const world::ProvinceRecord* p = record[f];
                if (p == nullptr) continue;
                const double w = std::max(p->area_km2, 1.0);
                lon += p->label_point.lon * w;
                lat += p->label_point.lat * w;
                weight += w;
                const geo::Bounds& b = layer->features[f].bounds;
                if (!b.empty()) {
                    box.extend(geo::LonLat{b.min_lon, b.min_lat});
                    box.extend(geo::LonLat{b.max_lon, b.max_lat});
                }
            }
            if (weight <= 0 || box.empty()) continue;
            geo::LonLat centre{lon / weight, lat / weight};
            // ...kept only if it falls inside the territory; otherwise (a ring,
            // a crescent) the interior point of the province nearest to it.
            const PickResult hit = query.pick(centre);
            const bool inside = hit.province && map.provinces[*hit.province].feature < record.size() &&
                                std::binary_search(part.features.begin(), part.features.end(), map.provinces[*hit.province].feature);
            if (!inside) {
                double best = std::numeric_limits<double>::infinity();
                geo::LonLat chosen = centre;
                for (const std::uint32_t f : part.features) {
                    if (record[f] == nullptr) continue;
                    const double dx = record[f]->label_point.lon - centre.lon, dy = record[f]->label_point.lat - centre.lat;
                    const double d = dx * dx + dy * dy - 1e-9 * record[f]->area_km2;  // ties: the larger province
                    if (d < best) {
                        best = d;
                        chosen = record[f]->label_point;
                    }
                }
                centre = chosen;
            }
            // Room for the text: the bounding box, but no more than the area
            // allows (an L-shaped or very long state does not fill its box).
            const double cos_lat = std::max(0.2, std::cos(centre.lat * 3.14159265358979323846 / 180.0));
            const double side_deg = std::sqrt(part.area_km2) / kKmPerDegree;
            StateLabelAnchor a;
            a.tag = nation.tag;
            a.text = map_label_text(nation.name);
            a.at = centre;
            a.width_deg = std::min(box.max_lon - box.min_lon, 1.7 * side_deg / cos_lat);
            a.height_deg = std::min(box.max_lat - box.min_lat, 1.1 * side_deg);
            a.area_km2 = part.area_km2;
            a.primary = i == 0;
            out.push_back(std::move(a));
        }
    }
    return out;
}

StateLabelLayout layout_state_label(const StateLabelAnchor& a, double ppd, const MeasureText& measure) {
    StateLabelLayout out;
    const std::string upper = to_upper(a.text);
    const double width_px = a.width_deg * ppd * 0.9;
    const double height_px = a.height_deg * ppd;
    auto fit = [&](const std::vector<std::string>& lines) {
        float widest = 0;
        for (const std::string& l : lines) {
            const float w = measure(l, 1.0f) + kTrackingEm * static_cast<float>(l.size());
            widest = std::max(widest, w);
        }
        const double by_width = widest > 0 ? width_px / widest : 0;
        const double by_height = height_px / (0.55 + 1.1 * static_cast<double>(lines.size() - 1)) * 0.5;
        return static_cast<float>(std::min(by_width, by_height));
    };
    std::vector<std::string> one{upper};
    float size = fit(one);
    out.lines = one;
    // Two lines when the name is long and that makes it noticeably larger.
    if (const auto words = std::count(upper.begin(), upper.end(), ' '); words >= 1 && upper.size() >= 12) {
        std::size_t best = std::string::npos, best_gap = upper.size();
        for (std::size_t i = 0; i < upper.size(); ++i) {
            if (upper[i] != ' ') continue;
            const std::size_t gap = i > upper.size() / 2 ? i - upper.size() / 2 : upper.size() / 2 - i;
            if (gap < best_gap) {
                best_gap = gap;
                best = i;
            }
        }
        std::vector<std::string> two{upper.substr(0, best), upper.substr(best + 1)};
        if (const float s2 = fit(two); s2 > size * 1.2f) {
            size = s2;
            out.lines = two;
        }
    }
    // Readability floor: a state whose name nearly fits is shown at the minimum
    // size; one far too small for its name waits for a closer zoom.
    if (size < kStateLabelMin * 0.8f) return out;
    out.visible = true;
    out.size = std::clamp(size, kStateLabelMin, a.primary ? kStateLabelMax : kStateLabelMax * 0.7f);
    out.tracking = out.size * kTrackingEm;
    out.priority = 650.0 + 45.0 * std::log10(a.area_km2 + 1.0) + (a.primary ? 0.0 : -60.0);
    return out;
}

}  // namespace aeternum::game
