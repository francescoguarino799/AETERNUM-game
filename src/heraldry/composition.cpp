#include "heraldry/composition.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <map>
#include <sstream>

#include <nlohmann/json.hpp>

namespace aeternum::heraldry {

namespace {

using nlohmann::json;
using Rgb = std::array<std::uint8_t, 3>;

constexpr Rgb kOutline{42, 36, 29};
constexpr Rgb kPlate{236, 226, 200};  // the game's parchment plate (game::kSymbolPlate)
constexpr Rgb kInk{44, 38, 32};

double channel(std::uint8_t v) {
    const double c = v / 255.0;
    return c <= 0.03928 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4);
}
double luminance(Rgb c) { return 0.2126 * channel(c[0]) + 0.7152 * channel(c[1]) + 0.0722 * channel(c[2]); }

std::vector<std::string> split(std::string_view s, char sep) {
    std::vector<std::string> out;
    std::string cur;
    for (const char ch : s) {
        if (ch == sep) {
            out.push_back(cur);
            cur.clear();
        } else {
            cur += ch;
        }
    }
    out.push_back(cur);
    return out;
}

bool contains(const std::vector<std::string>& v, std::string_view x) { return std::find(v.begin(), v.end(), x) != v.end(); }

// --- shapes -----------------------------------------------------------------------------------------------------------
// Forms as drawn: the masks below work in the form's own box, u and v in 0..1.
enum class Shape { Shield, Banner, SquareSeal, Round, Square };

Shape shape_of(const Catalog& catalog, const Composition& c) {
    const std::string form = catalog.form_of(c.tradition);
    if (form == "shield") return Shape::Shield;
    if (form == "banner") return Shape::Banner;
    if (form == "seal") return Shape::SquareSeal;
    return Shape::Round;
}
float aspect(Shape s) {
    switch (s) {
        case Shape::Shield: return 5.0f / 6.0f;
        case Shape::Banner: return 2.0f / 3.0f;
        default: return 1.0f;
    }
}

// Inside the form, its box shrunk by `inset` on every side (the outline is the band between inset 0 and a small inset).
bool inside_form(Shape s, double u, double v, double inset) {
    if (inset > 0) {
        const double k = 1.0 - 2.0 * inset;
        if (k <= 0) return false;
        u = (u - inset) / k;
        v = (v - inset) / k;
    }
    if (u < 0 || u > 1 || v < 0 || v > 1) return false;
    switch (s) {
        case Shape::Shield: {
            if (v <= 0.55) return true;
            const double t = (v - 0.55) / 0.45;
            const double half = 0.5 * (1.0 - std::pow(t, 1.7));
            return std::abs(u - 0.5) <= half;
        }
        case Shape::Banner: {
            if (v <= 0.82) return true;
            const double local = std::fmod(u * 3.0, 1.0);
            return v <= 0.82 + 0.18 * (1.0 - std::abs(local - 0.5) * 2.0);
        }
        case Shape::Round: return (u - 0.5) * (u - 0.5) + (v - 0.5) * (v - 0.5) <= 0.25;
        case Shape::SquareSeal:
        case Shape::Square: return true;
    }
    return false;
}

bool point_in_polygon(const std::vector<std::array<float, 2>>& p, double x, double y) {
    bool in = false;
    for (std::size_t i = 0, j = p.size() - 1; i < p.size(); j = i++) {
        const double xi = p[i][0], yi = p[i][1], xj = p[j][0], yj = p[j][1];
        if (((yi > y) != (yj > y)) && (x < (xj - xi) * (y - yi) / (yj - yi) + xi)) in = !in;
    }
    return in;
}

// A charge at local coordinates (x, y in -0.5..0.5 of its own square box).
bool inside_charge(const CatalogElement& e, double x, double y) {
    if (e.shape == "circle") return x * x + y * y <= e.radius * e.radius;
    if (e.shape == "ring") {
        const double r2 = x * x + y * y;
        return r2 <= e.radius * e.radius && r2 >= e.inner * e.inner;
    }
    if (e.shape == "crescent") {
        const double r2 = x * x + y * y, dx = x - 0.20, d2 = dx * dx + y * y;
        return r2 <= e.radius * e.radius && d2 > e.inner * e.inner;
    }
    if (e.shape == "star") {
        constexpr double kPi = 3.14159265358979323846;
        const int n = std::max(3, e.points);
        std::vector<std::array<float, 2>> star;
        for (int i = 0; i < 2 * n; ++i) {
            const double r = (i % 2 == 0) ? 0.5 : 0.5 * e.inner, a = kPi * i / n;
            star.push_back({static_cast<float>(r * std::sin(a)), static_cast<float>(-r * std::cos(a))});
        }
        return point_in_polygon(star, x, y);
    }
    if (e.shape == "polygon") return point_in_polygon(e.polygon, x, y);
    return false;
}

struct Placed {
    double cx = 0.5, cy = 0.45, size = 0.42;  // centre in the form box, size in units of the box's smaller side
};
// Where the charges go and on what ground they stand (the tincture they must contrast with).
struct Layout {
    std::vector<Placed> places;
    bool on_ordinary = false;
};
Layout charge_layout(const Composition& c, Shape s) {
    Layout l;
    if (c.charge == "nothing" || c.charge.empty()) return l;
    const bool round = s == Shape::Round || s == Shape::SquareSeal;
    const double cy = round ? 0.5 : (s == Shape::Banner ? 0.42 : 0.45);
    const std::string& o = c.ordinary;
    if (c.charges >= 3) {
        if (o == "chevron") l.places = {{0.27, 0.24, 0.22}, {0.73, 0.24, 0.22}, {0.5, 0.80, 0.22}};
        else if (o == "chief") l.places = {{0.27, 0.48, 0.2}, {0.73, 0.48, 0.2}, {0.5, 0.74, 0.2}};
        else if (o == "fess") l.places = {{0.27, 0.2, 0.2}, {0.73, 0.2, 0.2}, {0.5, 0.74, 0.2}};
        else if (o == "pale") l.places = {{0.22, 0.3, 0.17}, {0.78, 0.3, 0.17}, {0.22, 0.68, 0.17}};
        else if (round) l.places = {{0.32, 0.36, 0.22}, {0.68, 0.36, 0.22}, {0.5, 0.68, 0.22}};
        else l.places = {{0.28, 0.27, 0.24}, {0.72, 0.27, 0.24}, {0.5, 0.66, 0.24}};
        return l;
    }
    if (o == "fess") l.places = {{0.5, round ? 0.5 : 0.45, 0.20}}, l.on_ordinary = true;
    else if (o == "pale") l.places = {{0.5, cy, 0.22}}, l.on_ordinary = true;
    else if (o == "bend" || o == "cross" || o == "saltire") l.places = {{0.5, round ? 0.5 : 0.45, 0.18}}, l.on_ordinary = true;
    else if (o == "chief") l.places = {{0.5, 0.6, 0.36}};
    else if (o == "chevron") l.places = {{0.5, 0.80, 0.22}};
    else if (o == "bordure") l.places = {{0.5, cy, 0.36}};
    else l.places = {{0.5, cy, 0.44}};
    return l;
}

bool inside_ordinary(const std::string& o, Shape s, double u, double v) {
    const double mid = (s == Shape::Shield) ? 0.45 : (s == Shape::Banner ? 0.42 : 0.5);
    if (o == "fess") return std::abs(v - mid) < 0.115;
    if (o == "pale") return std::abs(u - 0.5) < 0.13;
    if (o == "bend") return std::abs(u - v) < 0.13;
    if (o == "chevron") return std::abs(v - (0.32 + std::abs(u - 0.5) * 0.9)) < 0.1;
    if (o == "chief") return v < 0.25;
    if (o == "bordure") return !inside_form(s, u, v, 0.10);
    if (o == "cross") return std::abs(u - 0.5) < 0.1 || std::abs(v - mid) < 0.1;
    if (o == "saltire") return std::abs(u - v) < 0.12 || std::abs(u + v - 1.0) < 0.12;
    return false;
}

int partition_of(const std::string& p, double u, double v) {
    if (p == "per_pale") return u > 0.5 ? 1 : 0;
    if (p == "per_fess") return v > 0.5 ? 1 : 0;
    if (p == "per_bend") return v > u ? 1 : 0;
    if (p == "quarterly") return ((u > 0.5) != (v > 0.5)) ? 1 : 0;
    return 0;
}

Rgb tint(const Catalog& catalog, const std::string& id, Rgb fallback) {
    const Tincture* t = catalog.tincture(id);
    return t ? t->rgb : fallback;
}

struct Pixel {
    bool in = false;
    Rgb rgb{0, 0, 0};
};

// The colour of the composition at (u, v) of the form's box, for the `ink` (single-ink seal) rendering or in colour.
Pixel sample(const Catalog& catalog, const Composition& c, Shape s, double u, double v, double w_px, double h_px, bool ink, int depth) {
    Pixel out;
    if (!inside_form(s, u, v, 0.0)) return out;
    out.in = true;
    const double outline = s == Shape::SquareSeal ? 0.045 : 0.035;
    if (!inside_form(s, u, v, outline)) {
        out.rgb = ink ? kInk : kOutline;
        return out;
    }
    if ((s == Shape::SquareSeal || (ink && s == Shape::Round)) && !inside_form(s, u, v, 0.075) && inside_form(s, u, v, 0.055)) {
        out.rgb = kInk;  // the inner line of the seal's double border
        return out;
    }
    const Rgb ink_colour = kInk;
    const Rgb ground = ink ? kPlate : tint(catalog, c.field[static_cast<std::size_t>(partition_of(c.partition, u, v))], kPlate);
    out.rgb = ground;
    // The inescutcheon of a house, over everything but the outline.
    if (!c.inescutcheon.empty() && depth == 0) {
        const double iw = 0.36, ih = iw * (w_px / h_px) / aspect(Shape::Shield);
        const double x0 = 0.5 - iw / 2, y0 = (s == Shape::Shield ? 0.45 : 0.5) - ih / 2;
        const double lu = (u - x0) / iw, lv = (v - y0) / ih;
        if (lu >= 0 && lu <= 1 && lv >= 0 && lv <= 1 && inside_form(Shape::Shield, lu, lv, 0.0))
            if (const auto inner = Composition::from_key(c.inescutcheon)) {
                Composition plain = *inner;
                plain.inescutcheon.clear();
                plain.tradition = "shield";
                const Pixel p = sample(catalog, plain, Shape::Shield, lu, lv, iw * w_px, ih * h_px, ink, depth + 1);
                if (p.in) return p;
            }
    }
    if (c.ordinary != "none" && !c.ordinary.empty() && inside_ordinary(c.ordinary, s, u, v)) out.rgb = ink ? ink_colour : tint(catalog, c.ordinary_tincture, kOutline);
    const CatalogElement* ch = catalog.element(c.charge);
    if (ch && ch->drawable && c.charge != "nothing") {
        const Layout layout = charge_layout(c, s);
        const double side = std::min(w_px, h_px);
        for (const Placed& p : layout.places) {
            const double x = (u * w_px - p.cx * w_px) / (p.size * side), y = (v * h_px - p.cy * h_px) / (p.size * side);
            if (std::abs(x) > 0.55 || std::abs(y) > 0.55) continue;
            if (inside_charge(*ch, x, y)) {
                out.rgb = ink ? (layout.on_ordinary ? kPlate : ink_colour) : tint(catalog, c.charge_tincture, kOutline);
                break;
            }
        }
    }
    return out;
}

// Supersampled rendering of a composition into a box of the raster (x0, y0, w, h pixels).
void paint(const Catalog& catalog, const Composition& c, Shape s, bool ink, Raster& r, int x0, int y0, int w, int h) {
    constexpr int kSub = 4;
    for (int py = 0; py < h; ++py)
        for (int px = 0; px < w; ++px) {
            int acc[3] = {0, 0, 0}, hits = 0;
            for (int sy = 0; sy < kSub; ++sy)
                for (int sx = 0; sx < kSub; ++sx) {
                    const double u = (px + (sx + 0.5) / kSub) / w, v = (py + (sy + 0.5) / kSub) / h;
                    const Pixel p = sample(catalog, c, s, u, v, w, h, ink, 0);
                    if (!p.in) continue;
                    ++hits;
                    for (int k = 0; k < 3; ++k) acc[k] += p.rgb[static_cast<std::size_t>(k)];
                }
            if (hits == 0) continue;
            const int X = x0 + px, Y = y0 + py;
            if (X < 0 || Y < 0 || X >= r.width || Y >= r.height) continue;
            const std::size_t i = (static_cast<std::size_t>(Y) * static_cast<std::size_t>(r.width) + static_cast<std::size_t>(X)) * 4;
            const int a = hits * 255 / (kSub * kSub);
            for (int k = 0; k < 3; ++k) r.rgba[i + static_cast<std::size_t>(k)] = static_cast<std::uint8_t>(acc[k] / hits);
            r.rgba[i + 3] = static_cast<std::uint8_t>(std::max<int>(r.rgba[i + 3], a));
        }
}

Raster blank(int w, int h) {
    Raster r;
    r.width = std::max(1, w);
    r.height = std::max(1, h);
    r.rgba.assign(static_cast<std::size_t>(r.width) * static_cast<std::size_t>(r.height) * 4, 0);
    return r;
}

void put(Raster& r, int x, int y, Rgb c, int alpha = 255) {
    if (x < 0 || y < 0 || x >= r.width || y >= r.height) return;
    const std::size_t i = (static_cast<std::size_t>(y) * static_cast<std::size_t>(r.width) + static_cast<std::size_t>(x)) * 4;
    const int a0 = r.rgba[i + 3];
    for (int k = 0; k < 3; ++k) {
        const int under = r.rgba[i + static_cast<std::size_t>(k)];
        r.rgba[i + static_cast<std::size_t>(k)] = static_cast<std::uint8_t>((c[static_cast<std::size_t>(k)] * alpha + under * (255 - alpha)) / 255);
    }
    r.rgba[i + 3] = static_cast<std::uint8_t>(std::max(a0, alpha));
}

// External ornament above the form, inside the box (x0, y0, w, h): drawn with the same supersampling.
void paint_ornament(Raster& r, std::string_view ornament, int x0, int y0, int w, int h) {
    constexpr int kSub = 4;
    const std::vector<std::array<float, 2>> crown{{-0.48f, 0.42f}, {-0.48f, -0.30f}, {-0.30f, 0.0f}, {-0.16f, -0.42f}, {0.0f, -0.02f},
                                                   {0.16f, -0.42f}, {0.30f, 0.0f}, {0.48f, -0.30f}, {0.48f, 0.42f}};
    for (int py = 0; py < h; ++py)
        for (int px = 0; px < w; ++px) {
            int hits = 0, edge = 0;
            Rgb colour{0, 0, 0};
            for (int sy = 0; sy < kSub; ++sy)
                for (int sx = 0; sx < kSub; ++sx) {
                    const double x = (px + (sx + 0.5) / kSub) / w - 0.5, y = (py + (sy + 0.5) / kSub) / h - 0.5;
                    bool in = false, rim = false;
                    if (ornament == "crown") {
                        const double sx2 = x * 1.9, sy2 = y * 1.0;  // a wide crown
                        in = point_in_polygon(crown, sx2, sy2);
                        rim = in && (!point_in_polygon(crown, sx2 * 1.1, sy2 * 1.12) || std::abs(sy2 - 0.25) < 0.05);
                        colour = {212, 169, 58};
                    } else if (ornament == "wreath") {
                        // Two branches of leaves in an arc under and around the top of the box.
                        const double ax = x * 2.0, ay = y + 0.9;  // arc centre below the box
                        const double rr = std::sqrt(ax * ax + ay * ay);
                        const double ang = std::atan2(ax, ay);
                        const bool band = std::abs(rr - 1.05) < 0.14 && std::abs(ang) > 0.08 && std::abs(ang) < 0.95;
                        const bool leaf = band && std::fmod(std::abs(ang) * 9.0, 1.0) < 0.72;
                        in = leaf;
                        rim = band && !leaf;
                        colour = {58, 112, 62};
                    } else if (ornament == "swords") {
                        const double d1 = std::abs(x - y * 0.9), d2 = std::abs(x + y * 0.9);
                        const bool blade = (d1 < 0.035 || d2 < 0.035) && std::abs(y) < 0.42;
                        const bool guard = (std::abs(y - 0.28) < 0.035 && std::abs(std::abs(x) - 0.25) < 0.09);
                        in = blade || guard;
                        colour = {196, 196, 204};
                    }
                    if (in) ++hits;
                    if (rim) ++edge;
                }
            if (hits == 0) continue;
            const int a = hits * 255 / (kSub * kSub);
            put(r, x0 + px, y0 + py, edge * 2 > hits ? kOutline : colour, a);
        }
}

Raster render_shape(const Catalog& catalog, const Composition& c, Shape s, bool ink, int height) {
    const int h = std::max(8, height), w = std::max(8, static_cast<int>(std::lround(static_cast<double>(h) * aspect(s))));
    Raster r = blank(w, h);
    paint(catalog, c, s, ink, r, 0, 0, w, h);
    return r;
}

Composition reduced(const Composition& c) {
    Composition out = c;
    out.inescutcheon.clear();
    out.charges = 1;
    if (out.ordinary == "bordure") out.ordinary = "none";
    return out;
}

// The tincture of `rgb` best contrasting with `ground` between argent and sable.
std::string contrasting(const Catalog& catalog, const std::string& preferred, Rgb ground) {
    const Tincture* p = catalog.tincture(preferred);
    if (p && contrast_ratio(p->rgb, ground) >= catalog.rules.min_charge_contrast) return preferred;
    const Tincture* a = catalog.tincture("argent");
    const Tincture* b = catalog.tincture("sable");
    if (!a || !b) return preferred;
    return contrast_ratio(a->rgb, ground) >= contrast_ratio(b->rgb, ground) ? "argent" : "sable";
}

std::string tincture_name(const Catalog& catalog, const std::string& id) {
    const Tincture* t = catalog.tincture(id);
    return t ? t->name : id;
}
std::string element_name(const Catalog& catalog, const std::string& id) {
    const CatalogElement* e = catalog.element(id);
    return e ? e->name : id;
}

}  // namespace

