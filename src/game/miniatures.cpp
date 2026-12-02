#include "game/miniatures.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <numbers>

#include <nlohmann/json.hpp>

#define CGLTF_IMPLEMENTATION
#include "cgltf.h"
#include "stb_image.h"  // implementation in heraldry/heraldry.cpp

namespace aeternum::game {

using json = nlohmann::json;

namespace {

constexpr float kPi = std::numbers::pi_v<float>;

struct V3 {
    float x = 0, y = 0, z = 0;
};
V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
V3 operator-(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
V3 operator*(V3 a, float k) { return {a.x * k, a.y * k, a.z * k}; }
float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
V3 cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
V3 norm(V3 a) {
    const float l = std::sqrt(dot(a, a));
    return l > 1e-9f ? a * (1.0f / l) : V3{0, 1, 0};
}

// Affine transform: 3x3 (rows) and a translation.
struct Xf {
    std::array<float, 9> m{1, 0, 0, 0, 1, 0, 0, 0, 1};
    V3 t{};
    [[nodiscard]] V3 point(V3 p) const {
        return {m[0] * p.x + m[1] * p.y + m[2] * p.z + t.x, m[3] * p.x + m[4] * p.y + m[5] * p.z + t.y, m[6] * p.x + m[7] * p.y + m[8] * p.z + t.z};
    }
    // Normals go through the cofactor matrix (inverse transpose up to the determinant).
    [[nodiscard]] V3 normal(V3 n) const {
        const auto& a = m;
        const std::array<float, 9> c = {a[4] * a[8] - a[5] * a[7], a[5] * a[6] - a[3] * a[8], a[3] * a[7] - a[4] * a[6],
                                        a[2] * a[7] - a[1] * a[8], a[0] * a[8] - a[2] * a[6], a[1] * a[6] - a[0] * a[7],
                                        a[1] * a[5] - a[2] * a[4], a[2] * a[3] - a[0] * a[5], a[0] * a[4] - a[1] * a[3]};
        return norm({c[0] * n.x + c[1] * n.y + c[2] * n.z, c[3] * n.x + c[4] * n.y + c[5] * n.z, c[6] * n.x + c[7] * n.y + c[8] * n.z});
    }
};
Xf at(V3 t) {
    Xf x;
    x.t = t;
    return x;
}
Xf scaled(V3 s, V3 t = {}) {
    Xf x;
    x.m = {s.x, 0, 0, 0, s.y, 0, 0, 0, s.z};
    x.t = t;
    return x;
}
// Rotation about an axis (radians), then a translation.
Xf rotation(V3 axis, float angle, V3 t = {}) {
    axis = norm(axis);
    const float c = std::cos(angle), s = std::sin(angle), k = 1 - c;
    Xf x;
    x.m = {c + axis.x * axis.x * k,          axis.x * axis.y * k - axis.z * s, axis.x * axis.z * k + axis.y * s,
           axis.y * axis.x * k + axis.z * s, c + axis.y * axis.y * k,          axis.y * axis.z * k - axis.x * s,
           axis.z * axis.x * k - axis.y * s, axis.z * axis.y * k + axis.x * s, c + axis.z * axis.z * k};
    x.t = t;
    return x;
}
// Basis whose y axis points from a to b (for tubes).
Xf along(V3 a, V3 b) {
    const V3 y = norm(b - a);
    const V3 ref = std::abs(y.y) < 0.95f ? V3{0, 1, 0} : V3{1, 0, 0};
    const V3 x = norm(cross(ref, y));
    const V3 z = cross(x, y);
    Xf f;
    f.m = {x.x, y.x, z.x, x.y, y.y, z.y, x.z, y.z, z.z};
    f.t = a;
    return f;
}

// Builds a figure part by part; one primitive per material, in the order the
// materials are first used (the same for every detail level).
class Builder {
public:
    explicit Builder(int detail) : segs_(detail == 0 ? 18 : 8), rings_(detail == 0 ? 12 : 5) {}

    int material(const std::string& name, std::array<float, 3> c, float metallic, float roughness, bool tint = false) {
        for (std::size_t i = 0; i < mesh_.materials.size(); ++i)
            if (mesh_.materials[i].name == name) return static_cast<int>(i);
        MiniMaterial m;
        m.name = name;
        m.color = {c[0], c[1], c[2], 1};
        m.metallic = metallic;
        m.roughness = roughness;
        m.tint = tint;
        mesh_.materials.push_back(m);
        MiniPrimitive p;
        p.material = static_cast<int>(mesh_.materials.size() - 1);
        mesh_.primitives.push_back(p);
        return p.material;
    }

    // Surface of revolution of a profile (radius, height) given bottom to top.
    void lathe(int mat, const std::vector<std::pair<float, float>>& profile, const Xf& xf, bool caps = true) {
        MiniPrimitive& p = mesh_.primitives[static_cast<std::size_t>(mat)];
        const auto base = static_cast<std::uint32_t>(p.positions.size() / 3);
        const int n = static_cast<int>(profile.size());
        for (int i = 0; i < n; ++i) {
            const auto [r, y] = profile[static_cast<std::size_t>(i)];
            const auto& prev = profile[static_cast<std::size_t>(std::max(0, i - 1))];
            const auto& next = profile[static_cast<std::size_t>(std::min(n - 1, i + 1))];
            const float dr = next.first - prev.first, dy = next.second - prev.second;
            for (int k = 0; k <= segs_; ++k) {
                const float a = 2 * kPi * static_cast<float>(k) / static_cast<float>(segs_);
                const float c = std::cos(a), s = std::sin(a);
                push(p, xf.point({r * c, y, r * s}), xf.normal(norm({dy * c, -dr, dy * s})));
            }
        }
        const auto row = static_cast<std::uint32_t>(segs_ + 1);
        for (int i = 0; i + 1 < n; ++i)
            for (int k = 0; k < segs_; ++k) {
                const std::uint32_t a = base + static_cast<std::uint32_t>(i) * row + static_cast<std::uint32_t>(k), b = a + 1, c = a + row, d = c + 1;
                p.indices.insert(p.indices.end(), {a, c, b, b, c, d});
            }
        if (!caps) return;
        for (const bool top : {false, true}) {
            const auto [r, y] = top ? profile.back() : profile.front();
            if (r <= 1e-5f) continue;
            const auto centre = static_cast<std::uint32_t>(p.positions.size() / 3);
            const V3 n_cap = xf.normal({0, top ? 1.0f : -1.0f, 0});
            push(p, xf.point({0, y, 0}), n_cap);
            for (int k = 0; k <= segs_; ++k) {
                const float a = 2 * kPi * static_cast<float>(k) / static_cast<float>(segs_);
                push(p, xf.point({r * std::cos(a), y, r * std::sin(a)}), n_cap);
            }
            for (int k = 0; k < segs_; ++k) p.indices.insert(p.indices.end(), {centre, centre + 1 + static_cast<std::uint32_t>(k), centre + 2 + static_cast<std::uint32_t>(k)});
        }
    }

    void tube(int mat, V3 a, V3 b, float ra, float rb, bool caps = true) {
        const float len = std::sqrt(dot(b - a, b - a));
        lathe(mat, {{ra, 0}, {rb, len}}, along(a, b), caps);
    }

    void ellipsoid(int mat, V3 c, V3 r, const Xf& rot = {}) {
        MiniPrimitive& p = mesh_.primitives[static_cast<std::size_t>(mat)];
        const auto base = static_cast<std::uint32_t>(p.positions.size() / 3);
        for (int i = 0; i <= rings_; ++i) {
            const float phi = kPi * static_cast<float>(i) / static_cast<float>(rings_);
            for (int k = 0; k <= segs_; ++k) {
                const float th = 2 * kPi * static_cast<float>(k) / static_cast<float>(segs_);
                const V3 u{std::sin(phi) * std::cos(th), std::cos(phi), std::sin(phi) * std::sin(th)};
                const V3 local{u.x * r.x, u.y * r.y, u.z * r.z};
                push(p, rot.point(local) + c, rot.normal(norm({u.x / r.x, u.y / r.y, u.z / r.z})));
            }
        }
        const auto row = static_cast<std::uint32_t>(segs_ + 1);
        for (int i = 0; i < rings_; ++i)
            for (int k = 0; k < segs_; ++k) {
                const std::uint32_t a = base + static_cast<std::uint32_t>(i) * row + static_cast<std::uint32_t>(k), b = a + 1, c2 = a + row, d = c2 + 1;
                p.indices.insert(p.indices.end(), {a, c2, b, b, c2, d});
            }
    }

    void box(int mat, V3 c, V3 h, const Xf& rot = {}) {
        static const V3 normals[6] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
        MiniPrimitive& p = mesh_.primitives[static_cast<std::size_t>(mat)];
        for (const V3& n : normals) {
            const V3 u = std::abs(n.y) > 0.5f ? V3{1, 0, 0} : V3{0, 1, 0};
            const V3 v = cross(n, u);
            const auto base = static_cast<std::uint32_t>(p.positions.size() / 3);
            for (const auto& [su, sv] : {std::pair{-1.0f, -1.0f}, std::pair{1.0f, -1.0f}, std::pair{1.0f, 1.0f}, std::pair{-1.0f, 1.0f}}) {
                const V3 local = n + u * su + v * sv;
                push(p, rot.point({local.x * h.x, local.y * h.y, local.z * h.z}) + c, rot.normal(n));
            }
            p.indices.insert(p.indices.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
        }
    }

    // A flat shape (polygon in local x-y, star-shaped around its centroid) given thickness along z.
    void prism(int mat, const std::vector<std::pair<float, float>>& poly, float thickness, const Xf& xf) {
        MiniPrimitive& p = mesh_.primitives[static_cast<std::size_t>(mat)];
        float cx = 0, cy = 0;
        for (const auto& [x, y] : poly) cx += x, cy += y;
        cx /= static_cast<float>(poly.size());
        cy /= static_cast<float>(poly.size());
        const float h = thickness * 0.5f;
        for (const float side : {1.0f, -1.0f}) {
            const auto centre = static_cast<std::uint32_t>(p.positions.size() / 3);
            const V3 n = xf.normal({0, 0, side});
            push(p, xf.point({cx, cy, side * h}), n);
            for (const auto& [x, y] : poly) push(p, xf.point({x, y, side * h}), n);
            const auto count = static_cast<std::uint32_t>(poly.size());
            for (std::uint32_t k = 0; k < count; ++k) p.indices.insert(p.indices.end(), {centre, centre + 1 + k, centre + 1 + (k + 1) % count});
        }
        for (std::size_t k = 0; k < poly.size(); ++k) {
            const auto [x0, y0] = poly[k];
            const auto [x1, y1] = poly[(k + 1) % poly.size()];
            const V3 n = xf.normal(norm({y1 - y0, -(x1 - x0), 0}));
            const auto base = static_cast<std::uint32_t>(p.positions.size() / 3);
            push(p, xf.point({x0, y0, h}), n);
            push(p, xf.point({x1, y1, h}), n);
            push(p, xf.point({x1, y1, -h}), n);
            push(p, xf.point({x0, y0, -h}), n);
            p.indices.insert(p.indices.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
        }
    }

    // An open elliptical skirt (a horse's trapper), from ring 0 down to ring 1.
    void skirt(int mat, V3 c, float y0, float rx0, float rz0, float y1, float rx1, float rz1) {
        MiniPrimitive& p = mesh_.primitives[static_cast<std::size_t>(mat)];
        const auto base = static_cast<std::uint32_t>(p.positions.size() / 3);
        const int folds = segs_ * 2;
        for (const auto& [y, rx, rz] : {std::tuple{y0, rx0, rz0}, std::tuple{y1, rx1, rz1}}) {
            for (int k = 0; k <= folds; ++k) {
                const float a = 2 * kPi * static_cast<float>(k) / static_cast<float>(folds);
                // Folds of the cloth: the lower edge waves a little.
                const float wave = y == y1 ? 1.0f + 0.035f * std::sin(a * 9) : 1.0f;
                push(p, c + V3{rx * wave * std::cos(a), y, rz * wave * std::sin(a)}, norm({std::cos(a) / rx, 0.15f, std::sin(a) / rz}));
            }
        }
        const auto row = static_cast<std::uint32_t>(folds + 1);
        for (int k = 0; k < folds; ++k) {
            const std::uint32_t a = base + static_cast<std::uint32_t>(k), b = a + 1, c2 = a + row, d = c2 + 1;
            p.indices.insert(p.indices.end(), {a, c2, b, b, c2, d});
        }
    }

    MiniMesh take() {
        MiniMesh m = std::move(mesh_);
        mesh_ = {};
        return m;
    }

private:
    static void push(MiniPrimitive& p, V3 pos, V3 n) {
        p.positions.insert(p.positions.end(), {pos.x, pos.y, pos.z});
        p.normals.insert(p.normals.end(), {n.x, n.y, n.z});
    }
    int segs_, rings_;
    MiniMesh mesh_;
};

// The palette of the miniatures: dyed cloth takes the nation's colour; metals
// and leather are those of the 1440s, without fantasy colours.
struct Palette {
    int cloth, hose, mail, steel, leather, wood, skin, hair, coat, brass, iron;
    explicit Palette(Builder& b)
        : cloth(b.material("tunica (colore dello Stato)", {0.72f, 0.70f, 0.66f}, 0.0f, 0.88f, true)),
          hose(b.material("calze", {0.17f, 0.15f, 0.13f}, 0.0f, 0.9f)),
          mail(b.material("maglia", {0.40f, 0.41f, 0.43f}, 0.85f, 0.55f)),
          steel(b.material("acciaio", {0.62f, 0.63f, 0.66f}, 1.0f, 0.3f)),
          leather(b.material("cuoio", {0.29f, 0.18f, 0.10f}, 0.0f, 0.7f)),
          wood(b.material("legno", {0.40f, 0.27f, 0.15f}, 0.0f, 0.75f)),
          skin(b.material("pelle", {0.76f, 0.56f, 0.44f}, 0.0f, 0.65f)),
          hair(b.material("crine", {0.08f, 0.06f, 0.05f}, 0.0f, 0.8f)),
          coat(b.material("manto", {0.45f, 0.29f, 0.17f}, 0.0f, 0.55f)),
          brass(b.material("ottone", {0.74f, 0.57f, 0.27f}, 0.9f, 0.35f)),
          iron(b.material("ferro", {0.21f, 0.21f, 0.22f}, 0.9f, 0.5f)) {}
};

std::vector<std::pair<float, float>> heater(float w, float h) {
    // Heater shield: straight top, sides curving to a point.
    std::vector<std::pair<float, float>> pts;
    const float top = h * 0.5f;
    pts.emplace_back(-w * 0.5f, top);
    pts.emplace_back(w * 0.5f, top);
    for (int i = 1; i <= 8; ++i) {
        const float t = static_cast<float>(i) / 8.0f;
        pts.emplace_back(w * 0.5f * std::cos(t * kPi * 0.5f), top - h * t);
    }
    for (int i = 7; i >= 1; --i) {
        const float t = static_cast<float>(i) / 8.0f;
        pts.emplace_back(-w * 0.5f * std::cos(t * kPi * 0.5f), top - h * t);
    }
    return pts;
}

enum class Foot { Spearman, Bearer, Gunner };

// A foot soldier of the mid 15th century: hose and boots, mail skirt and
// sleeves, a padded jupon in the state's colour, kettle hat over a mail coif.
// Facing +z; the right hand is at -x.
void foot_soldier(Builder& b, const Palette& c, V3 o, Foot kind) {
    for (const float x : {-0.11f, 0.11f}) {
        b.tube(c.leather, o + V3{x, 0.0f, 0.02f}, o + V3{x, 0.15f, 0.0f}, 0.058f, 0.062f);
        b.box(c.leather, o + V3{x, 0.03f, 0.08f}, {0.045f, 0.03f, 0.085f});
        b.tube(c.hose, o + V3{x, 0.14f, 0.0f}, o + V3{x, 0.50f, 0.02f}, 0.058f, 0.072f);
        b.ellipsoid(c.hose, o + V3{x, 0.51f, 0.025f}, {0.07f, 0.07f, 0.07f});
        b.tube(c.hose, o + V3{x, 0.50f, 0.02f}, o + V3{x * 0.85f, 0.90f, 0.0f}, 0.074f, 0.092f);
    }
    // Mail skirt, then the jupon (oval in section), belt.
    b.lathe(c.mail, {{0.215f, 0.68f}, {0.19f, 0.78f}, {0.172f, 0.92f}, {0.165f, 1.0f}}, scaled({1, 1, 0.78f}, o));
    b.lathe(c.cloth, {{0.178f, 0.86f}, {0.175f, 0.98f}, {0.188f, 1.12f}, {0.205f, 1.26f}, {0.212f, 1.35f}, {0.17f, 1.43f}, {0.09f, 1.47f}}, scaled({1, 1, 0.74f}, o));
    // Vertical quilting of the jupon: thin raised seams.
    for (int i = -2; i <= 2; ++i) b.box(c.leather, o + V3{0.06f * static_cast<float>(i), 1.13f, 0.152f + 0.004f * std::abs(static_cast<float>(i))}, {0.004f, 0.2f, 0.004f});
    b.lathe(c.leather, {{0.182f, 0.955f}, {0.182f, 0.995f}}, scaled({1, 1, 0.76f}, o));
    b.box(c.brass, o + V3{0, 0.975f, 0.14f}, {0.025f, 0.022f, 0.01f});
    // Neck, coif, head, kettle hat.
    b.lathe(c.mail, {{0.115f, 1.40f}, {0.105f, 1.47f}, {0.088f, 1.55f}}, at(o));
    b.ellipsoid(c.skin, o + V3{0, 1.625f, 0.012f}, {0.088f, 0.108f, 0.098f});
    b.box(c.skin, o + V3{0, 1.6f, 0.105f}, {0.012f, 0.03f, 0.014f});  // nose
    b.lathe(c.mail, {{0.103f, 1.55f}, {0.104f, 1.63f}, {0.096f, 1.68f}}, at(o));
    if (kind == Foot::Gunner) {
        b.lathe(c.cloth, {{0.098f, 1.66f}, {0.10f, 1.70f}, {0.07f, 1.75f}, {0.0f, 1.76f}}, at(o));  // a cloth cap
    } else {
        b.lathe(c.steel, {{0.106f, 1.645f}, {0.104f, 1.69f}, {0.085f, 1.74f}, {0.05f, 1.765f}, {0.0f, 1.772f}}, at(o));
        b.lathe(c.steel, {{0.18f, 1.615f}, {0.15f, 1.628f}, {0.106f, 1.65f}}, at(o), false);  // brim
    }
    // Arms: sleeves of mail, hands.
    const V3 rs = o + V3{-0.215f, 1.37f, 0}, ls = o + V3{0.215f, 1.37f, 0};
    b.ellipsoid(c.mail, rs, {0.07f, 0.065f, 0.07f});
    b.ellipsoid(c.mail, ls, {0.07f, 0.065f, 0.07f});
    if (kind == Foot::Gunner) {  // both hands forward, on the gun's linstock
        b.tube(c.mail, rs, o + V3{-0.25f, 1.12f, 0.06f}, 0.055f, 0.05f);
        b.tube(c.mail, o + V3{-0.25f, 1.12f, 0.06f}, o + V3{-0.16f, 1.05f, 0.26f}, 0.048f, 0.04f);
        b.ellipsoid(c.skin, o + V3{-0.15f, 1.04f, 0.30f}, {0.042f, 0.042f, 0.042f});
        b.tube(c.mail, ls, o + V3{0.25f, 1.12f, 0.06f}, 0.055f, 0.05f);
        b.tube(c.mail, o + V3{0.25f, 1.12f, 0.06f}, o + V3{0.12f, 1.07f, 0.26f}, 0.048f, 0.04f);
        b.ellipsoid(c.skin, o + V3{0.11f, 1.06f, 0.30f}, {0.042f, 0.042f, 0.042f});
        b.tube(c.wood, o + V3{-0.15f, 1.04f, 0.30f}, o + V3{0.05f, 0.80f, 0.85f}, 0.012f, 0.012f);
        return;
    }
    // Right arm holds the shaft upright beside the body.
    b.tube(c.mail, rs, o + V3{-0.27f, 1.13f, 0.04f}, 0.055f, 0.05f);
    b.ellipsoid(c.mail, o + V3{-0.27f, 1.13f, 0.04f}, {0.05f, 0.05f, 0.05f});
    b.tube(c.mail, o + V3{-0.27f, 1.13f, 0.04f}, o + V3{-0.27f, 1.03f, 0.20f}, 0.048f, 0.04f);
    b.ellipsoid(c.skin, o + V3{-0.27f, 1.02f, 0.235f}, {0.043f, 0.046f, 0.043f});
    const float shaft = kind == Foot::Bearer ? 2.95f : 2.6f;
    b.tube(c.wood, o + V3{-0.27f, 0.0f, 0.24f}, o + V3{-0.27f, shaft, 0.235f}, 0.017f, 0.015f);
    if (kind == Foot::Spearman) {
        b.lathe(c.steel, {{0.022f, 0.0f}, {0.034f, 0.05f}, {0.0f, 0.24f}}, scaled({1, 1, 0.45f}, o + V3{-0.27f, shaft, 0.235f}));
        b.lathe(c.steel, {{0.02f, 0.0f}, {0.02f, 0.04f}}, at(o + V3{-0.27f, shaft - 0.02f, 0.235f}));
    } else {
        // Crossbar of the banner and its finial; the cloth is drawn by the game (banner rectangle).
        b.tube(c.wood, o + V3{-0.27f, shaft - 0.05f, 0.235f}, o + V3{0.80f, shaft - 0.05f, 0.235f}, 0.012f, 0.012f);
        b.lathe(c.brass, {{0.0f, 0.0f}, {0.028f, 0.05f}, {0.0f, 0.13f}}, at(o + V3{-0.27f, shaft, 0.235f}));
    }
    // Left arm bears the shield (the bearer keeps it slung).
    b.tube(c.mail, ls, o + V3{0.27f, 1.13f, 0.04f}, 0.055f, 0.05f);
    b.ellipsoid(c.mail, o + V3{0.27f, 1.13f, 0.04f}, {0.05f, 0.05f, 0.05f});
    b.tube(c.mail, o + V3{0.27f, 1.13f, 0.04f}, o + V3{0.22f, 1.06f, 0.20f}, 0.048f, 0.04f);
    b.ellipsoid(c.skin, o + V3{0.21f, 1.05f, 0.235f}, {0.043f, 0.046f, 0.043f});
    if (kind == Foot::Spearman) {
        const Xf shield = [&] {
            Xf r = rotation({0, 1, 0}, 0.38f, o + V3{0.31f, 1.04f, 0.17f});
            return r;
        }();
        b.prism(c.steel, heater(0.50f, 0.60f), 0.018f, shield);
        Xf face = shield;
        face.t = shield.point({0, 0, 0.012f});
        b.prism(c.cloth, heater(0.46f, 0.56f), 0.012f, face);
        b.ellipsoid(c.steel, shield.point({0, 0.04f, 0.025f}), {0.04f, 0.04f, 0.02f});  // boss
    }
}

// A man-at-arms in plate on a horse with a cloth trapper in the state's colour,
// lance upright with a pennon.
void horseman(Builder& b, const Palette& c) {
    // Horse (about 1.55 m at the withers, 2.4 m long), facing +z.
    b.ellipsoid(c.coat, {0, 1.22f, 0.0f}, {0.32f, 0.36f, 0.78f});
    b.ellipsoid(c.coat, {0, 1.26f, 0.55f}, {0.30f, 0.37f, 0.36f});
    b.ellipsoid(c.coat, {0, 1.28f, -0.58f}, {0.33f, 0.36f, 0.38f});
    // Neck rising from the chest, a head with skull, cheeks and muzzle pointing down and forward.
    b.tube(c.coat, {0, 1.36f, 0.68f}, {0, 1.96f, 1.0f}, 0.23f, 0.13f);
    b.ellipsoid(c.coat, {0, 1.98f, 1.06f}, {0.12f, 0.13f, 0.14f});
    b.ellipsoid(c.coat, {0, 1.86f, 1.24f}, {0.105f, 0.11f, 0.19f}, rotation({1, 0, 0}, 0.75f));
    b.ellipsoid(c.coat, {0, 1.72f, 1.40f}, {0.085f, 0.085f, 0.1f}, rotation({1, 0, 0}, 0.75f));
    b.ellipsoid(c.hair, {0, 1.68f, 1.46f}, {0.06f, 0.05f, 0.05f});
    for (const float x : {-0.055f, 0.055f}) {
        b.lathe(c.coat, {{0.032f, 0.0f}, {0.022f, 0.07f}, {0.0f, 0.13f}}, at({x, 2.06f, 1.02f}));
        b.ellipsoid(c.hair, {x * 1.6f, 1.95f, 1.16f}, {0.018f, 0.018f, 0.018f});  // eyes
    }
    b.box(c.hair, {0, 1.76f, 0.84f}, {0.035f, 0.22f, 0.12f}, rotation({1, 0, 0}, -0.55f));
    b.tube(c.leather, {0, 1.95f, 1.1f}, {0, 1.70f, 1.36f}, 0.112f, 0.09f, false);  // bridle band
    for (const float z : {0.58f, -0.6f})
        for (const float x : {-0.17f, 0.17f}) {
            b.tube(c.coat, {x, 1.12f, z}, {x, 0.60f, z + 0.04f}, 0.085f, 0.055f);
            b.tube(c.coat, {x, 0.60f, z + 0.04f}, {x, 0.09f, z}, 0.045f, 0.04f);
            b.tube(c.hair, {x, 0.0f, z}, {x, 0.09f, z}, 0.056f, 0.05f);
        }
    b.tube(c.hair, {0, 1.38f, -0.92f}, {0, 0.72f, -1.12f}, 0.07f, 0.03f);
    // Trapper, saddle, harness.
    b.skirt(c.cloth, {0, 0, -0.02f}, 1.47f, 0.35f, 0.88f, 0.86f, 0.40f, 0.98f);
    b.ellipsoid(c.cloth, {0, 1.46f, -0.02f}, {0.35f, 0.07f, 0.88f});
    b.box(c.leather, {0, 1.6f, -0.08f}, {0.2f, 0.08f, 0.26f});
    b.box(c.leather, {0, 1.68f, -0.32f}, {0.18f, 0.08f, 0.04f});
    b.tube(c.leather, {0, 1.82f, 1.25f}, {0.0f, 1.62f, 0.2f}, 0.012f, 0.012f, false);
    // Rider in plate: cuirass, faulds, legs along the flanks.
    b.lathe(c.steel, {{0.17f, 1.66f}, {0.18f, 1.80f}, {0.20f, 2.0f}, {0.21f, 2.12f}, {0.16f, 2.2f}, {0.08f, 2.24f}}, scaled({1, 1, 0.78f}, {0, 0, -0.05f}));
    b.lathe(c.cloth, {{0.22f, 1.60f}, {0.19f, 1.72f}, {0.185f, 1.80f}}, scaled({1, 1, 0.82f}, {0, 0, -0.05f}), false);
    for (const float s : {-1.0f, 1.0f}) {
        b.tube(c.steel, {s * 0.13f, 1.70f, -0.02f}, {s * 0.30f, 1.55f, 0.20f}, 0.085f, 0.07f);
        b.tube(c.steel, {s * 0.30f, 1.55f, 0.20f}, {s * 0.33f, 1.12f, 0.12f}, 0.06f, 0.05f);
        b.box(c.steel, {s * 0.33f, 1.08f, 0.18f}, {0.04f, 0.03f, 0.09f});
    }
    // Arms: lance in the right hand, reins and a shield on the left.
    const V3 rs{-0.22f, 2.13f, -0.05f}, ls{0.22f, 2.13f, -0.05f};
    b.ellipsoid(c.steel, rs, {0.085f, 0.08f, 0.085f});
    b.ellipsoid(c.steel, ls, {0.085f, 0.08f, 0.085f});
    b.tube(c.steel, rs, {-0.29f, 1.90f, 0.06f}, 0.06f, 0.055f);
    b.tube(c.steel, {-0.29f, 1.90f, 0.06f}, {-0.28f, 1.82f, 0.26f}, 0.05f, 0.045f);
    b.ellipsoid(c.steel, {-0.28f, 1.81f, 0.29f}, {0.05f, 0.05f, 0.05f});
    b.tube(c.wood, {-0.28f, 1.15f, 0.30f}, {-0.28f, 4.0f, 0.31f}, 0.026f, 0.018f);
    b.lathe(c.steel, {{0.07f, 0.0f}, {0.03f, 0.16f}}, at({-0.28f, 1.86f, 0.30f}));
    b.lathe(c.steel, {{0.02f, 0.0f}, {0.0f, 0.22f}}, at({-0.28f, 4.0f, 0.31f}));
    b.prism(c.cloth, {{0.0f, 0.0f}, {0.42f, -0.06f}, {0.0f, -0.18f}}, 0.006f, at({-0.27f, 3.92f, 0.31f}));
    b.tube(c.steel, ls, {0.28f, 1.92f, 0.05f}, 0.06f, 0.055f);
    b.tube(c.steel, {0.28f, 1.92f, 0.05f}, {0.16f, 1.84f, 0.30f}, 0.05f, 0.045f);
    b.ellipsoid(c.steel, {0.15f, 1.83f, 0.33f}, {0.05f, 0.05f, 0.05f});
    const Xf shield = rotation({0, 1, 0}, 0.55f, {0.33f, 1.95f, 0.02f});
    b.prism(c.steel, heater(0.40f, 0.46f), 0.016f, shield);
    Xf face = shield;
    face.t = shield.point({0, 0, 0.011f});
    b.prism(c.cloth, heater(0.37f, 0.43f), 0.01f, face);
    // Sallet with a tail, visor slit.
    b.ellipsoid(c.skin, {0, 2.36f, 0.0f}, {0.09f, 0.11f, 0.1f});
    b.lathe(c.steel, {{0.12f, 2.28f}, {0.125f, 2.38f}, {0.10f, 2.46f}, {0.05f, 2.5f}, {0.0f, 2.51f}}, scaled({1, 1, 1.15f}, {0, 0, -0.02f}));
    b.box(c.steel, {0, 2.31f, -0.15f}, {0.11f, 0.03f, 0.07f}, rotation({1, 0, 0}, 0.35f));
    b.box(c.iron, {0, 2.37f, 0.125f}, {0.08f, 0.008f, 0.01f});
}

void bombard(Builder& b, const Palette& c) {
    b.box(c.wood, {0, 0.32f, -0.15f}, {0.24f, 0.11f, 0.95f});
    b.box(c.wood, {0, 0.18f, -0.95f}, {0.2f, 0.09f, 0.25f});
    b.tube(c.iron, {0, 0.52f, -0.75f}, {0, 0.60f, 0.85f}, 0.19f, 0.16f);
    for (const float z : {-0.5f, -0.1f, 0.3f, 0.7f}) b.tube(c.iron, {0, 0.52f + (z + 0.75f) * 0.05f, z}, {0, 0.53f + (z + 0.75f) * 0.05f, z + 0.06f}, 0.205f, 0.2f);
    b.lathe(c.hair, {{0.13f, 0.0f}, {0.13f, 0.01f}}, rotation({1, 0, 0}, kPi * 0.5f, {0, 0.6f, 0.86f}));
    for (const float x : {-0.3f, 0.3f}) {
        const Xf wheel = rotation({0, 0, 1}, kPi * 0.5f, {x, 0.42f, -0.2f});
        b.lathe(c.wood, {{0.42f, -0.04f}, {0.42f, 0.04f}}, wheel);
        b.lathe(c.iron, {{0.08f, -0.06f}, {0.08f, 0.06f}}, wheel);
    }
    foot_soldier(b, c, {-0.75f, 0, -0.2f}, Foot::Gunner);
}

// --- the scenery of a siege (docs/military.md, "Battaglie e assedi sulla mappa") ----------------
// A city of the 1440s as a miniature: curtain walls with merlons, round corner towers with
// conical roofs, a gatehouse, a keep, a few houses; the camp's pavilion, a counterweight
// trebuchet, a siege tower. Metres, standing on y = 0, the front towards +z. The holder's
// flag on the keep and the besieger's canvas are dyed cloth (the state's colour).
struct StonePalette {
    int stone, dark_stone, roof, wood, canvas, cloth, leather, iron, plaster, soot;
    explicit StonePalette(Builder& b)
        : stone(b.material("pietra", {0.56f, 0.52f, 0.45f}, 0.0f, 0.92f)),
          dark_stone(b.material("pietra scura", {0.38f, 0.35f, 0.31f}, 0.0f, 0.95f)),
          roof(b.material("coppi", {0.52f, 0.25f, 0.15f}, 0.0f, 0.8f)),
          wood(b.material("legno", {0.40f, 0.27f, 0.15f}, 0.0f, 0.75f)),
          canvas(b.material("tela", {0.80f, 0.76f, 0.66f}, 0.0f, 0.95f)),
          cloth(b.material("drappo (colore dello Stato)", {0.72f, 0.70f, 0.66f}, 0.0f, 0.88f, true)),
          leather(b.material("cuoio", {0.29f, 0.18f, 0.10f}, 0.0f, 0.7f)),
          iron(b.material("ferro", {0.21f, 0.21f, 0.22f}, 0.9f, 0.5f)),
          plaster(b.material("intonaco", {0.74f, 0.68f, 0.56f}, 0.0f, 0.9f)),
          soot(b.material("fuliggine", {0.12f, 0.11f, 0.10f}, 0.0f, 1.0f)) {}
};

// A gabled roof over a box house: the triangle of the gable as a prism along z.
void house(Builder& b, const StonePalette& c, V3 at, float w, float h, float d, float yaw) {
    const Xf turn = rotation({0, 1, 0}, yaw, at);
    b.box(c.plaster, turn.point({0, h * 0.5f, 0}), {w * 0.5f, h * 0.5f, d * 0.5f}, rotation({0, 1, 0}, yaw));
    const Xf roof = rotation({0, 1, 0}, yaw, turn.point({0, h, 0}));
    b.prism(c.roof, {{-w * 0.58f, 0.0f}, {w * 0.58f, 0.0f}, {0.0f, w * 0.45f}}, d * 1.08f, roof);
}

void fortress(Builder& b, const StonePalette& c, int detail, bool breached) {
    constexpr float half = 4.0f, wall_h = 2.6f, thick = 0.25f;
    const float merlon_step = detail == 0 ? 0.55f : 0.0f;  // no merlons at the far level
    // Curtain walls, each side from tower to tower. The breach: the front-right stretch is down.
    struct Stretch {
        V3 a, b;
    };
    const Stretch sides[4] = {{{-half, 0, half}, {half, 0, half}}, {{half, 0, half}, {half, 0, -half}}, {{half, 0, -half}, {-half, 0, -half}},
                              {{-half, 0, -half}, {-half, 0, half}}};
    for (int s = 0; s < 4; ++s) {
        const V3 a = sides[s].a, e = sides[s].b;
        const V3 dir = norm(e - a);
        const float len = std::sqrt(dot(e - a, e - a));
        const float yaw = std::atan2(dir.x, dir.z);
        auto segment = [&](float t0, float t1, float height) {
            const V3 mid = a + dir * ((t0 + t1) * 0.5f);
            b.box(c.stone, {mid.x, height * 0.5f, mid.z}, {thick, height * 0.5f, (t1 - t0) * 0.5f}, rotation({0, 1, 0}, yaw));
            if (merlon_step > 0)
                for (float t = t0 + 0.3f; t + 0.15f < t1; t += merlon_step) {
                    const V3 m = a + dir * t;
                    b.box(c.stone, {m.x, height + 0.16f, m.z}, {thick * 0.9f, 0.16f, 0.14f}, rotation({0, 1, 0}, yaw));
                }
        };
        if (breached && s == 0) {
            // The gap and its rubble; the stones fallen outwards.
            segment(0.0f, len * 0.55f, wall_h);
            segment(len * 0.82f, len, wall_h);
            const V3 gap = a + dir * (len * 0.685f);
            b.box(c.dark_stone, {gap.x, 0.35f, gap.z + 0.5f}, {0.9f, 0.35f, 0.6f}, rotation({0, 1, 0}, 0.3f));
            b.box(c.stone, {gap.x - 0.5f, 0.2f, gap.z + 0.9f}, {0.4f, 0.2f, 0.3f}, rotation({0, 1, 0}, -0.5f));
            b.box(c.stone, {gap.x + 0.6f, 0.25f, gap.z + 0.7f}, {0.35f, 0.25f, 0.3f}, rotation({0, 1, 0}, 0.9f));
            b.box(c.soot, {gap.x - 1.4f, 1.6f, gap.z + thick + 0.01f}, {0.5f, 0.6f, 0.01f});
        } else if (s == 0) {
            // The gatehouse in the middle of the front wall, with its dark arch.
            segment(0.0f, len * 0.4f, wall_h);
            segment(len * 0.6f, len, wall_h);
            b.box(c.stone, {0, 1.7f, half}, {0.95f, 1.7f, 0.55f});
            b.box(c.soot, {0, 0.75f, half + 0.56f}, {0.42f, 0.75f, 0.01f});
            b.lathe(c.roof, {{1.05f, 3.4f}, {0.0f, 4.4f}}, scaled({1, 1, 0.65f}, {0, 0, half}));
        } else {
            segment(0.0f, len, wall_h);
        }
    }
    // Corner towers: round, a little taller than the walls, with conical roofs. Breached: the
    // front-right one has lost its top.
    for (const float x : {-half, half})
        for (const float z : {-half, half}) {
            const bool broken = breached && x > 0 && z > 0;
            const float h = broken ? 2.2f : 3.6f;
            b.lathe(c.stone, {{0.95f, 0.0f}, {0.88f, h}}, at({x, 0, z}));
            if (broken) {
                b.box(c.dark_stone, {x + 0.5f, 0.3f, z + 1.0f}, {0.5f, 0.3f, 0.4f}, rotation({0, 1, 0}, 0.6f));
                b.box(c.soot, {x, h - 0.4f, z + 0.89f}, {0.5f, 0.4f, 0.01f});
            } else {
                b.lathe(c.roof, {{1.05f, h}, {0.0f, h + 1.6f}}, at({x, 0, z}));
            }
        }
    // The keep and its flag (the holder's colour), the houses.
    b.box(c.stone, {-0.8f, 2.5f, -1.2f}, {1.1f, 2.5f, 1.1f});
    b.prism(c.roof, {{-1.3f, 0.0f}, {1.3f, 0.0f}, {0.0f, 1.3f}}, 2.4f, at({-0.8f, 5.0f, -1.2f}));
    b.tube(c.wood, {-0.8f, 6.0f, -1.2f}, {-0.8f, 7.4f, -1.2f}, 0.04f, 0.035f);
    b.box(c.cloth, {-0.35f, 7.05f, -1.2f}, {0.45f, 0.3f, 0.02f});
    house(b, c, {1.6f, 0, -1.6f}, 1.4f, 1.3f, 1.8f, 0.2f);
    house(b, c, {1.8f, 0, 1.3f}, 1.2f, 1.1f, 1.6f, -0.15f);
    house(b, c, {-2.0f, 0, 1.6f}, 1.3f, 1.2f, 1.5f, 1.4f);
    if (detail == 0) house(b, c, {0.2f, 0, 0.6f}, 1.0f, 1.0f, 1.3f, 0.6f);
}

void pavilion(Builder& b, const StonePalette& c) {
    // A round pavilion: canvas wall, a roof in the state's colour, a valance, a pole.
    b.lathe(c.canvas, {{1.0f, 0.0f}, {1.0f, 1.25f}}, at({}), false);
    b.lathe(c.cloth, {{1.12f, 1.2f}, {0.55f, 1.85f}, {0.0f, 2.45f}}, at({}), false);
    b.lathe(c.cloth, {{1.13f, 1.0f}, {1.12f, 1.22f}}, at({}), false);  // the scalloped valance
    b.tube(c.wood, {0, 2.3f, 0}, {0, 2.95f, 0}, 0.035f, 0.03f);
    b.ellipsoid(c.iron, {0, 2.97f, 0}, {0.06f, 0.06f, 0.06f});
    b.box(c.soot, {0, 0.6f, 1.0f}, {0.32f, 0.6f, 0.01f});  // the open door
    for (const float a : {0.5f, 2.2f, 3.8f, 5.3f}) b.tube(c.leather, {std::cos(a) * 1.0f, 1.2f, std::sin(a) * 1.0f}, {std::cos(a) * 1.7f, 0.0f, std::sin(a) * 1.7f}, 0.01f, 0.01f);
}

void trebuchet(Builder& b, const StonePalette& c) {
    // A counterweight trebuchet, at rest after a shot: the long arm up and forward (+z).
    for (const float x : {-0.7f, 0.7f}) {
        b.box(c.wood, {x, 0.15f, 0}, {0.12f, 0.12f, 1.8f});  // ground rails
        for (const float z : {-1.4f, 1.4f}) b.tube(c.wood, {x, 0.25f, z}, {x * 0.9f, 3.1f, 0}, 0.09f, 0.08f);  // the A-frame
        b.tube(c.wood, {x, 0.25f, 0}, {x * 0.9f, 3.1f, 0}, 0.08f, 0.08f);
    }
    for (const float z : {-1.6f, 0.0f, 1.6f}) b.box(c.wood, {0, 0.18f, z}, {0.82f, 0.1f, 0.1f});
    b.tube(c.iron, {-0.75f, 3.1f, 0}, {0.75f, 3.1f, 0}, 0.07f, 0.07f);  // axle
    const V3 pivot{0, 3.1f, 0};
    const V3 tip = pivot + V3{0, std::sin(1.05f), std::cos(1.05f)} * 4.2f, heel = pivot - V3{0, std::sin(1.05f), std::cos(1.05f)} * 1.3f;
    b.tube(c.wood, heel, tip, 0.14f, 0.07f);
    b.box(c.wood, heel - V3{0, 0.75f, 0}, {0.5f, 0.45f, 0.45f});  // counterweight box
    b.box(c.iron, heel - V3{0, 0.32f, 0}, {0.52f, 0.04f, 0.47f});
    b.tube(c.leather, tip, tip + V3{0, -1.6f, 0.2f}, 0.015f, 0.015f);  // the sling hanging
    b.ellipsoid(c.leather, tip + V3{0, -1.65f, 0.2f}, {0.12f, 0.08f, 0.12f});
}

void siege_tower(Builder& b, const StonePalette& c) {
    // Three storeys of planks narrowing upwards, raw hides on the front, four wheels,
    // the bridge raised at the top.
    constexpr float storey = 1.9f;
    for (int k = 0; k < 3; ++k) {
        const float half = 1.2f - 0.12f * static_cast<float>(k), y = storey * static_cast<float>(k);
        b.box(c.wood, {0, y + storey * 0.5f + 0.25f, 0}, {half, storey * 0.5f, half});
        b.box(c.leather, {0, y + storey * 0.5f + 0.25f, half + 0.03f}, {half * 0.95f, storey * 0.48f, 0.03f});  // hides
        b.box(c.wood, {0, y + 0.25f, 0}, {half + 0.08f, 0.06f, half + 0.08f});
    }
    const float top = storey * 3 + 0.25f;
    for (const float x : {-0.8f, -0.27f, 0.27f, 0.8f}) b.box(c.wood, {x, top + 0.25f, 0.85f}, {0.14f, 0.25f, 0.06f});  // breastwork
    b.box(c.wood, {0, top - 0.3f, 1.05f}, {0.7f, 0.9f, 0.05f}, rotation({1, 0, 0}, 0.12f));  // the bridge, raised
    for (const float x : {-1.25f, 1.25f})
        for (const float z : {-0.8f, 0.8f}) b.lathe(c.wood, {{0.32f, -0.06f}, {0.32f, 0.06f}}, rotation({0, 0, 1}, kPi * 0.5f, {x, 0.32f, z}));
}

MiniMesh build(const std::string& category, int detail) {
    Builder b(detail);
    if (category == "fortress" || category == "fortress_breached" || category == "tent" || category == "trebuchet" || category == "siege_tower") {
        const StonePalette c(b);
        if (category == "fortress") fortress(b, c, detail, false);
        else if (category == "fortress_breached") fortress(b, c, detail, true);
        else if (category == "tent") pavilion(b, c);
        else if (category == "trebuchet") trebuchet(b, c);
        else siege_tower(b, c);
        MiniMesh m = b.take();
        for (std::size_t i = m.primitives.size(); i-- > 0;)
            if (m.primitives[i].indices.empty()) {
                m.primitives.erase(m.primitives.begin() + static_cast<std::ptrdiff_t>(i));
                m.materials.erase(m.materials.begin() + static_cast<std::ptrdiff_t>(i));
            }
        for (std::size_t i = 0; i < m.primitives.size(); ++i) m.primitives[i].material = static_cast<int>(i);
        return m;
    }
    const Palette c(b);
    if (category == "infantry") foot_soldier(b, c, {}, Foot::Spearman);
    else if (category == "standard_bearer") foot_soldier(b, c, {}, Foot::Bearer);
    else if (category == "cavalry") horseman(b, c);
    else if (category == "artillery") bombard(b, c);
    MiniMesh m = b.take();
    // Materials no part of this figure used are dropped (with their primitives).
    for (std::size_t i = m.primitives.size(); i-- > 0;)
        if (m.primitives[i].indices.empty()) {
            m.primitives.erase(m.primitives.begin() + static_cast<std::ptrdiff_t>(i));
            m.materials.erase(m.materials.begin() + static_cast<std::ptrdiff_t>(i));
        }
    for (std::size_t i = 0; i < m.primitives.size(); ++i) m.primitives[i].material = static_cast<int>(i);
    return m;
}

}  // namespace

std::size_t MiniMesh::triangles() const {
    std::size_t n = 0;
    for (const MiniPrimitive& p : primitives) n += p.indices.size() / 3;
    return n;
}

std::array<float, 6> MiniMesh::bounds() const {
    std::array<float, 6> b{1e9f, 1e9f, 1e9f, -1e9f, -1e9f, -1e9f};
    for (const MiniPrimitive& p : primitives)
        for (std::size_t i = 0; i + 2 < p.positions.size(); i += 3)
            for (int k = 0; k < 3; ++k) {
                b[static_cast<std::size_t>(k)] = std::min(b[static_cast<std::size_t>(k)], p.positions[i + static_cast<std::size_t>(k)]);
                b[static_cast<std::size_t>(k + 3)] = std::max(b[static_cast<std::size_t>(k + 3)], p.positions[i + static_cast<std::size_t>(k)]);
            }
    return b;
}

const std::vector<std::string>& generated_categories() {
    static const std::vector<std::string> c = {"infantry", "cavalry", "standard_bearer", "artillery"};
    return c;
}

const std::vector<std::string>& generated_structures() {
    static const std::vector<std::string> c = {"fortress", "fortress_breached", "tent", "trebuchet", "siege_tower"};
    return c;
}

std::optional<MiniModel> generate_model(const std::string& category, int levels) {
    const auto& cats = generated_categories();
    const auto& structures = generated_structures();
    if ((std::find(cats.begin(), cats.end(), category) == cats.end() && std::find(structures.begin(), structures.end(), category) == structures.end()) ||
        levels < 1)
        return std::nullopt;
    MiniModel m;
    m.category = category;
    for (int d = 0; d < levels; ++d) m.lod.push_back(build(category, d));
    if (category == "standard_bearer") {
        m.has_banner = true;
        m.banner_origin = {-0.25f, 2.9f, 0.235f};
        m.banner_size = {1.05f, 0.78f};
    }
    return m;
}

// --- GLB writing ---------------------------------------------------------------------------

bool write_glb(const MiniModel& model, const std::filesystem::path& file, std::string& error) {
    if (model.lod.empty()) {
        error = "nessun livello di dettaglio";
        return false;
    }
    std::vector<std::uint8_t> bin;
    json views = json::array(), accessors = json::array(), meshes = json::array(), nodes = json::array(), materials = json::array();
    auto add_view = [&](const void* data, std::size_t bytes, int target) {
        while (bin.size() % 4 != 0) bin.push_back(0);
        const std::size_t offset = bin.size();
        bin.resize(offset + bytes);
        std::memcpy(bin.data() + offset, data, bytes);
        views.push_back({{"buffer", 0}, {"byteOffset", offset}, {"byteLength", bytes}, {"target", target}});
        return static_cast<int>(views.size() - 1);
    };
    for (const MiniMaterial& m : model.lod.front().materials) {
        json mat = {{"name", m.name},
                    {"pbrMetallicRoughness", {{"baseColorFactor", m.color}, {"metallicFactor", m.metallic}, {"roughnessFactor", m.roughness}}}};
        if (m.tint) mat["extras"] = {{"aeternum_tint", true}};
        materials.push_back(mat);
    }
    for (std::size_t level = 0; level < model.lod.size(); ++level) {
        const MiniMesh& mesh = model.lod[level];
        json prims = json::array();
        for (const MiniPrimitive& p : mesh.primitives) {
            if (p.indices.empty()) continue;
            std::array<float, 3> lo{1e9f, 1e9f, 1e9f}, hi{-1e9f, -1e9f, -1e9f};
            for (std::size_t i = 0; i + 2 < p.positions.size(); i += 3)
                for (std::size_t k = 0; k < 3; ++k) {
                    lo[k] = std::min(lo[k], p.positions[i + k]);
                    hi[k] = std::max(hi[k], p.positions[i + k]);
                }
            const int pv = add_view(p.positions.data(), p.positions.size() * sizeof(float), 34962);
            const int nv = add_view(p.normals.data(), p.normals.size() * sizeof(float), 34962);
            const int iv = add_view(p.indices.data(), p.indices.size() * sizeof(std::uint32_t), 34963);
            const std::size_t count = p.positions.size() / 3;
            accessors.push_back({{"bufferView", pv}, {"componentType", 5126}, {"count", count}, {"type", "VEC3"}, {"min", lo}, {"max", hi}});
            accessors.push_back({{"bufferView", nv}, {"componentType", 5126}, {"count", count}, {"type", "VEC3"}});
            accessors.push_back({{"bufferView", iv}, {"componentType", 5125}, {"count", p.indices.size()}, {"type", "SCALAR"}});
            const auto a = static_cast<int>(accessors.size());
            prims.push_back({{"attributes", {{"POSITION", a - 3}, {"NORMAL", a - 2}}}, {"indices", a - 1}, {"material", p.material}, {"mode", 4}});
        }
        meshes.push_back({{"name", model.category + "_lod" + std::to_string(level)}, {"primitives", prims}});
        nodes.push_back({{"name", "lod" + std::to_string(level)}, {"mesh", static_cast<int>(level)}});
    }
    json scene_nodes = json::array();
    scene_nodes.push_back(0);  // the scene shows the finest level; the others are listed for the game
    json extras = {{"aeternum", {{"category", model.category}, {"generator", "aeternum_models (docs/miniatures.md)"}}}};
    if (model.has_banner) extras["aeternum"]["banner"] = {{"origin", model.banner_origin}, {"size", model.banner_size}};
    while (bin.size() % 4 != 0) bin.push_back(0);
    const json doc = {{"asset", {{"version", "2.0"}, {"generator", "AETERNUM aeternum_models"}, {"extras", extras}}},
                      {"scene", 0},
                      {"scenes", json::array({{{"nodes", scene_nodes}}})},
                      {"nodes", nodes},
                      {"meshes", meshes},
                      {"materials", materials},
                      {"accessors", accessors},
                      {"bufferViews", views},
                      {"buffers", json::array({{{"byteLength", bin.size()}}})}};
    std::string text = doc.dump();
    while (text.size() % 4 != 0) text.push_back(' ');
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    if (!out) {
        error = "impossibile scrivere " + file.generic_string();
        return false;
    }
    auto u32 = [&](std::uint32_t v) { out.write(reinterpret_cast<const char*>(&v), 4); };
    const auto total = static_cast<std::uint32_t>(12 + 8 + text.size() + 8 + bin.size());
    u32(0x46546C67);  // "glTF"
    u32(2);
    u32(total);
    u32(static_cast<std::uint32_t>(text.size()));
    u32(0x4E4F534A);  // "JSON"
    out.write(text.data(), static_cast<std::streamsize>(text.size()));
    u32(static_cast<std::uint32_t>(bin.size()));
    u32(0x004E4942);  // "BIN"
    out.write(reinterpret_cast<const char*>(bin.data()), static_cast<std::streamsize>(bin.size()));
    return static_cast<bool>(out);
}

// --- glTF reading --------------------------------------------------------------------------

namespace {

std::string extras_of(const cgltf_data* data, const cgltf_extras& extras) {
    cgltf_size size = 0;
    if (cgltf_copy_extras_json(data, &extras, nullptr, &size) != cgltf_result_success || size == 0) return {};
    std::string s(size, '\0');
    if (cgltf_copy_extras_json(data, &extras, s.data(), &size) != cgltf_result_success) return {};
    while (!s.empty() && s.back() == '\0') s.pop_back();
    return s;
}

bool read_texture(const cgltf_texture_view& view, const std::filesystem::path& dir, MiniMaterial& m) {
    if (!view.texture || !view.texture->image) return false;
    const cgltf_image* img = view.texture->image;
    int w = 0, h = 0, n = 0;
    stbi_uc* pixels = nullptr;
    if (img->buffer_view && img->buffer_view->buffer->data) {
        const auto* bytes = static_cast<const stbi_uc*>(img->buffer_view->buffer->data) + img->buffer_view->offset;
        pixels = stbi_load_from_memory(bytes, static_cast<int>(img->buffer_view->size), &w, &h, &n, 4);
    } else if (img->uri && std::strncmp(img->uri, "data:", 5) != 0) {
        // stb_image is built without file access (heraldry.cpp): read the file, decode the bytes.
        std::ifstream in(dir / img->uri, std::ios::binary);
        const std::vector<char> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        if (!bytes.empty())
            pixels = stbi_load_from_memory(reinterpret_cast<const stbi_uc*>(bytes.data()), static_cast<int>(bytes.size()), &w, &h, &n, 4);
    }
    if (!pixels) return false;
    m.texture_width = w;
    m.texture_height = h;
    m.texture.assign(pixels, pixels + static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4);
    stbi_image_free(pixels);
    return true;
}

}  // namespace

std::optional<MiniModel> read_gltf(const std::filesystem::path& file, float height, float yaw_degrees, std::string& error) {
    cgltf_options options{};
    cgltf_data* data = nullptr;
    const std::string path = file.string();
    if (cgltf_parse_file(&options, path.c_str(), &data) != cgltf_result_success) {
        error = file.generic_string() + ": non è un file glTF leggibile";
        return std::nullopt;
    }
    struct Free {
        cgltf_data* d;
        ~Free() { cgltf_free(d); }
    } guard{data};
    if (cgltf_load_buffers(&options, data, path.c_str()) != cgltf_result_success) {
        error = file.generic_string() + ": dati binari mancanti o troncati";
        return std::nullopt;
    }
    if (cgltf_validate(data) != cgltf_result_success) {
        error = file.generic_string() + ": glTF non valido";
        return std::nullopt;
    }
    MiniModel model;
    // Materials: shared by all levels (indices of the file).
    std::vector<MiniMaterial> materials;
    for (cgltf_size i = 0; i < data->materials_count; ++i) {
        const cgltf_material& src = data->materials[i];
        MiniMaterial m;
        m.name = src.name ? src.name : "materiale " + std::to_string(i);
        if (src.has_pbr_metallic_roughness) {
            const auto& pbr = src.pbr_metallic_roughness;
            m.color = {pbr.base_color_factor[0], pbr.base_color_factor[1], pbr.base_color_factor[2], pbr.base_color_factor[3]};
            m.metallic = pbr.metallic_factor;
            m.roughness = pbr.roughness_factor;
            read_texture(pbr.base_color_texture, file.parent_path(), m);
        }
        m.tint = extras_of(data, src.extras).find("aeternum_tint") != std::string::npos;
        materials.push_back(std::move(m));
    }
    const MiniMaterial fallback{"predefinito", {0.6f, 0.6f, 0.6f, 1}, 0, 0.8f, false, 0, 0, {}};
    // Levels: nodes named lodN; otherwise every node with a mesh, as level 0.
    std::map<int, std::vector<const cgltf_node*>> levels;
    for (cgltf_size i = 0; i < data->nodes_count; ++i) {
        const cgltf_node& n = data->nodes[i];
        if (!n.mesh) continue;
        if (n.name && std::strncmp(n.name, "lod", 3) == 0 && std::isdigit(static_cast<unsigned char>(n.name[3])) != 0) levels[std::atoi(n.name + 3)].push_back(&n);
    }
    if (levels.empty())
        for (cgltf_size i = 0; i < data->nodes_count; ++i)
            if (data->nodes[i].mesh) levels[0].push_back(&data->nodes[i]);
    if (levels.empty()) {
        error = file.generic_string() + ": nessuna mesh";
        return std::nullopt;
    }
    const float yaw = yaw_degrees * kPi / 180.0f, cy = std::cos(yaw), sy = std::sin(yaw);
    for (const auto& [level, nodes] : levels) {
        MiniMesh mesh;
        std::map<int, int> used;  // file material -> index in this mesh
        for (const cgltf_node* node : nodes) {
            float world[16];
            cgltf_node_transform_world(node, world);
            for (cgltf_size pi = 0; pi < node->mesh->primitives_count; ++pi) {
                const cgltf_primitive& prim = node->mesh->primitives[pi];
                if (prim.type != cgltf_primitive_type_triangles) continue;
                const cgltf_accessor *pos = nullptr, *nor = nullptr, *uv = nullptr;
                for (cgltf_size a = 0; a < prim.attributes_count; ++a) {
                    const cgltf_attribute& at = prim.attributes[a];
                    if (at.type == cgltf_attribute_type_position) pos = at.data;
                    if (at.type == cgltf_attribute_type_normal) nor = at.data;
                    if (at.type == cgltf_attribute_type_texcoord && at.index == 0) uv = at.data;
                }
                if (!pos) continue;
                const int file_mat = prim.material ? static_cast<int>(prim.material - data->materials) : -1;
                auto [it, fresh] = used.try_emplace(file_mat, static_cast<int>(mesh.materials.size()));
                if (fresh) {
                    mesh.materials.push_back(file_mat >= 0 ? materials[static_cast<std::size_t>(file_mat)] : fallback);
                    mesh.primitives.push_back({it->second, {}, {}, {}, {}});
                }
                MiniPrimitive& out = mesh.primitives[static_cast<std::size_t>(it->second)];
                const auto base = static_cast<std::uint32_t>(out.positions.size() / 3);
                for (cgltf_size v = 0; v < pos->count; ++v) {
                    float p[3]{}, n[3]{0, 1, 0}, t[2]{};
                    cgltf_accessor_read_float(pos, v, p, 3);
                    if (nor) cgltf_accessor_read_float(nor, v, n, 3);
                    if (uv) cgltf_accessor_read_float(uv, v, t, 2);
                    // Column-major world matrix; normals by its upper 3x3 (uniform scale assumed, then normalised).
                    const float wx = world[0] * p[0] + world[4] * p[1] + world[8] * p[2] + world[12];
                    const float wy = world[1] * p[0] + world[5] * p[1] + world[9] * p[2] + world[13];
                    const float wz = world[2] * p[0] + world[6] * p[1] + world[10] * p[2] + world[14];
                    V3 wn = norm({world[0] * n[0] + world[4] * n[1] + world[8] * n[2], world[1] * n[0] + world[5] * n[1] + world[9] * n[2],
                                  world[2] * n[0] + world[6] * n[1] + world[10] * n[2]});
                    out.positions.insert(out.positions.end(), {wx * cy + wz * sy, wy, -wx * sy + wz * cy});
                    out.normals.insert(out.normals.end(), {wn.x * cy + wn.z * sy, wn.y, -wn.x * sy + wn.z * cy});
                    if (uv) out.uvs.insert(out.uvs.end(), {t[0], t[1]});
                }
                if (prim.indices) {
                    for (cgltf_size k = 0; k < prim.indices->count; ++k) out.indices.push_back(base + static_cast<std::uint32_t>(cgltf_accessor_read_index(prim.indices, k)));
                } else {
                    for (cgltf_size k = 0; k < pos->count; ++k) out.indices.push_back(base + static_cast<std::uint32_t>(k));
                }
                if (!uv) out.uvs.clear();
            }
        }
        if (mesh.triangles() == 0) continue;
        model.lod.push_back(std::move(mesh));
    }
    if (model.lod.empty()) {
        error = file.generic_string() + ": nessun triangolo";
        return std::nullopt;
    }
    // Scale to the height asked, on the ground, centred: the transform of level 0 for all.
    const auto b = model.lod.front().bounds();
    const float tall = b[4] - b[1];
    if (!(tall > 1e-6f)) {
        error = file.generic_string() + ": altezza nulla";
        return std::nullopt;
    }
    // height <= 0: the file is already in metres (the project's own models).
    const float k = height > 0 ? height / tall : 1.0f, mx = (b[0] + b[3]) * 0.5f, mz = (b[2] + b[5]) * 0.5f;
    for (MiniMesh& mesh : model.lod)
        for (MiniPrimitive& p : mesh.primitives)
            for (std::size_t i = 0; i + 2 < p.positions.size(); i += 3) {
                p.positions[i] = (p.positions[i] - mx) * k;
                p.positions[i + 1] = (p.positions[i + 1] - b[1]) * k;
                p.positions[i + 2] = (p.positions[i + 2] - mz) * k;
            }
    // AETERNUM data (category, banner) when the file was written by write_glb.
    const std::string extras = extras_of(data, data->asset.extras);
    if (!extras.empty()) {
        const json x = json::parse(extras, nullptr, false);
        if (!x.is_discarded() && x.contains("aeternum")) {
            const json& a = x["aeternum"];
            model.category = a.value("category", "");
            if (a.contains("banner")) {
                model.has_banner = true;
                for (std::size_t i = 0; i < 3; ++i) model.banner_origin[i] = a["banner"]["origin"][i].get<float>();
                for (std::size_t i = 0; i < 2; ++i) model.banner_size[i] = a["banner"]["size"][i].get<float>();
                // The banner follows the same normalisation.
                model.banner_origin = {(model.banner_origin[0] - mx) * k, (model.banner_origin[1] - b[1]) * k, (model.banner_origin[2] - mz) * k};
                model.banner_size = {model.banner_size[0] * k, model.banner_size[1] * k};
            }
        }
    }
    return model;
}

// --- manifest ------------------------------------------------------------------------------------

const ModelEntry* ModelManifest::find(const std::string& category) const {
    for (const ModelEntry& e : models)
        if (e.category == category) return &e;
    return nullptr;
}

std::optional<ModelManifest> load_model_manifest(const std::filesystem::path& file, std::string& error) {
    std::ifstream in(file, std::ios::binary);
    if (!in) {
        error = file.generic_string() + ": non trovato";
        return std::nullopt;
    }
    const json j = json::parse(in, nullptr, false);
    if (j.is_discarded() || !j.is_object()) {
        error = file.generic_string() + ": JSON non valido";
        return std::nullopt;
    }
    ModelManifest m;
    try {
        for (const json& e : j.at("models")) {
            ModelEntry x;
            x.category = e.at("category").get<std::string>();
            x.file = e.at("file").get<std::string>();
            x.height = e.value("height", 0.0f);
            x.yaw_degrees = e.value("yaw_degrees", 0.0f);
            x.playable = e.value("playable", true);
            x.author = e.value("author", "");
            x.source = e.value("source", "");
            x.license = e.value("license", "");
            x.notes = e.value("notes", "");
            if (x.license.empty()) throw std::runtime_error("modello " + x.category + " senza licenza");
            m.models.push_back(std::move(x));
        }
        if (j.contains("formation")) {
            const json& f = j["formation"];
            FormationRules& r = m.formation;
            r.far_figures = f.value("far_figures", r.far_figures);
            r.mid_figures = f.value("mid_figures", r.mid_figures);
            r.near_figures = f.value("near_figures", r.near_figures);
            r.infantry_spacing = f.value("infantry_spacing", r.infantry_spacing);
            r.infantry_rank = f.value("infantry_rank", r.infantry_rank);
            r.cavalry_spacing = f.value("cavalry_spacing", r.cavalry_spacing);
            r.cavalry_rank = f.value("cavalry_rank", r.cavalry_rank);
            r.figure_pixels_min = f.value("figure_pixels_min", r.figure_pixels_min);
            r.figure_pixels_max = f.value("figure_pixels_max", r.figure_pixels_max);
            r.figure_pixels_per_doubling = f.value("figure_pixels_per_doubling", r.figure_pixels_per_doubling);
            r.symbols_from_ppd = f.value("symbols_from_ppd", r.symbols_from_ppd);
            r.symbols_to_ppd = f.value("symbols_to_ppd", r.symbols_to_ppd);
            r.group_radius = f.value("group_radius", r.group_radius);
            r.banner_scale = f.value("banner_scale", r.banner_scale);
            if (r.symbols_to_ppd >= r.symbols_from_ppd) throw std::runtime_error("formation: symbols_to_ppd deve essere minore di symbols_from_ppd");
            if (r.figure_pixels_min <= 0 || r.figure_pixels_max < r.figure_pixels_min) throw std::runtime_error("formation: figure_pixels_min e max non validi");
        }
        if (j.contains("war_scenes")) {
            const json& f = j["war_scenes"];
            WarSceneRules& r = m.war;
            r.max_full_battles = f.value("max_full_battles", r.max_full_battles);
            r.max_full_sieges = f.value("max_full_sieges", r.max_full_sieges);
            r.structure_scale = f.value("structure_scale", r.structure_scale);
            r.battle_gap = f.value("battle_gap", r.battle_gap);
            r.max_fallen = f.value("max_fallen", r.max_fallen);
            r.tent_men = f.value("tent_men", r.tent_men);
            r.max_tents = f.value("max_tents", r.max_tents);
            r.camp_radius = f.value("camp_radius", r.camp_radius);
            if (r.structure_scale <= 0 || r.battle_gap <= 0 || r.max_fallen < 0 || r.tent_men <= 0 || r.max_tents < 1 || r.camp_radius <= 0)
                throw std::runtime_error("war_scenes: valori fuori intervallo");
        }
    } catch (const std::exception& ex) {
        error = file.generic_string() + ": " + ex.what();
        return std::nullopt;
    }
    return m;
}

// --- formations -----------------------------------------------------------------------------------

MiniDetail mini_detail(double ppd) {
    if (ppd < 9.0) return MiniDetail::Far;
    if (ppd < 40.0) return MiniDetail::Mid;
    return MiniDetail::Near;
}

Formation army_formation(const ArmyFigures& f, MiniDetail detail, const FormationRules& r) {
    Formation out;
    out.figures.push_back({"standard_bearer", 0, 0});
    int total = 0;
    for (const int c : f.counts) total += c;
    const int room = detail == MiniDetail::Far ? r.far_figures : (detail == MiniDetail::Mid ? r.mid_figures : r.near_figures);
    const int n = std::min(room, total);
    std::vector<int> share(f.units.size(), 0);
    if (n > 0) {
        // Largest remainder, then every kind present at least once when there is room.
        std::vector<std::pair<double, std::size_t>> rest;
        int given = 0;
        for (std::size_t i = 0; i < f.units.size(); ++i) {
            const double q = static_cast<double>(f.counts[i]) * n / total;
            share[i] = static_cast<int>(q);
            given += share[i];
            rest.emplace_back(q - share[i], i);
        }
        std::stable_sort(rest.begin(), rest.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
        for (std::size_t k = 0; given < n && k < rest.size(); ++k, ++given) ++share[rest[k].second];
        if (n >= static_cast<int>(f.units.size()))
            for (std::size_t i = 0; i < share.size(); ++i)
                if (share[i] == 0) {
                    const auto most = static_cast<std::size_t>(std::max_element(share.begin(), share.end()) - share.begin());
                    --share[most];
                    share[i] = 1;
                }
    }
    int infantry = 0;
    std::vector<std::string> foot_kinds, horse_kinds;
    for (std::size_t i = 0; i < f.units.size(); ++i)
        for (int k = 0; k < share[i]; ++k) {
            if (f.units[i] == "cavalry") horse_kinds.push_back(f.units[i]);
            else foot_kinds.push_back(f.units[i]);
        }
    infantry = static_cast<int>(foot_kinds.size());
    // Infantry in ranks of three in front of the standard; cavalry in a rank behind it.
    auto rank = [&](const std::vector<std::string>& kinds, float spacing, float depth, float first, int per_rank) {
        for (std::size_t k = 0; k < kinds.size(); ++k) {
            const int row = static_cast<int>(k) / per_rank;
            const int in_row = static_cast<int>(k) % per_rank;
            const int in_this = std::min(per_rank, static_cast<int>(kinds.size()) - row * per_rank);
            const float x = (static_cast<float>(in_row) - (static_cast<float>(in_this) - 1) * 0.5f) * spacing;
            out.figures.push_back({kinds[k], x, first + depth * static_cast<float>(row)});
        }
    };
    rank(foot_kinds, r.infantry_spacing, r.infantry_rank, r.infantry_rank, 3);  // forward (+z), rank after rank
    rank(horse_kinds, r.cavalry_spacing, -r.cavalry_rank, infantry > 0 ? -r.cavalry_rank * 0.6f : -r.cavalry_rank * 0.45f, 3);
    float wx = 0, front = 0, back = 0;
    for (const FigureSlot& s : out.figures) {
        const bool horse = s.category == "cavalry";
        wx = std::max(wx, std::abs(s.x) + (horse ? 0.45f : 0.35f));
        front = std::max(front, s.z + (horse ? 1.5f : 0.4f));
        back = std::max(back, -s.z + (horse ? 1.2f : 0.3f));
    }
    out.half_width = wx;
    out.front = front;
    out.back = back;
    return out;
}

float figure_pixels(double ppd, const FormationRules& r) {
    const double grow = r.figure_pixels_min + r.figure_pixels_per_doubling * std::log2(std::max(ppd, 1.0) / 4.0);
    return static_cast<float>(std::clamp(grow, static_cast<double>(r.figure_pixels_min), static_cast<double>(r.figure_pixels_max)));
}

float march_yaw(float dx, float dy, bool moving) {
    if (!moving || std::abs(dx) + std::abs(dy) < 1e-3f) return 0.45f;
    return std::atan2(dx, dy);
}

float leg_progress(int days_marched, int leg_days) {
    if (leg_days <= 0) return 0;
    return std::clamp(static_cast<float>(days_marched) / static_cast<float>(leg_days), 0.0f, 1.0f);
}

float strategic_blend(double ppd, const FormationRules& r) {
    const double span = std::max(1e-6, static_cast<double>(r.symbols_from_ppd - r.symbols_to_ppd));
    const double t = std::clamp((static_cast<double>(r.symbols_from_ppd) - ppd) / span, 0.0, 1.0);
    return static_cast<float>(t * t * (3.0 - 2.0 * t));  // smoothstep: no step at either end
}

std::vector<MarkerGroup> group_markers(std::vector<MarkerInput> in, float radius) {
    std::sort(in.begin(), in.end(), [](const MarkerInput& a, const MarkerInput& b) { return a.id < b.id; });
    std::vector<MarkerGroup> out;
    std::vector<double> wsum;  // weight of each group, for its centre
    for (const MarkerInput& m : in) {
        const double weight = std::max(1, m.men);
        MarkerGroup* into = nullptr;
        for (std::size_t g = 0; g < out.size(); ++g) {
            const float dx = out[g].x - m.x, dy = out[g].y - m.y;
            if (out[g].owner == m.owner && dx * dx + dy * dy <= radius * radius) {
                into = &out[g];
                const double total = wsum[g] + weight;
                into->x = static_cast<float>((into->x * wsum[g] + m.x * weight) / total);
                into->y = static_cast<float>((into->y * wsum[g] + m.y * weight) / total);
                wsum[g] = total;
                break;
            }
        }
        if (!into) {
            out.push_back({{}, m.x, m.y, m.owner, 0});
            wsum.push_back(weight);
            into = &out.back();
        }
        into->ids.push_back(m.id);
        into->men += m.men;
    }
    // The strongest army of each group first: it is the one a click selects.
    std::map<std::uint64_t, int> men;
    for (const MarkerInput& m : in) men[m.id] = m.men;
    for (MarkerGroup& g : out)
        std::stable_sort(g.ids.begin(), g.ids.end(), [&](std::uint64_t a, std::uint64_t b) { return men[a] > men[b]; });
    return out;
}

std::vector<StackOffset> stack_offsets(const std::vector<float>& widths, float gap, float row_step, std::size_t per_row) {
    std::vector<StackOffset> out(widths.size());
    per_row = std::max<std::size_t>(1, per_row);
    for (std::size_t first = 0, row = 0; first < widths.size(); first += per_row, ++row) {
        const std::size_t last = std::min(widths.size(), first + per_row);
        float total = 0;
        for (std::size_t k = first; k < last; ++k) total += widths[k] + (k + 1 < last ? gap : 0.0f);
        float x = -total * 0.5f + (row % 2 == 1 ? (widths[first] + gap) * 0.5f : 0.0f);
        for (std::size_t k = first; k < last; ++k) {
            out[k] = {x + widths[k] * 0.5f, -static_cast<float>(row) * row_step};
            x += widths[k] + gap;
        }
    }
    return out;
}

ArmySide army_side(const sim::GameState& s, const std::string& player, const std::string& owner) {
    if (player.empty()) return ArmySide::Other;
    if (owner == player) return ArmySide::Own;
    bool ally = false;
    for (const world::Relation& r : s.campaign.relations)
        if ((r.a == player && r.b == owner) || (r.a == owner && r.b == player)) {
            if (r.type == "war") return ArmySide::Enemy;  // a war counts before any tie
            ally = ally || r.type == "alliance";
        }
    return ally ? ArmySide::Ally : ArmySide::Other;
}

HitBox army_hit_box(float x, float top, float bottom, float half_width, float min_half, float min_height) {
    const float half = std::max(half_width, min_half);
    if (bottom - top < min_height) top = bottom - min_height;
    return {x - half, top, x + half, bottom};
}

}  // namespace aeternum::game
