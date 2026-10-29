#include "game/diagnostics.hpp"

#include <algorithm>
#include <map>
#include <nlohmann/json.hpp>

namespace aeternum::game {

std::vector<const Finding*> Diagnostics::of(std::string_view province) const {
    std::vector<const Finding*> out;
    for (const Finding& f : findings) {
        if (f.province == province || f.other == province) out.push_back(&f);
    }
    std::stable_sort(out.begin(), out.end(), [](const Finding* a, const Finding* b) { return a->severity > b->severity; });
    return out;
}

std::optional<Diagnostics> parse_diagnostics(const std::string& text, std::string& error) {
    const nlohmann::json doc = nlohmann::json::parse(text, nullptr, false);
    if (doc.is_discarded() || !doc.is_object() || !doc.contains("features") || !doc["features"].is_array()) {
        error = "not a GeoJSON FeatureCollection";
        return std::nullopt;
    }
    Diagnostics out;
    for (const nlohmann::json& f : doc["features"]) {
        if (!f.is_object() || !f.contains("properties") || !f.contains("geometry")) continue;
        const nlohmann::json& p = f["properties"];
        const nlohmann::json& g = f["geometry"];
        if (!g.is_object() || g.value("type", "") != "Point" || !g.contains("coordinates") || !g["coordinates"].is_array() ||
            g["coordinates"].size() < 2 || !g["coordinates"][0].is_number() || !g["coordinates"][1].is_number()) {
            continue;
        }
        Finding finding;
        const std::string level = p.value("level", "");
        if (level == "error") {
            finding.severity = Severity::Error;
            ++out.errors;
        } else if (level == "warning") {
            finding.severity = Severity::Warning;
            ++out.warnings;
        } else if (level == "review") {
            finding.severity = Severity::Review;
            ++out.reviews;
        } else {
            continue;  // documented exceptions and notes are not drawn
        }
        finding.code = p.value("code", "");
        finding.province = p.value("province", "");
        finding.other = p.value("other", "");
        finding.message = p.value("message", "");
        finding.at = geo::LonLat{g["coordinates"][0].get<double>(), g["coordinates"][1].get<double>()};
        out.findings.push_back(std::move(finding));
    }
    return out;
}

Rgba severity_color(Severity s) {
    switch (s) {
        case Severity::Error: return {178, 34, 34, 255};
        case Severity::Warning: return {214, 120, 40, 255};
        case Severity::Review: return {218, 186, 72, 255};
    }
    return {0, 0, 0, 255};
}

std::string_view severity_name(Severity s) {
    switch (s) {
        case Severity::Error: return "errore";
        case Severity::Warning: return "avviso";
        case Severity::Review: return "revisione";
    }
    return "";
}

std::vector<Rgba> diagnostic_colors(const world::WorldMap& map, const Diagnostics& diagnostics) {
    constexpr Rgba kClean{226, 221, 204, 255};
    const geo::MapLayer* layer = map.layer(world::layer_id::kProvinces);
    std::vector<Rgba> colors(layer != nullptr ? layer->features.size() : 0, kClean);
    std::map<std::string_view, Severity> worst;
    for (const Finding& f : diagnostics.findings) {
        // Pointers, not a braced list of strings: that would copy them and the
        // views kept in `worst` would outlive the copies.
        for (const std::string* id : {&f.province, &f.other}) {
            if (id->empty()) continue;
            auto [it, inserted] = worst.emplace(*id, f.severity);
            if (!inserted) it->second = std::max(it->second, f.severity);
        }
    }
    for (const world::ProvinceRecord& p : map.provinces) {
        if (p.feature >= colors.size()) continue;
        const auto it = worst.find(p.id);
        if (it == worst.end()) continue;
        // Province fill a lighter tone of the severity: markers stay readable on it.
        const Rgba c = severity_color(it->second);
        colors[p.feature] = Rgba{static_cast<std::uint8_t>((c[0] + 2 * 255) / 3), static_cast<std::uint8_t>((c[1] + 2 * 255) / 3),
                                 static_cast<std::uint8_t>((c[2] + 2 * 255) / 3), 255};
    }
    return colors;
}

}  // namespace aeternum::game