// --- catalogue ----------------------------------------------------------------------------------------------------------
bool CatalogElement::allows(std::string_view tradition) const { return contains(traditions, "*") || contains(traditions, tradition); }

const Tincture* Catalog::tincture(std::string_view id) const {
    for (const Tincture& t : tinctures)
        if (t.id == id) return &t;
    return nullptr;
}
const CatalogElement* Catalog::element(std::string_view id) const {
    for (const CatalogElement& e : elements)
        if (e.id == id) return &e;
    return nullptr;
}
std::string Catalog::form_of(std::string_view tradition) const {
    for (const auto& [t, f] : traditions)
        if (t == tradition) return f;
    return "roundel";
}

std::optional<Catalog> parse_catalog(std::string_view text, geo::IssueLog& log) {
    json j;
    try {
        j = json::parse(text);
    } catch (const std::exception& e) {
        log.error("heraldry.catalog", std::string("catalog.json: ") + e.what());
        return std::nullopt;
    }
    Catalog c;
    try {
        c.license = j.value("license", "");
        if (const auto r = j.find("rules"); r != j.end()) {
            c.rules.max_elements = r->value("max_elements", c.rules.max_elements);
            c.rules.min_charge_contrast = r->value("min_charge_contrast", c.rules.min_charge_contrast);
            c.rules.min_ordinary_contrast = r->value("min_ordinary_contrast", c.rules.min_ordinary_contrast);
            c.rules.min_partition_contrast = r->value("min_partition_contrast", c.rules.min_partition_contrast);
            c.rules.rule_of_tincture_forms = r->value("rule_of_tincture_forms", c.rules.rule_of_tincture_forms);
            c.rules.small_height = r->value("small_height", c.rules.small_height);
            c.rules.min_small_legibility = r->value("min_small_legibility", c.rules.min_small_legibility);
        }
        for (const json& t : j.at("tinctures")) {
            Tincture x;
            x.id = t.at("id");
            x.name = t.at("name");
            x.kind = t.at("kind");
            const auto rgb = t.at("rgb").get<std::vector<int>>();
            if (rgb.size() != 3 || (x.kind != "metal" && x.kind != "colour")) {
                log.error("heraldry.catalog", "catalog.json: tincture '" + x.id + "' needs kind metal|colour and three channels");
                return std::nullopt;
            }
            for (std::size_t k = 0; k < 3; ++k) x.rgb[k] = static_cast<std::uint8_t>(std::clamp(rgb[k], 0, 255));
            c.tinctures.push_back(std::move(x));
        }
        for (const auto& [id, t] : j.at("traditions").items()) c.traditions.emplace_back(id, t.at("form").get<std::string>());
        for (const json& e : j.at("elements")) {
            CatalogElement x;
            x.id = e.at("id");
            x.name = e.at("name");
            x.category = e.at("category");
            x.shape = e.value("shape", "code");
            x.points = e.value("points", 0);
            x.radius = e.value("r", 0.5f);
            x.inner = e.value("inner", 0.0f);
            if (const auto p = e.find("polygon"); p != e.end())
                for (const json& pt : *p) x.polygon.push_back({pt.at(0).get<float>(), pt.at(1).get<float>()});
            x.traditions = e.value("traditions", std::vector<std::string>{});
            x.incompatible = e.value("incompatible", std::vector<std::string>{});
            x.restriction = e.value("restriction", "");
            x.description = e.value("description", "");
            x.drawable = e.value("drawable", true);
            x.generator = e.value("generator", true);
            x.count_max = e.value("count_max", 3);
            if (x.shape == "polygon" && x.polygon.size() < 3) {
                log.error("heraldry.catalog", "catalog.json: element '" + x.id + "' is a polygon with fewer than three points");
                return std::nullopt;
            }
            if (c.element(x.id)) {
                log.error("heraldry.catalog", "catalog.json: element '" + x.id + "' twice");
                return std::nullopt;
            }
            c.elements.push_back(std::move(x));
        }
    } catch (const std::exception& e) {
        log.error("heraldry.catalog", std::string("catalog.json: ") + e.what());
        return std::nullopt;
    }
    return c;
}

