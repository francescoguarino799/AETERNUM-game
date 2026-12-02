#include "game/map_legibility.hpp"

#include <algorithm>
#include <cmath>

namespace aeternum::game {

bool boxes_overlap(const ScreenBox& a, const ScreenBox& b) {
    return a.x1 > a.x0 && a.y1 > a.y0 && b.x1 > b.x0 && b.y1 > b.y0 && a.x0 < b.x1 && a.x1 > b.x0 && a.y0 < b.y1 && a.y1 > b.y0;
}

void BoxIndex::add(const ScreenBox& b) {
    if (!(b.x1 > b.x0 && b.y1 > b.y0)) return;
    const std::size_t i = boxes_.size();
    boxes_.push_back(b);
    const int cx0 = static_cast<int>(std::floor(b.x0 / cell_)), cx1 = static_cast<int>(std::floor(b.x1 / cell_));
    const int cy0 = static_cast<int>(std::floor(b.y0 / cell_)), cy1 = static_cast<int>(std::floor(b.y1 / cell_));
    for (int cx = cx0; cx <= cx1; ++cx)
        for (int cy = cy0; cy <= cy1; ++cy) cells_[key(cx, cy)].push_back(i);
}

void BoxIndex::query(const ScreenBox& b, std::vector<std::size_t>& out) const {
    out.clear();
    if (!(b.x1 > b.x0 && b.y1 > b.y0)) return;
    const int cx0 = static_cast<int>(std::floor(b.x0 / cell_)), cx1 = static_cast<int>(std::floor(b.x1 / cell_));
    const int cy0 = static_cast<int>(std::floor(b.y0 / cell_)), cy1 = static_cast<int>(std::floor(b.y1 / cell_));
    for (int cx = cx0; cx <= cx1; ++cx)
        for (int cy = cy0; cy <= cy1; ++cy) {
            const auto it = cells_.find(key(cx, cy));
            if (it == cells_.end()) continue;
            for (const std::size_t i : it->second)
                if (boxes_overlap(b, boxes_[i])) out.push_back(i);
        }
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
}

bool BoxIndex::hits(const ScreenBox& b) const {
    std::vector<std::size_t> found;
    query(b, found);
    return !found.empty();
}

ScreenBox fitted_box(const FitRequest& r, const Fit& f) {
    const float x = r.x + f.dx, y = r.y + f.dy;
    ScreenBox out{x + r.scaled.x0 * f.scale, y + r.scaled.y0 * f.scale - r.top_fixed, x + r.scaled.x1 * f.scale, y + r.scaled.y1 * f.scale};
    if (r.fixed.x1 > r.fixed.x0) {
        // The plate stands under the scaled part: it follows its bottom, not the anchor.
        const float drop = r.scaled.y1 * (f.scale - 1.0f);
        out.x0 = std::min(out.x0, x + r.fixed.x0);
        out.x1 = std::max(out.x1, x + r.fixed.x1);
        out.y0 = std::min(out.y0, y + drop + r.fixed.y0);
        out.y1 = std::max(out.y1, y + drop + r.fixed.y1);
    }
    return out;
}

Fit fit_clear(const FitRequest& r, const BoxIndex& blockers, const FitRules& rules, const std::function<bool(const ScreenBox&, float, float)>& allowed) {
    const std::vector<float> scales = rules.scales.empty() ? std::vector<float>{1.0f} : rules.scales;
    const auto padded = [&](ScreenBox b) {
        b.x0 -= rules.pad, b.y0 -= rules.pad, b.x1 += rules.pad, b.y1 += rules.pad;
        return b;
    };
    const auto free_at = [&](const Fit& f) {
        const ScreenBox box = fitted_box(r, f);
        if (blockers.hits(padded(box))) return false;
        return !allowed || allowed(box, r.x + f.dx, r.y + f.dy);
    };
    for (const float s : scales)
        if (const Fit f{0, 0, s, true}; free_at(f)) return f;
    if (rules.max_shift > 0) {
        std::vector<std::size_t> hit;
        for (const float s : scales) {
            const Fit here{0, 0, s, true};
            const ScreenBox box = fitted_box(r, here);
            blockers.query(padded(box), hit);
            struct Candidate {
                float dx, dy, d2;
            };
            std::vector<Candidate> candidates;
            for (const std::size_t i : hit) {
                const ScreenBox& b = blockers.boxes()[i];
                const float p = rules.pad + 0.5f;
                for (const auto& [dx, dy] : {std::pair{0.0f, b.y1 + p - box.y0}, std::pair{0.0f, b.y0 - p - box.y1},
                                             std::pair{b.x0 - p - box.x1, 0.0f}, std::pair{b.x1 + p - box.x0, 0.0f}}) {
                    const float d2 = dx * dx + dy * dy;
                    if (d2 <= rules.max_shift * rules.max_shift) candidates.push_back({dx, dy, d2});
                }
            }
            std::stable_sort(candidates.begin(), candidates.end(), [](const Candidate& a, const Candidate& b) { return a.d2 < b.d2; });
            for (const Candidate& c : candidates)
                if (const Fit f{c.dx, c.dy, s, true}; free_at(f)) return f;
        }
    }
    return Fit{0, 0, scales.back(), false};
}

std::vector<std::vector<std::size_t>> cluster_overlapping(const std::vector<ClusterItem>& items) {
    std::vector<std::size_t> order(items.size());
    for (std::size_t i = 0; i < order.size(); ++i) order[i] = i;
    std::sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) {
        if (items[a].men != items[b].men) return items[a].men > items[b].men;
        return items[a].id < items[b].id;
    });
    std::vector<std::vector<std::size_t>> groups;
    BoxIndex leaders;
    std::vector<std::size_t> leader_group;  // leaders' box index -> group
    std::vector<std::size_t> hit;
    for (const std::size_t i : order) {
        const ClusterItem& it = items[i];
        bool joined = false;
        if (!it.alone) {
            leaders.query(it.box, hit);
            for (const std::size_t h : hit) {
                std::vector<std::size_t>& g = groups[leader_group[h]];
                const ClusterItem& lead = items[g.front()];
                if (lead.alone || lead.owner != it.owner) continue;
                g.push_back(i);
                joined = true;
                break;
            }
        }
        if (joined) continue;
        groups.push_back({i});
        if (it.box.x1 > it.box.x0 && it.box.y1 > it.box.y0) {
            leaders.add(it.box);
            leader_group.push_back(groups.size() - 1);
        }
    }
    std::sort(groups.begin(), groups.end(), [&](const auto& a, const auto& b) { return items[a.front()].id < items[b.front()].id; });
    return groups;
}

}  // namespace aeternum::game
