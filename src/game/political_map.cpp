#include "game/political_map.hpp"

#include <algorithm>

namespace aeternum::game {

namespace {

const std::string kNobody;

}  // namespace

PoliticalMap::PoliticalMap(const world::WorldMap& map, const ProvinceEdges& edges) : map_(map), edges_(edges) {
    const geo::MapLayer* layer = map.layer(world::layer_id::kProvinces);
    const std::size_t features = layer != nullptr ? layer->features.size() : 0;
    owner_.assign(features, std::string());
    segments_of_.assign(features, {});
    border_.assign(edges.segments.size(), 0);
    for (std::uint32_t i = 0; i < edges.segments.size(); ++i) {
        const SharedSegment& s = edges.segments[i];
        if (s.left < features) segments_of_[s.left].push_back(i);
        if (s.right < features && s.right != s.left) segments_of_[s.right].push_back(i);
    }
}

bool PoliticalMap::differs(std::size_t i) const {
    const SharedSegment& s = edges_.segments[i];
    if (s.left >= owner_.size() || s.right >= owner_.size()) return false;
    const std::string& a = owner_[s.left];
    const std::string& b = owner_[s.right];
    return a != b;  // equal covers two provinces without holder
}

void PoliticalMap::rebuild(const world::Campaign* campaign) {
    std::fill(owner_.begin(), owner_.end(), std::string());
    if (campaign != nullptr) {
        for (const world::ProvinceRecord& p : map_.provinces) {
            if (p.feature >= owner_.size()) continue;
            if (const world::ProvinceState* s = campaign->state(p.id); s != nullptr && campaign->nation(s->owner) != nullptr) {
                owner_[p.feature] = s->owner;
            }
        }
    }
    for (std::size_t i = 0; i < border_.size(); ++i) border_[i] = differs(i) ? 1 : 0;
    refresh_vertices();
}

// Only copies the segments already decided; the decisions themselves are
// local to the provinces that changed (set_owner).
void PoliticalMap::refresh_vertices() {
    vertices_.clear();
    for (std::size_t i = 0; i < border_.size(); ++i) {
        if (!border_[i]) continue;
        vertices_.push_back(edges_.segments[i].a);
        vertices_.push_back(edges_.segments[i].b);
    }
}

PoliticalMap::Change PoliticalMap::set_owner(world::Campaign& campaign, std::string_view province_id, std::string_view tag) {
    Change change;
    const world::ProvinceRecord* p = map_.province(std::string(province_id));
    if (p == nullptr || p->feature >= owner_.size()) {
        change.error = "no province '" + std::string(province_id) + "'";
        return change;
    }
    if (!tag.empty() && campaign.nation(tag) == nullptr) {
        change.error = "no nation '" + std::string(tag) + "' in the campaign";
        return change;
    }
    world::ProvinceState& state = campaign.provinces[p->id];
    change.feature = p->feature;
    change.before = owner_[p->feature];
    change.after = std::string(tag);
    state.owner = change.after;
    // Keep the province coherent: a holder is not its own claimant or controller.
    state.claims.erase(std::remove(state.claims.begin(), state.claims.end(), state.owner), state.claims.end());
    if (state.controller == state.owner) state.controller.clear();
    if (state.owner.empty()) {
        if (state.attribution == "attributed" || state.attribution == "uncertain") state.attribution = "unresolved";
    } else if (state.attribution != "attributed" && state.attribution != "uncertain") {
        state.attribution = "attributed";
    }
    state.notes = "Titolare cambiato in questa sessione (strumento di sviluppo, non salvato).";
    owner_[p->feature] = change.after;
    for (const std::uint32_t i : segments_of_[p->feature]) {
        ++change.segments_rechecked;
        const char now = differs(i) ? 1 : 0;
        if (now != border_[i]) ++change.borders_changed;
        border_[i] = now;
    }
    refresh_vertices();
    change.ok = true;
    return change;
}

const std::string& PoliticalMap::owner_of_feature(std::uint32_t feature) const {
    return feature < owner_.size() ? owner_[feature] : kNobody;
}

std::vector<std::uint32_t> PoliticalMap::features_of(std::string_view tag) const {
    std::vector<std::uint32_t> out;
    if (tag.empty()) return out;
    for (std::uint32_t f = 0; f < owner_.size(); ++f) {
        if (owner_[f] == tag) out.push_back(f);
    }
    return out;
}

std::vector<geo::LonLat> PoliticalMap::outline_of(std::string_view tag) const {
    std::vector<geo::LonLat> out;
    if (tag.empty()) return out;
    for (std::size_t i = 0; i < edges_.segments.size(); ++i) {
        const SharedSegment& s = edges_.segments[i];
        if (s.left >= owner_.size() || s.right >= owner_.size()) continue;
        if ((owner_[s.left] == tag) != (owner_[s.right] == tag)) {
            out.push_back(s.a);
            out.push_back(s.b);
        }
    }
    return out;
}

std::vector<std::vector<std::uint32_t>> PoliticalMap::parts_of(std::string_view tag) const {
    std::vector<std::vector<std::uint32_t>> parts;
    const std::vector<std::uint32_t> held = features_of(tag);
    std::vector<char> seen(owner_.size(), 0);
    for (const std::uint32_t start : held) {
        if (seen[start]) continue;
        std::vector<std::uint32_t> part{start}, stack{start};
        seen[start] = 1;
        while (!stack.empty()) {
            const std::uint32_t f = stack.back();
            stack.pop_back();
            if (f >= edges_.neighbours.size()) continue;
            for (const std::uint32_t n : edges_.neighbours[f]) {
                if (n < owner_.size() && !seen[n] && owner_[n] == tag) {
                    seen[n] = 1;
                    part.push_back(n);
                    stack.push_back(n);
                }
            }
        }
        std::sort(part.begin(), part.end());
        parts.push_back(std::move(part));
    }
    std::stable_sort(parts.begin(), parts.end(), [](const auto& a, const auto& b) { return a.size() > b.size(); });
    return parts;
}

}  // namespace aeternum::game