std::optional<Catalog> load_catalog(const std::filesystem::path& file, geo::IssueLog& log) {
    std::ifstream in(file, std::ios::binary);
    if (!in) {
        log.error("heraldry.catalog", file.generic_string() + ": cannot open");
        return std::nullopt;
    }
    std::stringstream ss;
    ss << in.rdbuf();
    return parse_catalog(ss.str(), log);
}

// --- composition ----------------------------------------------------------------------------------------------------
std::string Composition::key() const {
    std::string inner = inescutcheon;
    std::replace(inner.begin(), inner.end(), '|', '/');
    return tradition + "|" + partition + "|" + field[0] + "|" + field[1] + "|" + ordinary + "|" + ordinary_tincture + "|" + charge + "|" + charge_tincture + "|" +
           std::to_string(charges) + "|" + inner;
}

std::optional<Composition> Composition::from_key(std::string_view key) {
    const std::vector<std::string> p = split(key, '|');
    if (p.size() != 10) return std::nullopt;
    Composition c;
    c.tradition = p[0];
    c.partition = p[1];
    c.field = {p[2], p[3]};
    c.ordinary = p[4];
    c.ordinary_tincture = p[5];
    c.charge = p[6];
    c.charge_tincture = p[7];
    try {
        c.charges = std::stoi(p[8]);
    } catch (...) {
        return std::nullopt;
    }
    c.inescutcheon = p[9];
    std::replace(c.inescutcheon.begin(), c.inescutcheon.end(), '/', '|');
    return c;
}

