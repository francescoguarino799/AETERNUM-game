#include "render/font.hpp"

#include <fstream>
#include <iterator>

#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include <stb_truetype.h>

#include "map/text.hpp"

namespace aeternum::render {

namespace {

constexpr int kAtlasSize = 1024;
constexpr std::uint32_t kFirst = 32;
constexpr std::uint32_t kLast = 383;  // Latin-1 Supplement + Latin Extended-A

std::vector<std::uint32_t> decode_utf8(const std::string& s) {
    std::vector<std::uint32_t> out;
    for (std::size_t i = 0; i < s.size();) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        std::uint32_t cp = c;
        std::size_t n = 1;
        if (c >= 0xF0 && i + 3 < s.size()) {
            cp = ((c & 0x07u) << 18) | ((static_cast<unsigned char>(s[i + 1]) & 0x3Fu) << 12) |
                 ((static_cast<unsigned char>(s[i + 2]) & 0x3Fu) << 6) | (static_cast<unsigned char>(s[i + 3]) & 0x3Fu);
            n = 4;
        } else if (c >= 0xE0 && i + 2 < s.size()) {
            cp = ((c & 0x0Fu) << 12) | ((static_cast<unsigned char>(s[i + 1]) & 0x3Fu) << 6) |
                 (static_cast<unsigned char>(s[i + 2]) & 0x3Fu);
            n = 3;
        } else if (c >= 0xC0 && i + 1 < s.size()) {
            cp = ((c & 0x1Fu) << 6) | (static_cast<unsigned char>(s[i + 1]) & 0x3Fu);
            n = 2;
        }
        out.push_back(cp);
        i += n;
    }
    return out;
}

}  // namespace

FontAtlas::~FontAtlas() {
    if (texture_ != 0 && gl::DeleteTextures != nullptr) gl::DeleteTextures(1, &texture_);
}

std::string FontAtlas::load(const std::filesystem::path& ttf, float pixel_height) {
    std::ifstream in(ttf, std::ios::binary);
    if (!in) return "cannot open font " + ttf.generic_string();
    const std::vector<unsigned char> data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    stbtt_fontinfo info;
    if (data.empty() || stbtt_InitFont(&info, data.data(), stbtt_GetFontOffsetForIndex(data.data(), 0)) == 0) {
        return "not a TrueType font: " + ttf.generic_string();
    }
    // 1024 px holds the range up to about 50 px; larger sizes (the title of the
    // main menu) get a 2048 px atlas instead of failing.
    int atlas = kAtlasSize;
    std::vector<unsigned char> bitmap;
    std::vector<stbtt_packedchar> packed(kLast - kFirst + 1);
    int ok = 0;
    for (; atlas <= 2 * kAtlasSize && ok == 0; atlas *= 2) {
        bitmap.assign(static_cast<std::size_t>(atlas) * static_cast<std::size_t>(atlas), 0);
        stbtt_pack_context pack;
        if (stbtt_PackBegin(&pack, bitmap.data(), atlas, atlas, 0, 2, nullptr) == 0) return "font atlas allocation failed";
        stbtt_PackSetOversampling(&pack, 2, 2);
        ok = stbtt_PackFontRange(&pack, data.data(), 0, pixel_height, static_cast<int>(kFirst), static_cast<int>(kLast - kFirst + 1),
                                 packed.data());
        stbtt_PackEnd(&pack);
        if (ok != 0) break;
    }
    if (ok == 0) return "font atlas too small for " + ttf.generic_string();

    int ascent = 0, descent = 0, gap = 0;
    stbtt_GetFontVMetrics(&info, &ascent, &descent, &gap);
    ascent_ = static_cast<float>(ascent) * stbtt_ScaleForPixelHeight(&info, pixel_height);
    pixel_height_ = pixel_height;
    first_ = kFirst;
    glyphs_.clear();
    present_.clear();
    for (std::uint32_t cp = kFirst; cp <= kLast; ++cp) {
        float x = 0, y = 0;
        stbtt_aligned_quad q;
        stbtt_GetPackedQuad(packed.data(), atlas, atlas, static_cast<int>(cp - kFirst), &x, &y, &q, 0);
        glyphs_.push_back(GlyphQuad{q.x0, q.y0, q.x1, q.y1, q.s0, q.t0, q.s1, q.t1, x});
        present_.push_back(cp == ' ' || stbtt_FindGlyphIndex(&info, static_cast<int>(cp)) != 0);
    }
    if (texture_ == 0) gl::GenTextures(1, &texture_);
    gl::BindTexture(gl::kTexture2D, texture_);
    gl::TexParameteri(gl::kTexture2D, gl::kTextureMinFilter, static_cast<gl::GLint>(gl::kLinear));
    gl::TexParameteri(gl::kTexture2D, gl::kTextureMagFilter, static_cast<gl::GLint>(gl::kLinear));
    gl::TexParameteri(gl::kTexture2D, gl::kTextureWrapS, static_cast<gl::GLint>(gl::kClampToEdge));
    gl::TexParameteri(gl::kTexture2D, gl::kTextureWrapT, static_cast<gl::GLint>(gl::kClampToEdge));
    gl::PixelStorei(gl::kUnpackAlignment, 1);
    gl::TexImage2D(gl::kTexture2D, 0, static_cast<gl::GLint>(gl::kR8), atlas, atlas, 0, gl::kRed,
                   gl::kUnsignedByte, bitmap.data());
    return {};
}

