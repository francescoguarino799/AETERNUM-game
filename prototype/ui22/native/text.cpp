#include "native/text.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iterator>

#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include <stb_truetype.h>

namespace ui22::native {

namespace {
// Latin-1 and Latin Extended-A as the game, plus what Italian and English typography needs (tools/ui_design/font_coverage.js).
struct Range { std::uint32_t first, last; };
constexpr Range kRanges[] = {{0x20, 0x17F}, {0x2010, 0x2030}, {0x20AC, 0x20AC}, {0x2212, 0x2212}};
}  // namespace

struct Fonts::Atlas {
    stbtt_fontinfo info{};
    float pixel = 0, scale = 0, ascent = 0;
    int size = 0;
    gl::GLuint texture = 0;
    std::vector<std::vector<stbtt_packedchar>> chars;  // one vector per range
    const stbtt_packedchar* find(std::uint32_t cp, int& range, int& index) const {
        for (std::size_t r = 0; r < std::size(kRanges); ++r)
            if (cp >= kRanges[r].first && cp <= kRanges[r].last) { range = static_cast<int>(r); index = static_cast<int>(cp - kRanges[r].first); return &chars[r][index]; }
        return nullptr;
    }
};

Fonts::Fonts() = default;
Fonts::~Fonts() = default;

std::vector<std::uint32_t> utf8_decode(const std::string& s) {
    std::vector<std::uint32_t> out;
    for (std::size_t i = 0; i < s.size();) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        std::uint32_t cp = c;
        std::size_t n = 1;
        if (c >= 0xF0 && i + 3 < s.size()) { cp = (c & 0x07u) << 18 | (s[i + 1] & 0x3Fu) << 12 | (s[i + 2] & 0x3Fu) << 6 | (s[i + 3] & 0x3Fu); n = 4; }
        else if (c >= 0xE0 && i + 2 < s.size()) { cp = (c & 0x0Fu) << 12 | (s[i + 1] & 0x3Fu) << 6 | (s[i + 2] & 0x3Fu); n = 3; }
        else if (c >= 0xC0 && i + 1 < s.size()) { cp = (c & 0x1Fu) << 6 | (s[i + 1] & 0x3Fu); n = 2; }
        out.push_back(cp);
        i += n;
    }
    return out;
}

std::string utf8_encode(std::uint32_t cp) {
    std::string s;
    if (cp < 0x80) s += static_cast<char>(cp);
    else if (cp < 0x800) { s += static_cast<char>(0xC0 | cp >> 6); s += static_cast<char>(0x80 | (cp & 0x3F)); }
    else if (cp < 0x10000) { s += static_cast<char>(0xE0 | cp >> 12); s += static_cast<char>(0x80 | (cp >> 6 & 0x3F)); s += static_cast<char>(0x80 | (cp & 0x3F)); }
    else { s += static_cast<char>(0xF0 | cp >> 18); s += static_cast<char>(0x80 | (cp >> 12 & 0x3F)); s += static_cast<char>(0x80 | (cp >> 6 & 0x3F)); s += static_cast<char>(0x80 | (cp & 0x3F)); }
    return s;
}

std::string Fonts::load(const std::filesystem::path& ui, const std::filesystem::path& ui_bold, const std::filesystem::path& historic) {
    const std::filesystem::path files[3] = {ui, ui_bold, historic};
    for (int i = 0; i < 3; ++i) {
        std::ifstream in(files[i], std::ios::binary);
        if (!in) return "cannot open " + files[i].generic_string();
        data_[i].assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
        stbtt_fontinfo info;
        if (stbtt_InitFont(&info, data_[i].data(), stbtt_GetFontOffsetForIndex(data_[i].data(), 0)) == 0) return "not a TrueType font: " + files[i].generic_string();
    }
    return {};
}

void Fonts::release() {
    for (auto& [k, a] : atlases_) render::MapRenderer::destroy_texture(a->texture);
    atlases_.clear();
}