int Composition::element_count() const {
    return (partition != "plain" ? 1 : 0) + (ordinary != "none" && !ordinary.empty() ? 1 : 0) + (charge != "nothing" && !charge.empty() ? 1 : 0) +
           (inescutcheon.empty() ? 0 : 1);
}

double contrast_ratio(Rgb a, Rgb b) {
    const double la = luminance(a), lb = luminance(b);
    return (std::max(la, lb) + 0.05) / (std::min(la, lb) + 0.05);
}

std::string nearest_tincture(const Catalog& catalog, Rgb rgb, std::string_view kind) {
    std::string best;
    long best_d = -1;
    for (const Tincture& t : catalog.tinctures) {
        if (!kind.empty() && t.kind != kind) continue;
        long d = 0;
        for (std::size_t k = 0; k < 3; ++k) {
            const long x = static_cast<long>(t.rgb[k]) - static_cast<long>(rgb[k]);
            d += x * x;
        }
        if (best_d < 0 || d < best_d) {
            best_d = d;
            best = t.id;
        }
    }
    return best;
}

Validation validate(const Catalog& catalog, const Composition& c, const std::vector<std::string>& inherited) {
    Validation v;
    const auto fail = [&](std::string why) {
        v.ok = false;
        v.problems.push_back(std::move(why));
    };
    const std::string form = catalog.form_of(c.tradition);
    if (!catalog.element(form)) fail("forma sconosciuta: " + form);
    // Parts must exist, be of their category, be allowed for the tradition, be drawable; the generator's own limits
    // apply unless the part was inherited.
    const auto part = [&](const std::string& id, const char* category) -> const CatalogElement* {
        const CatalogElement* e = catalog.element(id);
        if (!e || e->category != category) {
            fail(std::string("elemento sconosciuto (") + category + "): " + id);
            return nullptr;
        }
        if (!e->drawable) fail("elemento senza disegno nel catalogo: " + e->name);
        if (!e->allows(c.tradition)) fail(e->name + " non appartiene alla tradizione " + c.tradition);
        if (!e->generator && !contains(inherited, id)) fail(e->name + " non può essere introdotto dal generatore (" + e->restriction + ")");
        return e;
    };
    const CatalogElement* partition = part(c.partition, "partition");
    const CatalogElement* ordinary = part(c.ordinary, "ordinary");
    const CatalogElement* charge = part(c.charge, "charge");
    for (const CatalogElement* a : {partition, ordinary, charge})
        for (const CatalogElement* b : {partition, ordinary, charge})
            if (a && b && a != b && contains(a->incompatible, b->id)) fail(a->name + " e " + b->name + " non si combinano");
    if (charge && c.charges > charge->count_max) fail(charge->name + ": al massimo " + std::to_string(charge->count_max));
    if (c.charges != 1 && c.charges != 3) fail("le figure sono una o tre");
    if (c.element_count() > catalog.rules.max_elements) fail("troppi elementi (" + std::to_string(c.element_count()) + ", al massimo " + std::to_string(catalog.rules.max_elements) + ")");
    if (c.element_count() == 0) fail("nessuna figura né partizione: il campo pieno non distingue lo Stato");
    // Tinctures.
    const Tincture* f0 = catalog.tincture(c.field[0]);
    const Tincture* f1 = c.partition == "plain" ? f0 : catalog.tincture(c.field[1]);
    const Tincture* ot = ordinary && c.ordinary != "none" ? catalog.tincture(c.ordinary_tincture) : nullptr;
    const Tincture* ct = charge && c.charge != "nothing" ? catalog.tincture(c.charge_tincture) : nullptr;
    if (!f0 || !f1) fail("smalto del campo sconosciuto");
    if (c.ordinary != "none" && !ot) fail("smalto della pezza sconosciuto");
    if (c.charge != "nothing" && !ct) fail("smalto della figura sconosciuto");
    if (!v.ok) return v;
    const bool single_ink = form == "seal";
    if (single_ink) return v;  // a seal is one ink on the plate: no tinctures to check
    const bool tincture_rule = contains(catalog.rules.rule_of_tincture_forms, form);
    if (c.partition != "plain" && c.field[0] == c.field[1]) fail("partizione con lo stesso smalto nelle due parti");
    if (c.partition != "plain" && contrast_ratio(f0->rgb, f1->rgb) < catalog.rules.min_partition_contrast) fail("le due parti del campo non si distinguono");
    if (ot) {
        for (const Tincture* f : {f0, f1})
            if (contrast_ratio(ot->rgb, f->rgb) < catalog.rules.min_ordinary_contrast) fail("la pezza non si distingue dal campo (" + ot->name + " su " + f->name + ")");
        if (tincture_rule && c.partition == "plain" && ot->kind == f0->kind) fail("regola degli smalti: " + ot->name + " su " + f0->name);
    }
    if (ct) {
        const Layout layout = charge_layout(c, Shape::Shield);
        std::vector<const Tincture*> grounds;
        if (layout.on_ordinary && ot) grounds.push_back(ot);
        else grounds = {f0, f1};
        for (const Tincture* g : grounds) {
            if (contrast_ratio(ct->rgb, g->rgb) < catalog.rules.min_charge_contrast) fail("la figura non si distingue (" + ct->name + " su " + g->name + ")");
            if (tincture_rule && ct->kind == g->kind && c.partition == "plain") fail("regola degli smalti: " + ct->name + " su " + g->name);
        }
    }
    return v;
}