const GlyphQuad* FontAtlas::glyph(std::uint32_t cp) const {
    if (cp < first_ || cp - first_ >= glyphs_.size() || !present_[cp - first_]) return nullptr;
    return &glyphs_[cp - first_];
}

std::vector<std::uint32_t> FontAtlas::codepoints(const std::string& text) const {
    std::vector<std::uint32_t> out;
    for (const std::uint32_t cp : decode_utf8(text)) {
        if (glyph(cp) != nullptr) {
            out.push_back(cp);
            continue;
        }
        // Not in the font: the closest ASCII letters (e.g. "Ḩalab" -> "Halab").
        std::string utf8;
        if (cp < 0x80) utf8 += static_cast<char>(cp);
        else if (cp < 0x800) utf8 += {static_cast<char>(0xC0 | (cp >> 6)), static_cast<char>(0x80 | (cp & 0x3F))};
        else if (cp < 0x10000) {
            utf8 += {static_cast<char>(0xE0 | (cp >> 12)), static_cast<char>(0x80 | ((cp >> 6) & 0x3F)),
                     static_cast<char>(0x80 | (cp & 0x3F))};
        }
        for (const char c : map::ascii_fold(utf8)) {
            if (glyph(static_cast<unsigned char>(c)) != nullptr) out.push_back(static_cast<unsigned char>(c));
        }
    }
    return out;
}

float FontAtlas::measure(const std::string& text, float size, float tracking) const {
    if (!loaded()) return 0;
    const float scale = size / pixel_height_;
    float width = 0;
    const auto cps = codepoints(text);
    for (std::size_t i = 0; i < cps.size(); ++i) {
        width += glyph(cps[i])->advance * scale + (i + 1 < cps.size() ? tracking : 0.0f);
    }
    return width;
}

void FontAtlas::layout(const std::string& text, float x, float baseline, float size, float tracking,
                       std::vector<GlyphQuad>& out) const {
    if (!loaded()) return;
    const float scale = size / pixel_height_;
    float pen = x;
    for (const std::uint32_t cp : codepoints(text)) {
        const GlyphQuad& g = *glyph(cp);
        out.push_back(GlyphQuad{pen + g.x0 * scale, baseline + g.y0 * scale, pen + g.x1 * scale, baseline + g.y1 * scale,
                                g.s0, g.t0, g.s1, g.t1, g.advance * scale});
        pen += g.advance * scale + tracking;
    }
}

}  // namespace aeternum::render
