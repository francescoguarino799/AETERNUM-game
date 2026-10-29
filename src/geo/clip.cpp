#include "geo/clip.hpp"

// <iterator> must precede Clipper2 1.5.4, which uses std::back_inserter
// without including it (see cmake/AeternumDependencies.cmake).
#include <cmath>
#include <iterator>
#include <clipper2/clipper.h>

#include "geo/geometry.hpp"

namespace aeternum::geo {

namespace {

using Clipper2Lib::PathD;
using Clipper2Lib::PathsD;
using Clipper2Lib::PointD;
using Clipper2Lib::PolyPathD;
using Clipper2Lib::PolyTreeD;

PathD to_path(const Ring& ring) {
    PathD path;
    path.reserve(ring.size());
    for (const LonLat& p : ring) path.emplace_back(p.lon, p.lat);
    return path;
}

Ring to_ring(const PathD& path) {
    Ring ring;
    ring.reserve(path.size());
    for (const PointD& p : path) ring.push_back(LonLat{p.x, p.y});
    return ring;
}

PathsD to_paths(const MultiPolygon& polygons) {
    PathsD paths;
    for (const Polygon& polygon : polygons) {
        paths.push_back(to_path(polygon.outer));
        for (const Ring& hole : polygon.holes) paths.push_back(to_path(hole));
    }
    return paths;
}

// Outer paths at even depth own the holes directly below them; islands inside
// holes start a new polygon.
void collect(const PolyPathD& node, MultiPolygon& out) {
    for (const auto& child : node) {
        Polygon polygon;
        polygon.outer = to_ring(child->Polygon());
        for (const auto& hole : *child) {
            polygon.holes.push_back(to_ring(hole->Polygon()));
            collect(*hole, out);
        }
        normalize_orientation(polygon);
        if (polygon.outer.size() >= 3) out.push_back(std::move(polygon));
    }
}

MultiPolygon run(Clipper2Lib::ClipType type, const MultiPolygon& subject, const MultiPolygon& clip) {
    PolyTreeD tree;
    // Positive fill relies on normalized orientation (outer CCW, holes CW);
    // NonZero tolerates the overlapping outer rings that unions must merge.
    Clipper2Lib::BooleanOp(type, Clipper2Lib::FillRule::NonZero, to_paths(subject), to_paths(clip), tree,
                           kClipPrecision);
    MultiPolygon out;
    collect(tree, out);
    return out;
}

}  // namespace

MultiPolygon clip_union(const MultiPolygon& polygons) {
    return run(Clipper2Lib::ClipType::Union, polygons, {});
}

MultiPolygon clip_intersection(const MultiPolygon& subject, const MultiPolygon& clip) {
    return run(Clipper2Lib::ClipType::Intersection, subject, clip);
}

MultiPolygon clip_difference(const MultiPolygon& subject, const MultiPolygon& clip) {
    return run(Clipper2Lib::ClipType::Difference, subject, clip);
}

MultiPolygon clip_offset(const MultiPolygon& polygons, double delta) {
    const PathsD grown = Clipper2Lib::InflatePaths(to_paths(polygons), delta, Clipper2Lib::JoinType::Miter,
                                                   Clipper2Lib::EndType::Polygon, 2.0, kClipPrecision);
    // InflatePaths returns flat paths; a union rebuilds the hole structure.
    PolyTreeD tree;
    Clipper2Lib::BooleanOp(Clipper2Lib::ClipType::Union, Clipper2Lib::FillRule::NonZero, grown, PathsD{}, tree,
                           kClipPrecision);
    MultiPolygon out;
    collect(tree, out);
    return out;
}

MultiPolygon clip_difference_tiled(const MultiPolygon& subject, const MultiPolygon& clip, double tile_deg) {
    MultiPolygon out;
    if (subject.empty()) return out;
    const Bounds box = bounds_of(subject);
    std::vector<Bounds> subject_boxes, clip_boxes;
    for (const Polygon& p : subject) subject_boxes.push_back(bounds_of(p));
    for (const Polygon& p : clip) clip_boxes.push_back(bounds_of(p));
    for (double x = std::floor(box.min_lon / tile_deg) * tile_deg; x < box.max_lon; x += tile_deg) {
        for (double y = std::floor(box.min_lat / tile_deg) * tile_deg; y < box.max_lat; y += tile_deg) {
            const Bounds tile{x, y, x + tile_deg, y + tile_deg};
            MultiPolygon sub, cut;
            for (std::size_t i = 0; i < subject.size(); ++i) {
                if (subject_boxes[i].intersects(tile)) sub.push_back(subject[i]);
            }
            if (sub.empty()) continue;
            for (std::size_t i = 0; i < clip.size(); ++i) {
                if (clip_boxes[i].intersects(tile)) cut.push_back(clip[i]);
            }
            const MultiPolygon part = clip_intersection(sub, rectangle(tile.min_lon, tile.min_lat, tile.max_lon, tile.max_lat));
            if (part.empty()) continue;
            for (Polygon& p : cut.empty() ? MultiPolygon(part) : clip_difference(part, cut)) out.push_back(std::move(p));
        }
    }
    return out;
}

MultiPolygon rectangle(double min_lon, double min_lat, double max_lon, double max_lat) {
    Polygon p;
    p.outer = {{min_lon, min_lat}, {max_lon, min_lat}, {max_lon, max_lat}, {min_lon, max_lat}};
    return {p};
}

MultiPolygon translate(const MultiPolygon& polygons, double dlon, double dlat) {
    MultiPolygon out = polygons;
    for (Polygon& polygon : out) {
        for (LonLat& p : polygon.outer) p = {p.lon + dlon, p.lat + dlat};
        for (Ring& hole : polygon.holes) {
            for (LonLat& p : hole) p = {p.lon + dlon, p.lat + dlat};
        }
    }
    return out;
}

}  // namespace aeternum::geo