double similarity(const Composition& a, const Composition& b) {
    double s = 0;
    if (a.tradition == b.tradition) s += 0.05;
    if (a.partition == b.partition) s += 0.15;
    if (a.partition == "plain" && b.partition == "plain") {
        if (a.field[0] == b.field[0]) s += 0.25;
    } else if (a.field == b.field) {
        s += 0.25;
    } else if (a.field[0] == b.field[1] && a.field[1] == b.field[0]) {
        s += 0.2;
    } else if (a.field[0] == b.field[0] || a.field[1] == b.field[1] || a.field[0] == b.field[1] || a.field[1] == b.field[0]) {
        s += 0.1;
    }
    if (a.ordinary == b.ordinary) s += 0.12 + ((a.ordinary == "none" || a.ordinary_tincture == b.ordinary_tincture) ? 0.08 : 0.0);
    if (a.charge == b.charge) s += 0.18 + ((a.charge == "nothing" || a.charge_tincture == b.charge_tincture) ? 0.07 : 0.0) + (a.charges == b.charges ? 0.05 : 0.0);
    if (a.inescutcheon == b.inescutcheon) s += 0.05;
    return std::min(1.0, s);
}

// --- drawing -------------------------------------------------------------------------------------------------------
std::string_view to_string(Variant v) {
    switch (v) {
        case Variant::Principal: return "principal";
        case Variant::Reduced: return "reduced";
        case Variant::Monochrome: return "monochrome";
        case Variant::Ceremonial: return "ceremonial";
        case Variant::Military: return "military";
        case Variant::Diplomatic: return "diplomatic";
    }
    return "principal";
}
std::string_view label_it(Variant v) {
    switch (v) {
        case Variant::Principal: return "principale";
        case Variant::Reduced: return "ridotta";
        case Variant::Monochrome: return "monocromatica";
        case Variant::Ceremonial: return "cerimoniale";
        case Variant::Military: return "militare";
        case Variant::Diplomatic: return "diplomatica (sigillo)";
    }
    return "principale";
}
std::optional<Variant> variant_from(std::string_view name) {
    for (const Variant v : {Variant::Principal, Variant::Reduced, Variant::Monochrome, Variant::Ceremonial, Variant::Military, Variant::Diplomatic})
        if (to_string(v) == name) return v;
    return std::nullopt;
}

float aspect_of(const Catalog& catalog, const Composition& c) { return aspect(shape_of(catalog, c)); }

Raster render(const Catalog& catalog, const Composition& c, Variant variant, int height, std::string_view ornament) {
    const Shape s = shape_of(catalog, c);
    const bool seal = s == Shape::SquareSeal;
    switch (variant) {
        case Variant::Principal: return render_shape(catalog, c, s, seal, height);
        case Variant::Reduced: return render_shape(catalog, reduced(c), s, seal, height);
        case Variant::Monochrome: return monochrome(render_shape(catalog, c, s, seal, height));
        case Variant::Diplomatic: return render_shape(catalog, reduced(c), Shape::Round, true, height);
        case Variant::Military: {
            // A square battle banner: the field and the figures on a square cloth, with the ornament of the regime in
            // its upper hoist when there is one.
            Raster r = render_shape(catalog, reduced(c), Shape::Square, seal, height);
            if (!ornament.empty()) paint_ornament(r, ornament == "crown" ? "crown" : ornament, 1, 1, r.width / 3, r.height / 4);
            return r;
        }
        case Variant::Ceremonial: {
            const int h = std::max(12, height), top = ornament.empty() ? 0 : h * 22 / 100, body = h - top;
            const int w = std::max(8, static_cast<int>(std::lround(static_cast<double>(body) * aspect(s))));
            Raster r = blank(w, h);
            paint(catalog, c, s, seal, r, 0, top, w, body);
            if (!ornament.empty()) paint_ornament(r, ornament, w / 8, 0, w - w / 4, top + top / 4);
            return r;
        }
    }
    return render_shape(catalog, c, s, seal, height);
}

