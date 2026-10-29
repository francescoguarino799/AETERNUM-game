#include "provinces/model.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

#include "geo/geometry.hpp"
#include "world/ids.hpp"
#include "provinces/sha256.hpp"

namespace aeternum::provinces {

namespace {

template <typename E, std::size_t N>
std::string_view name_of(E v, const std::array<std::pair<E, std::string_view>, N>& table) {
    for (const auto& [value, name] : table) {
        if (value == v) return name;
    }
    return "?";
}

template <typename E, std::size_t N>
std::optional<E> value_of(std::string_view s, const std::array<std::pair<E, std::string_view>, N>& table) {
    for (const auto& [value, name] : table) {
        if (name == s) return value;
    }
    return std::nullopt;
}

constexpr std::array<std::pair<GenerationMethod, std::string_view>, 3> kMethods{{
    {GenerationMethod::Automatic, "automatic"},
    {GenerationMethod::Manual, "manual"},
    {GenerationMethod::ManualCorrected, "manual_corrected"},
}};
constexpr std::array<std::pair<GeometrySource, std::string_view>, 5> kSources{{
    {GeometrySource::GeneratedDraft, "generated_draft"},
    {GeometrySource::GameplayApproximation, "gameplay_approximation"},
    {GeometrySource::HistoricalReconstruction, "historical_reconstruction"},
    {GeometrySource::AdoptedDataset, "adopted_dataset"},
    {GeometrySource::ModernReference, "modern_reference"},
}};
constexpr std::array<std::pair<Coverage, std::string_view>, 2> kCoverage{{
    {Coverage::CompleteLand, "complete_land"}, {Coverage::Partial, "partial"},
}};
constexpr std::array<std::pair<LinkType, std::string_view>, 2> kLinks{{
    {LinkType::Strait, "strait"}, {LinkType::Naval, "naval"},
}};
constexpr std::array<std::pair<HistoryAction, std::string_view>, 6> kActions{{
    {HistoryAction::Generated, "generated"},
    {HistoryAction::Edit, "edit"},
    {HistoryAction::Review, "review"},
    {HistoryAction::Migrated, "migrated"},
    {HistoryAction::Rename, "rename"},
    {HistoryAction::Repair, "repair"},
}};
constexpr std::array<std::pair<ProvinceKind, std::string_view>, 3> kKinds{{
    {ProvinceKind::Land, "land"}, {ProvinceKind::Sea, "sea"}, {ProvinceKind::Lake, "lake"},
}};
constexpr std::array<std::pair<SeaCategory, std::string_view>, 5> kSeaCategories{{
    {SeaCategory::Ocean, "ocean"},
    {SeaCategory::Sea, "sea"},
    {SeaCategory::Gulf, "gulf"},
    {SeaCategory::Strait, "strait"},
    {SeaCategory::InlandSea, "inland_sea"},
}};
constexpr std::array<std::pair<RetireReason, std::string_view>, 4> kReasons{{
    {RetireReason::Split, "split"},
    {RetireReason::Merge, "merge"},
    {RetireReason::Replace, "replace"},
    {RetireReason::Retire, "retire"},
}};

using Key = std::pair<long long, long long>;

Key quantize(geo::LonLat p) { return {std::llround(p.lon * 1e7), std::llround(p.lat * 1e7)}; }

// Ring as quantized vertices, without closing point or consecutive
// duplicates, rotated to start at the smallest vertex.
std::vector<Key> canonical_ring(const geo::Ring& ring, bool clockwise) {
    std::vector<Key> keys;
    for (const geo::LonLat& p : ring) {
        const Key k = quantize(p);
        if (keys.empty() || keys.back() != k) keys.push_back(k);
    }
    if (keys.size() > 1 && keys.front() == keys.back()) keys.pop_back();
    geo::Ring as_ring;
    for (const Key& k : keys) as_ring.push_back({static_cast<double>(k.first), static_cast<double>(k.second)});
    const double area = geo::signed_area_deg2(as_ring);
    if ((clockwise && area > 0) || (!clockwise && area < 0)) std::reverse(keys.begin(), keys.end());
    if (!keys.empty()) std::rotate(keys.begin(), std::min_element(keys.begin(), keys.end()), keys.end());
    return keys;
}

}  // namespace

Province* Dataset::find(std::string_view id) {
    for (Province& p : provinces) {
        if (p.id == id) return &p;
    }
    return nullptr;
}

const Province* Dataset::find(std::string_view id) const {
    for (const Province& p : provinces) {
        if (p.id == id) return &p;
    }
    return nullptr;
}

const RetiredProvince* Dataset::find_retired(std::string_view id) const {
    for (const RetiredProvince& r : retired) {
        if (r.id == id) return &r;
    }
    return nullptr;
}

bool is_valid_province_id(std::string_view id) { return world::is_valid_key(id); }

bool is_valid_lang_tag(std::string_view tag) {
    // primary subtag: 2-3 lowercase letters; optional subtags: 2-8 letters or digits.
    std::size_t start = 0;
    bool first = true;
    while (start <= tag.size()) {
        const std::size_t end = std::min(tag.find('-', start), tag.size());
        const std::string_view part = tag.substr(start, end - start);
        if (first) {
            if (part.size() < 2 || part.size() > 3) return false;
            for (const char c : part) {
                if (c < 'a' || c > 'z') return false;
            }
        } else {
            if (part.size() < 2 || part.size() > 8) return false;
            for (const char c : part) {
                const bool alnum = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
                if (!alnum) return false;
            }
        }
        first = false;
        if (end == tag.size()) break;
        start = end + 1;
    }
    return !tag.empty() && tag.back() != '-';
}

std::string_view to_string(ProvinceKind v) { return name_of(v, kKinds); }
std::string_view to_string(RetireReason v) { return name_of(v, kReasons); }
std::optional<ProvinceKind> parse_province_kind(std::string_view s) { return value_of(s, kKinds); }
std::string_view to_string(SeaCategory v) { return name_of(v, kSeaCategories); }
std::optional<SeaCategory> parse_sea_category(std::string_view s) { return value_of(s, kSeaCategories); }
std::optional<RetireReason> parse_retire_reason(std::string_view s) { return value_of(s, kReasons); }
std::string_view to_string(GenerationMethod v) { return name_of(v, kMethods); }
std::string_view to_string(GeometrySource v) { return name_of(v, kSources); }
std::string_view to_string(Coverage v) { return name_of(v, kCoverage); }
std::string_view to_string(LinkType v) { return name_of(v, kLinks); }
std::string_view to_string(HistoryAction v) { return name_of(v, kActions); }
std::optional<GenerationMethod> parse_generation_method(std::string_view s) { return value_of(s, kMethods); }
std::optional<GeometrySource> parse_geometry_source(std::string_view s) {
    if (s == "manual_drawing") return GeometrySource::GameplayApproximation;  // name used before Phase 2.2
    return value_of(s, kSources);
}
std::optional<Coverage> parse_coverage(std::string_view s) { return value_of(s, kCoverage); }
std::optional<LinkType> parse_link_type(std::string_view s) { return value_of(s, kLinks); }
std::optional<HistoryAction> parse_history_action(std::string_view s) { return value_of(s, kActions); }

std::string geometry_hash(const geo::MultiPolygon& geometry) {
    std::vector<std::vector<std::vector<Key>>> polygons;
    for (const geo::Polygon& polygon : geometry) {
        std::vector<std::vector<Key>> rings{canonical_ring(polygon.outer, false)};
        std::vector<std::vector<Key>> holes;
        for (const geo::Ring& hole : polygon.holes) holes.push_back(canonical_ring(hole, true));
        std::sort(holes.begin(), holes.end());
        rings.insert(rings.end(), holes.begin(), holes.end());
        polygons.push_back(std::move(rings));
    }
    std::sort(polygons.begin(), polygons.end());
    std::string text = "aeternum-geometry/1";
    for (const auto& polygon : polygons) {
        text += "|P";
        for (const auto& ring : polygon) {
            text += "|R";
            for (const Key& k : ring) text += ";" + std::to_string(k.first) + "," + std::to_string(k.second);
        }
    }
    return "sha256:" + sha256_hex(text);
}

}  // namespace aeternum::provinces