Fonts::Atlas& Fonts::atlas(Face face, float size) {
    const int px = std::max(6, static_cast<int>(std::lround(size)));
    auto& slot = atlases_[{static_cast<int>(face), px}];
    if (slot) return *slot;
    slot = std::make_unique<Atlas>();
    Atlas& a = *slot;
    const auto& data = data_[static_cast<int>(face)];
    stbtt_InitFont(&a.info, data.data(), stbtt_GetFontOffsetForIndex(data.data(), 0));
    a.size = px;
    a.pixel = static_cast<float>(px);
    // Sizes are em sizes, as in CSS and RmlUi (font.md = 16: the em square is 16 px), not the ascent-to-descent height.
    a.scale = stbtt_ScaleForMappingEmToPixels(&a.info, a.pixel);
    int asc = 0, desc = 0, gap = 0;
    stbtt_GetFontVMetrics(&a.info, &asc, &desc, &gap);
    a.ascent = static_cast<float>(asc) * a.scale;
    for (int side = 512; side <= 4096; side *= 2) {  // the smallest square that holds every glyph at this size
        std::vector<unsigned char> alpha(static_cast<std::size_t>(side) * side);
        stbtt_pack_context ctx;
        stbtt_PackBegin(&ctx, alpha.data(), side, side, 0, 1, nullptr);
        stbtt_PackSetOversampling(&ctx, 1, 1);  // baked at the exact size it is drawn at
        a.chars.assign(std::size(kRanges), {});
        std::vector<stbtt_pack_range> ranges;
        for (std::size_t r = 0; r < std::size(kRanges); ++r) {
            a.chars[r].resize(kRanges[r].last - kRanges[r].first + 1);
            stbtt_pack_range pr{};
            pr.font_size = STBTT_POINT_SIZE(a.pixel);
            pr.first_unicode_codepoint_in_range = static_cast<int>(kRanges[r].first);
            pr.num_chars = static_cast<int>(a.chars[r].size());
            pr.chardata_for_range = a.chars[r].data();
            ranges.push_back(pr);
        }
        const int ok = stbtt_PackFontRanges(&ctx, data.data(), 0, ranges.data(), static_cast<int>(ranges.size()));
        stbtt_PackEnd(&ctx);
        if (!ok && side < 4096) continue;
        std::vector<std::uint8_t> rgba(alpha.size() * 4);
        for (std::size_t i = 0; i < alpha.size(); ++i) { rgba[i * 4] = rgba[i * 4 + 1] = rgba[i * 4 + 2] = 255; rgba[i * 4 + 3] = alpha[i]; }
        a.texture = render::MapRenderer::create_image_texture(side, side, rgba.data(), true);
        a.size = side;  // reused as the atlas side for the quads
        break;
    }
    return a;
}

float Fonts::ascent(Face face, float size) { return atlas(face, size).ascent; }

float Fonts::measure(Face face, float size, const std::string& text) {
    Atlas& a = atlas(face, size);
    float x = 0;
    std::uint32_t prev = 0;
    for (const std::uint32_t cp : utf8_decode(text)) {
        int r = 0, i = 0;
        const stbtt_packedchar* c = a.find(cp, r, i);
        if (c == nullptr) { c = a.find('?', r, i); ++missing_; }
        if (prev) x += static_cast<float>(stbtt_GetCodepointKernAdvance(&a.info, static_cast<int>(prev), static_cast<int>(cp))) * a.scale;
        x += c->xadvance;
        prev = cp;
    }
    return x;
}

void Fonts::draw(render::MapRenderer& r, Face face, float size, const std::string& text, float x, float baseline, render::Rgba color) {
    Atlas& a = atlas(face, size);
    float pen = std::round(x), by = std::round(baseline);
    std::uint32_t prev = 0;
    for (const std::uint32_t cp : utf8_decode(text)) {
        int range = 0, index = 0;
        if (a.find(cp, range, index) == nullptr) { a.find('?', range, index); }
        if (prev) pen += static_cast<float>(stbtt_GetCodepointKernAdvance(&a.info, static_cast<int>(prev), static_cast<int>(cp))) * a.scale;
        stbtt_aligned_quad q;
        float qx = pen, qy = by;
        stbtt_GetPackedQuad(a.chars[range].data(), a.size, a.size, index, &qx, &qy, &q, 1);
        if (q.x1 > q.x0) r.overlay_image_part(a.texture, q.x0, q.y0, q.x1 - q.x0, q.y1 - q.y0, q.s0, q.t0, q.s1, q.t1, 1.0f, color);
        pen = qx;
        prev = cp;
    }
}

std::vector<std::string> Fonts::wrap(Face face, float size, const std::string& text, float max_width) {
    std::vector<std::string> lines;
    std::string line, word;
    auto flush_word = [&]() {
        if (word.empty()) return;
        const std::string candidate = line.empty() ? word : line + " " + word;
        if (measure(face, size, candidate) <= max_width) { line = candidate; word.clear(); return; }
        if (!line.empty()) { lines.push_back(line); line.clear(); }
        // A word wider than the line: broken between characters.
        std::string part;
        for (const std::uint32_t cp : utf8_decode(word)) {
            const std::string ch = utf8_encode(cp);
            if (!part.empty() && measure(face, size, part + ch) > max_width) { lines.push_back(part); part.clear(); }
            part += ch;
        }
        line = part;
        word.clear();
    };
    for (const std::uint32_t cp : utf8_decode(text)) {
        if (cp == '\n') { flush_word(); lines.push_back(line); line.clear(); }
        else if (cp == ' ') flush_word();
        else word += utf8_encode(cp);
    }
    flush_word();
    if (!line.empty() || lines.empty()) lines.push_back(line);
    return lines;
}

std::string Fonts::ellipsize(Face face, float size, const std::string& text, float max_width) {
    if (measure(face, size, text) <= max_width) return text;
    const std::string dots = "\xE2\x80\xA6";  // …
    std::vector<std::uint32_t> cps = utf8_decode(text);
    while (!cps.empty()) {
        cps.pop_back();
        std::string s;
        for (const std::uint32_t cp : cps) s += utf8_encode(cp);
        while (!s.empty() && s.back() == ' ') s.pop_back();
        if (measure(face, size, s + dots) <= max_width) return s + dots;
    }
    return dots;
}

}  // namespace ui22::native