Raster render_flag(const Catalog& catalog, const Composition& c, int height) {
    const int h = std::max(8, height), w = std::max(12, h * 3 / 2);
    Raster r = blank(w, h);
    const bool seal = catalog.form_of(c.tradition) == "seal";
    // A seal state's flag: its ink colour on the plate colour (the seal's own two inks).
    const Rgb f0 = seal ? kPlate : tint(catalog, c.field[0], kPlate);
    const Rgb f1 = seal ? kPlate : tint(catalog, c.partition == "plain" ? c.field[0] : c.field[1], kPlate);
    const Rgb ot = seal ? kInk : tint(catalog, c.ordinary_tincture, kInk);
    const std::string& o = c.ordinary;
    // Where the charge goes: on the middle band, in the centre of a plain cloth, else in the canton.
    double ccx = 0.5, ccy = 0.5, csize = 0.5;
    Rgb charge_ground = f0;
    if (c.partition != "plain" || o == "bend" || o == "chevron" || o == "cross" || o == "saltire") {
        ccx = 0.2, ccy = 0.25, csize = 0.32;
    } else if (o == "fess" || o == "pale") {
        csize = 0.28;
        charge_ground = ot;
    } else if (o == "chief") {
        ccy = 0.62, csize = 0.4;
    }
    if (c.partition == "per_bend" || o == "bend") ccx = 0.18, ccy = 0.22, csize = 0.28;
    const CatalogElement* ch = catalog.element(c.charge);
    const bool has_charge = ch && ch->drawable && c.charge != "nothing";
    const std::string charge_tincture = has_charge ? contrasting(catalog, seal ? std::string("sable") : c.charge_tincture, charge_ground) : std::string();
    const Rgb ct = tint(catalog, charge_tincture, kInk);
    constexpr int kSub = 4;
    for (int py = 0; py < h; ++py)
        for (int px = 0; px < w; ++px) {
            int acc[3] = {0, 0, 0};
            for (int sy = 0; sy < kSub; ++sy)
                for (int sx = 0; sx < kSub; ++sx) {
                    const double u = (px + (sx + 0.5) / kSub) / w, v = (py + (sy + 0.5) / kSub) / h;
                    Rgb col = f0;
                    if (c.partition == "per_pale") col = u > 0.5 ? f1 : f0;
                    else if (c.partition == "per_fess") col = v > 0.5 ? f1 : f0;
                    else if (c.partition == "per_bend") col = v > u * (2.0 / 3.0) * 1.5 ? f1 : f0;
                    else if (c.partition == "quarterly") col = ((u > 0.5) != (v > 0.5)) ? f1 : f0;
                    if (o == "fess" && std::abs(v - 0.5) < 1.0 / 6.0) col = ot;
                    else if (o == "pale" && std::abs(u - 0.5) < 1.0 / 6.0) col = ot;
                    else if (o == "bend" && std::abs(u * 1.5 - v) < 0.16) col = ot;
                    else if (o == "chief" && v < 1.0 / 3.0) col = ot;
                    else if (o == "bordure" && (u < 0.08 || u > 0.92 || v < 0.12 || v > 0.88)) col = ot;
                    else if (o == "chevron" && u < 0.4 * (1.0 - std::abs(v - 0.5) * 2.0)) col = ot;
                    else if (o == "cross" && (std::abs(u - 0.36) < 0.07 || std::abs(v - 0.5) < 0.1)) col = ot;  // offset, as a cloth carries it
                    else if (o == "saltire" && (std::abs(u * 1.5 - v * 1.0) < 0.12 || std::abs(u * 1.5 + v - 1.5) < 0.12)) col = ot;
                    if (has_charge) {
                        const double x = (u * w - ccx * w) / (csize * h), y = (v * h - ccy * h) / (csize * h);
                        if (std::abs(x) <= 0.55 && std::abs(y) <= 0.55 && inside_charge(*ch, x, y)) col = ct;
                    }
                    for (int k = 0; k < 3; ++k) acc[k] += col[static_cast<std::size_t>(k)];
                }
            const std::size_t i = (static_cast<std::size_t>(py) * static_cast<std::size_t>(w) + static_cast<std::size_t>(px)) * 4;
            for (int k = 0; k < 3; ++k) r.rgba[i + static_cast<std::size_t>(k)] = static_cast<std::uint8_t>(acc[k] / (kSub * kSub));
            r.rgba[i + 3] = 255;
        }
    return r;
}

std::string describe(const Catalog& catalog, const Composition& c) {
    const std::string form = catalog.form_of(c.tradition);
    std::string out;
    if (form == "seal") {
        out = "sigillo a un inchiostro";
        if (c.ordinary != "none") out += ", " + element_name(catalog, c.ordinary);
        if (c.charge != "nothing") out += ", " + std::string(c.charges >= 3 ? "tre " : "") + element_name(catalog, c.charge);
        return out;
    }
    if (c.partition == "plain") out = "di " + tincture_name(catalog, c.field[0]);
    else out = element_name(catalog, c.partition) + " di " + tincture_name(catalog, c.field[0]) + " e di " + tincture_name(catalog, c.field[1]);
    if (c.ordinary != "none") out += ", " + element_name(catalog, c.ordinary) + " di " + tincture_name(catalog, c.ordinary_tincture);
    if (c.charge != "nothing") out += ", " + std::string(c.charges >= 3 ? "tre " : "") + element_name(catalog, c.charge) + " di " + tincture_name(catalog, c.charge_tincture);
    if (!c.inescutcheon.empty()) out += "; sul tutto lo scudetto della casa regnante";
    return out;
}

std::string describe_flag(const Catalog& catalog, const Composition& c) {
    if (catalog.form_of(c.tradition) == "seal") return "drappo color pergamena con la figura del sigillo in inchiostro";
    const std::string a = tincture_name(catalog, c.field[0]), b = tincture_name(catalog, c.partition == "plain" ? c.field[0] : c.field[1]);
    std::string out;
    if (c.partition == "per_pale") out = "due bande verticali, " + a + " e " + b;
    else if (c.partition == "per_fess") out = "due bande orizzontali, " + a + " e " + b;
    else if (c.partition == "per_bend") out = "diviso in diagonale, " + a + " e " + b;
    else if (c.partition == "quarterly") out = "inquartato " + a + " e " + b;
    else out = "drappo " + a;
    const std::string o = c.ordinary;
    if (o == "fess") out += " con banda orizzontale centrale " + tincture_name(catalog, c.ordinary_tincture);
    else if (o == "pale") out += " con banda verticale centrale " + tincture_name(catalog, c.ordinary_tincture);
    else if (o == "bend") out += " con banda diagonale " + tincture_name(catalog, c.ordinary_tincture);
    else if (o == "chief") out += " con banda superiore " + tincture_name(catalog, c.ordinary_tincture);
    else if (o == "bordure") out += " con bordo " + tincture_name(catalog, c.ordinary_tincture);
    else if (o == "chevron") out += " con triangolo all'asta " + tincture_name(catalog, c.ordinary_tincture);
    else if (o == "cross" || o == "saltire") out += " con " + element_name(catalog, o) + " " + tincture_name(catalog, c.ordinary_tincture);
    if (c.charge != "nothing") out += "; " + element_name(catalog, c.charge) + " semplificata, una sola";
    return out;
}

Raster with_ornament(const Raster& image, std::string_view ornament) {
    if (ornament.empty() || image.width <= 0 || image.height <= 0) return image;
    const int top = image.height * 28 / 100;
    Raster r = blank(image.width, image.height + top);
    for (int y = 0; y < image.height; ++y)
        for (int x = 0; x < image.width; ++x) {
            const std::size_t i = (static_cast<std::size_t>(y) * static_cast<std::size_t>(image.width) + static_cast<std::size_t>(x)) * 4;
            const std::size_t o = (static_cast<std::size_t>(y + top) * static_cast<std::size_t>(r.width) + static_cast<std::size_t>(x)) * 4;
            for (std::size_t k = 0; k < 4; ++k) r.rgba[o + k] = image.rgba[i + k];
        }
    paint_ornament(r, ornament, image.width / 8, 0, image.width - image.width / 4, top + top / 5);
    return r;
}

Raster monochrome(const Raster& image) {
    Raster out = image;
    for (std::size_t i = 0; i + 3 < out.rgba.size(); i += 4) {
        const Rgb c{out.rgba[i], out.rgba[i + 1], out.rgba[i + 2]};
        const Rgb m = luminance(c) < 0.22 ? kInk : kPlate;
        for (std::size_t k = 0; k < 3; ++k) out.rgba[i + k] = m[k];
    }
    return out;
}

double small_legibility(const Raster& image) {
    // The dominant colour of the opaque pixels (quantised), then the share of opaque pixels clearly apart from it.
    std::map<int, int> counts;
    int opaque = 0;
    for (std::size_t i = 0; i + 3 < image.rgba.size(); i += 4) {
        if (image.rgba[i + 3] < 200) continue;
        ++opaque;
        ++counts[(image.rgba[i] / 32) * 64 + (image.rgba[i + 1] / 32) * 8 + image.rgba[i + 2] / 32];
    }
    if (opaque == 0) return 0;
    int dominant = 0, best = -1;
    for (const auto& [k, n] : counts)
        if (n > best) best = n, dominant = k;
    const Rgb d{static_cast<std::uint8_t>((dominant / 64) * 32 + 16), static_cast<std::uint8_t>(((dominant / 8) % 8) * 32 + 16), static_cast<std::uint8_t>((dominant % 8) * 32 + 16)};
    int apart = 0;
    for (std::size_t i = 0; i + 3 < image.rgba.size(); i += 4) {
        if (image.rgba[i + 3] < 200) continue;
        if (contrast_ratio({image.rgba[i], image.rgba[i + 1], image.rgba[i + 2]}, d) >= 1.8) ++apart;
    }
    return static_cast<double>(apart) / opaque;
}

}  // namespace aeternum::heraldry

// --- generation ---------------------------------------------------------------------------------------------------------
namespace aeternum::heraldry {

std::uint64_t hash_text(std::string_view text, std::uint64_t seed) {
    std::uint64_t h = seed;
    for (const char ch : text) {
        h ^= static_cast<unsigned char>(ch);
        h *= 1099511628211ULL;
    }
    return h;
}

namespace {

struct Draw {
    std::uint64_t state;
    std::uint64_t next() {  // splitmix64
        std::uint64_t z = (state += 0x9E3779B97F4A7C15ULL);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
        return z ^ (z >> 31);
    }
    int below(int n) { return n <= 0 ? 0 : static_cast<int>(next() % static_cast<std::uint64_t>(n)); }
    template <typename T>
    const T& pick(const std::vector<T>& v) { return v[static_cast<std::size_t>(below(static_cast<int>(v.size())))]; }
};

std::vector<std::string> usable(const Catalog& catalog, const char* category, const std::string& tradition, const std::vector<std::string>& inherited) {
    std::vector<std::string> out;
    for (const CatalogElement& e : catalog.elements)
        if (e.category == category && e.drawable && e.allows(tradition) && (e.generator || contains(inherited, e.id))) out.push_back(e.id);
    return out;
}

std::string other_metal(const Catalog& catalog, Draw& d) {
    std::vector<std::string> metals;
    for (const Tincture& t : catalog.tinctures)
        if (t.kind == "metal") metals.push_back(t.id);
    return metals.empty() ? std::string("argent") : d.pick(metals);
}

std::string a_colour(const Catalog& catalog, Draw& d, const std::string& avoid) {
    std::vector<std::string> colours;
    for (const Tincture& t : catalog.tinctures)
        if (t.kind == "colour" && t.id != avoid) colours.push_back(t.id);
    return colours.empty() ? std::string("gules") : d.pick(colours);
}

// The tincture for a figure on `ground`: the opposite kind (metal on colour, colour on metal), preferring `wish`.
std::string figure_on(const Catalog& catalog, Draw& d, const std::string& ground, const std::string& wish) {
    const Tincture* g = catalog.tincture(ground);
    const Tincture* w = catalog.tincture(wish);
    if (g && w && w->kind != g->kind && w->id != g->id) return wish;
    if (g && g->kind == "colour") return other_metal(catalog, d);
    return a_colour(catalog, d, ground);
}

Composition candidate(const Catalog& catalog, const GenerateInput& in, Draw& d, const std::vector<std::string>& inherited) {
    Composition c;
    c.tradition = in.tradition;
    const std::string form = catalog.form_of(in.tradition);
    const auto partitions = usable(catalog, "partition", in.tradition, inherited);
    const auto ordinaries = usable(catalog, "ordinary", in.tradition, inherited);
    auto charges = usable(catalog, "charge", in.tradition, inherited);
    charges.erase(std::remove(charges.begin(), charges.end(), std::string("nothing")), charges.end());
    const std::string own = nearest_tincture(catalog, in.colour, "colour");
    const bool has_second = in.second != std::array<std::uint8_t, 3>{0, 0, 0};
    const std::string second = has_second ? nearest_tincture(catalog, in.second, "") : other_metal(catalog, d);
    const auto structure = [&](Composition& x) {  // a partition or an ordinary, rarely both
        const int r = d.below(10);
        x.partition = "plain";
        x.ordinary = "none";
        if (r < 4 && partitions.size() > 1) x.partition = d.pick(partitions);
        if ((r >= 4 && r < 9) || (r == 9 && ordinaries.size() > 1)) x.ordinary = d.pick(ordinaries);
        if (x.partition != "plain") x.field[1] = x.field[0] == second || catalog.tincture(second) == nullptr ? other_metal(catalog, d) : second;
        if (x.ordinary != "none") x.ordinary_tincture = figure_on(catalog, d, x.field[0], second);
    };
    const auto figure = [&](Composition& x) {
        if (charges.empty()) return;
        x.charge = d.pick(charges);
        const CatalogElement* e = catalog.element(x.charge);
        x.charges = (e && e->count_max >= 3 && d.below(4) == 0 && x.partition == "plain") ? 3 : 1;
        const bool on_ordinary = x.charges == 1 && (x.ordinary == "fess" || x.ordinary == "pale" || x.ordinary == "bend" || x.ordinary == "cross" || x.ordinary == "saltire");
        const std::string ground = on_ordinary ? x.ordinary_tincture : x.field[0];
        x.charge_tincture = figure_on(catalog, d, ground, x.partition == "plain" ? second : x.field[1]);
        if (x.partition != "plain") {
            // On a parted field the figure must stand out from both parts: a colour over two metals or the reverse
            // never works; try the tinctures until one contrasts with both.
            for (const Tincture& t : catalog.tinctures) {
                if (contrast_ratio(t.rgb, tint(catalog, x.field[0], kPlate)) >= catalog.rules.min_charge_contrast &&
                    contrast_ratio(t.rgb, tint(catalog, x.field[1], kPlate)) >= catalog.rules.min_charge_contrast) {
                    x.charge_tincture = t.id;
                    break;
                }
            }
        }
    };
    if (form == "seal") {  // one ink: a figure and maybe a frame
        c.field = {own, own};
        c.partition = "plain";
        c.ordinary = d.below(3) == 0 ? std::string("bordure") : std::string("none");
        c.ordinary_tincture = c.ordinary == "none" ? "" : "sable";
        if (!charges.empty()) {
            c.charge = d.pick(charges);
            c.charge_tincture = "sable";
        }
        return c;
    }
    const std::string& mode = in.mode;
    if ((mode == "derived" || mode == "claimed" || mode == "movement") && in.base) {
        const Composition& b = *in.base;
        c = b;
        c.tradition = in.tradition;
        c.inescutcheon.clear();
        if (mode == "movement") return c;
        if (mode == "claimed") {  // the figure and the tinctures stay; the structure changes
            const std::string keep_charge = c.charge, keep_tincture = c.charge_tincture;
            const int keep_count = c.charges;
            structure(c);
            c.charge = keep_charge;
            c.charge_tincture = keep_tincture;
            c.charges = keep_count;
            if (c.partition != "plain") c.charges = 1;
            return c;
        }
        // derived: the tinctures stay, then either a new figure or a new structure (one of the two).
        if (d.below(2) == 0 || b.charge == "nothing") {
            const std::string old = c.charge;
            figure(c);
            if (c.charge == old) figure(c);
        } else {
            const std::string keep_charge = c.charge, keep_tincture = c.charge_tincture;
            structure(c);
            c.charge = keep_charge;
            c.charge_tincture = keep_tincture;
            c.charges = 1;
        }
        return c;
    }
    if (mode == "union" && in.base && in.other) {
        c.field[0] = in.base->field[0];
        // The second predecessor's first tincture that reads beside the first's; a metal when neither does.
        const auto parts_read = [&](const std::string& x) {
            const Tincture* t0 = catalog.tincture(c.field[0]);
            const Tincture* t1 = catalog.tincture(x);
            return t0 && t1 && x != c.field[0] && contrast_ratio(t0->rgb, t1->rgb) >= catalog.rules.min_partition_contrast;
        };
        c.field[1] = parts_read(in.other->field[0]) ? in.other->field[0] : (parts_read(in.other->field[1]) ? in.other->field[1] : std::string());
        if (c.field[1].empty())
            for (const Tincture& m : catalog.tinctures)
                if (m.kind == "metal" && parts_read(m.id)) {
                    c.field[1] = m.id;
                    break;
                }
        if (c.field[1].empty()) c.field[1] = other_metal(catalog, d);
        c.partition = contains(partitions, "per_pale") ? "per_pale" : "plain";
        c.ordinary = "none";
        c.charge = in.base->charge != "nothing" ? in.base->charge : (in.other->charge != "nothing" ? in.other->charge : std::string("nothing"));
        c.charges = 1;
        c.charge_tincture = in.base->charge != "nothing" ? in.base->charge_tincture : in.other->charge_tincture;
        if (c.charge != "nothing" && c.partition != "plain") {
            for (const Tincture& t : catalog.tinctures)
                if (contrast_ratio(t.rgb, tint(catalog, c.field[0], kPlate)) >= catalog.rules.min_charge_contrast &&
                    contrast_ratio(t.rgb, tint(catalog, c.field[1], kPlate)) >= catalog.rules.min_charge_contrast) {
                    c.charge_tincture = t.id;
                    break;
                }
        }
        return c;
    }
    // original and dynastic: the state's (or house's) colour as the field.
    c.field = {d.below(5) == 0 ? other_metal(catalog, d) : own, second};
    if (c.field[1] == c.field[0]) c.field[1] = other_metal(catalog, d);
    if (mode == "dynastic") {
        c.partition = d.below(3) == 0 && partitions.size() > 1 ? d.pick(partitions) : std::string("plain");
        c.ordinary = "none";
    } else {
        structure(c);
    }
    figure(c);
    if (mode != "dynastic" && c.element_count() < 2 && c.charge == "nothing") figure(c);
    return c;
}

}  // namespace

Generated generate(const Catalog& catalog, const GenerateInput& in) {
    Generated g;
    if (in.base)
        for (const std::string& id : {in.base->partition, in.base->ordinary, in.base->charge})
            if (const CatalogElement* e = catalog.element(id); e && !e->generator) g.inherited.push_back(id);
    Draw d{in.seed ^ 0x5EEDAE7E12A1D5ULL};
    for (int attempt = 0; attempt < 48; ++attempt) {
        Composition c = candidate(catalog, in, d, g.inherited);
        c.inescutcheon = in.inescutcheon;
        // Legible when small too (the map, the lists): a union keeps its predecessors' parts and is not redrawn for it.
        const bool legible = validate(catalog, c, g.inherited).ok && (in.mode == "union" || small_legibility(render(catalog, c, Variant::Principal, catalog.rules.small_height)) >= catalog.rules.min_small_legibility);
        if (legible) {
            g.composition = std::move(c);
            g.tries = attempt;
            return g;
        }
        // A derived identity that cannot be made valid in its own tradition falls back to an original one.
    }
    // The simplest valid form: the state's colour with a metal mullet (or the seal's ink figure).
    Composition c;
    c.tradition = in.tradition;
    c.field = {nearest_tincture(catalog, in.colour, "colour"), "argent"};
    c.charge = "mullet";
    c.charge_tincture = catalog.form_of(in.tradition) == "seal" ? "sable" : "argent";
    if (!catalog.element("mullet") || !validate(catalog, c).ok) c.charge = "bezant";
    if (!validate(catalog, c).ok) c.charge_tincture = "or";
    c.inescutcheon = in.inescutcheon;
    g.composition = c;
    g.tries = 48;
    g.fallback = true;
    return g;
}

}  // namespace aeternum::heraldry
