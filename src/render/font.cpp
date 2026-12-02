#include "render/font.hpp"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <iterator>

#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include <stb_truetype.h>

#include "map/text.hpp"
#include "render/kerning.hpp"

namespace aeternum::render {

namespace {

constexpr int kAtlasSize = 1024;
constexpr std::uint32_t kReplacement = 0xFFFD;

// Latin-1 and Latin Extended-A, then what Italian and English typography needs (tools/ui_design/font_coverage.js
// over assets/localization): the general punctuation, the euro, the minus sign, and the replacement character.
// Phase 2.11: Latin Extended-B (Ơ ơ Ư ư), the combining marks and Latin Extended Additional (the Vietnamese letters
// with their tones), for the names of the dataset. The first range stays first: glyph() looks it up directly.
struct Range {
    std::uint32_t first, last;
};
constexpr Range kRanges[] = {{0x20, 0x17F},   {0x180, 0x24F},   {0x300, 0x36F},   {0x1E00, 0x1EFF},
                             {0x2010, 0x2030}, {0x20AC, 0x20AC}, {0x2212, 0x2212}, {kReplacement, kReplacement}};

#include "render/latin_tables.inc"

bool is_mark(std::uint32_t cp) { return cp >= 0x300 && cp <= 0x36F; }

// The precomposed letter for a letter and a combining mark, or 0.
std::uint32_t composed(std::uint32_t base, std::uint32_t mark) {
    const auto* end = std::end(kCompose);
    const auto* it = std::lower_bound(std::begin(kCompose), end, std::pair{base, mark},
                                      [](const std::uint32_t (&e)[3], const std::pair<std::uint32_t, std::uint32_t>& k) { return e[0] < k.first || (e[0] == k.first && e[1] < k.second); });
    return it != end && (*it)[0] == base && (*it)[1] == mark ? (*it)[2] : 0;
}

// The uppercase of a lowercase letter of the packed ranges, or 0.
std::uint32_t upper_of(std::uint32_t cp) {
    const auto* end = std::end(kUpper);
    const auto* it = std::lower_bound(std::begin(kUpper), end, cp, [](const std::uint32_t (&e)[2], std::uint32_t k) { return e[0] < k; });
    return it != end && (*it)[0] == cp ? (*it)[1] : 0;
}

bool is_upper(std::uint32_t cp) {
    return std::any_of(std::begin(kUpper), std::end(kUpper), [cp](const std::uint32_t (&e)[2]) { return e[1] == cp; });
}

// Top of a character's outline in font units (its height above the baseline), or 0 if the font lacks it.
int top_of(const stbtt_fontinfo& info, int cp) {
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    return stbtt_GetCodepointBox(&info, cp, &x0, &y0, &x1, &y1) != 0 ? y1 : 0;
}

}  // namespace

std::vector<std::uint32_t> decode_utf8(const std::string& s) {
    std::vector<std::uint32_t> out;
    out.reserve(s.size());
    const auto byte = [&](std::size_t i) { return static_cast<unsigned char>(s[i]); };
    const auto continuation = [&](std::size_t i) { return i < s.size() && (byte(i) & 0xC0u) == 0x80u; };
    for (std::size_t i = 0; i < s.size();) {
        const unsigned char c = byte(i);
        std::size_t n = 0;
        std::uint32_t cp = 0, min = 0;
        if (c < 0x80) {
            n = 1, cp = c;
        } else if ((c & 0xE0u) == 0xC0u) {
            n = 2, cp = c & 0x1Fu, min = 0x80;
        } else if ((c & 0xF0u) == 0xE0u) {
            n = 3, cp = c & 0x0Fu, min = 0x800;
        } else if ((c & 0xF8u) == 0xF0u) {
            n = 4, cp = c & 0x07u, min = 0x10000;
        }
        bool ok = n > 0;
        for (std::size_t k = 1; ok && k < n; ++k) {
            ok = continuation(i + k);
            if (ok) cp = (cp << 6) | (byte(i + k) & 0x3Fu);
        }
        // Overlong forms, surrogates and values past U+10FFFF are not characters.
        if (ok && (cp < min || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF))) ok = false;
        out.push_back(ok ? cp : kReplacement);
        i += ok ? n : 1;
    }
    return out;
}

std::string encode_utf8(std::uint32_t cp) {
    std::string s;
    if (cp < 0x80) {
        s += static_cast<char>(cp);
    } else if (cp < 0x800) {
        s += {static_cast<char>(0xC0 | (cp >> 6)), static_cast<char>(0x80 | (cp & 0x3F))};
    } else if (cp < 0x10000) {
        s += {static_cast<char>(0xE0 | (cp >> 12)), static_cast<char>(0x80 | ((cp >> 6) & 0x3F)), static_cast<char>(0x80 | (cp & 0x3F))};
    } else {
        s += {static_cast<char>(0xF0 | (cp >> 18)), static_cast<char>(0x80 | ((cp >> 12) & 0x3F)),
              static_cast<char>(0x80 | ((cp >> 6) & 0x3F)), static_cast<char>(0x80 | (cp & 0x3F))};
    }
    return s;
}

struct FontAtlas::Face {
    std::vector<unsigned char> data;
    stbtt_fontinfo info{};
    GposKerning gpos;  // when the font has GPOS kerning; otherwise stb_truetype reads the kern table
};

FontAtlas::FontAtlas() = default;

FontAtlas::~FontAtlas() {
    if (texture_ != 0 && gl::DeleteTextures != nullptr) gl::DeleteTextures(1, &texture_);
}

namespace {

std::unique_ptr<std::vector<unsigned char>> read_file(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return nullptr;
    auto data = std::make_unique<std::vector<unsigned char>>(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    return data->empty() ? nullptr : std::move(data);
}

// One call to stb_truetype's packer: some characters of one range, from one font, at one size.
struct PackJob {
    std::size_t range = 0;
    bool fallback = false;
    float font_size = 0;               // as stbtt_pack_range wants it (negative: em size)
    std::vector<int> request;          // the code points asked of the font
    std::vector<std::uint32_t> slot;   // the character each is drawn for (a small-caps lowercase: its capital asked)
    std::vector<stbtt_packedchar> chars;
};

}  // namespace

std::string FontAtlas::load(const std::filesystem::path& ttf, float size, FontOptions options) {
    auto face = std::make_unique<Face>();
    if (auto data = read_file(ttf)) face->data = std::move(*data);
    else return "cannot open font " + ttf.generic_string();
    if (stbtt_InitFont(&face->info, face->data.data(), stbtt_GetFontOffsetForIndex(face->data.data(), 0)) == 0) {
        return "not a TrueType font: " + ttf.generic_string();
    }
    face->gpos.load(face->data.data(), face->data.size(), static_cast<std::uint32_t>(std::max(0, face->info.gpos)));
    std::unique_ptr<Face> fb;  // phase 2.11: the fallback, only while packing
    if (!options.fallback.empty()) {
        fb = std::make_unique<Face>();
        if (auto data = read_file(options.fallback)) fb->data = std::move(*data);
        else return "cannot open font " + options.fallback.generic_string();
        if (stbtt_InitFont(&fb->info, fb->data.data(), stbtt_GetFontOffsetForIndex(fb->data.data(), 0)) == 0) {
            return "not a TrueType font: " + options.fallback.generic_string();
        }
    }
    const float scale = options.size == SizeMode::Em ? stbtt_ScaleForMappingEmToPixels(&face->info, size) : stbtt_ScaleForPixelHeight(&face->info, size);
    const float own_size = options.size == SizeMode::Em ? STBTT_POINT_SIZE(size) : size;

    // What each range asks: the font's own glyphs, then (phase 2.11) the fallback's for the characters the font lacks,
    // in three groups with their own size: lowercase letters, marks and signs at the font's x-height; capitals at its
    // cap height; with small caps, a lowercase letter as the fallback's capital at the font's x-height.
    std::vector<PackJob> jobs;
    for (std::size_t r = 0; r < std::size(kRanges); ++r) {
        PackJob own{r, false, own_size, {}, {}, {}};
        PackJob lower{r, true, 0, {}, {}, {}}, upper{r, true, 0, {}, {}, {}}, caps{r, true, 0, {}, {}, {}};
        for (std::uint32_t cp = kRanges[r].first; cp <= kRanges[r].last; ++cp) {
            if (cp == ' ' || stbtt_FindGlyphIndex(&face->info, static_cast<int>(cp)) != 0) {
                own.request.push_back(static_cast<int>(cp));
                own.slot.push_back(cp);
                continue;
            }
            if (!fb) continue;
            const std::uint32_t capital = options.small_caps ? upper_of(cp) : 0;
            const std::uint32_t asked = capital != 0 ? capital : cp;
            if (stbtt_FindGlyphIndex(&fb->info, static_cast<int>(asked)) == 0) continue;
            PackJob& group = capital != 0 ? caps : (is_upper(cp) ? upper : lower);
            group.request.push_back(static_cast<int>(asked));
            group.slot.push_back(cp);
        }
        if (fb) {
            // The fallback's em size (pixels) that gives its outline `fb_units` the height of the font's `own_units`.
            const float per_unit = stbtt_ScaleForMappingEmToPixels(&fb->info, 1.0f);  // pixels per font unit at a 1 px em
            const auto em = [&](int own_units, int fb_units) {
                const float px = own_units > 0 && fb_units > 0 ? scale * static_cast<float>(own_units) / static_cast<float>(fb_units)
                                                               : scale * stbtt_ScaleForMappingEmToPixels(&fb->info, 1.0f) /
                                                                     stbtt_ScaleForMappingEmToPixels(&face->info, 1.0f);
                return STBTT_POINT_SIZE(px / per_unit);
            };
            const int own_x = top_of(face->info, 'x'), own_h = top_of(face->info, 'H');
            const int fb_x = top_of(fb->info, 'x'), fb_h = top_of(fb->info, 'H');
            lower.font_size = em(own_x, fb_x);
            upper.font_size = em(own_h, fb_h);
            caps.font_size = em(own_x, fb_h);
        }
        for (PackJob* j : {&own, &lower, &upper, &caps})
            if (!j->request.empty()) jobs.push_back(std::move(*j));
    }

    const int oversampling = options.oversampling < 1 ? 1 : options.oversampling;
    // 1024 px holds the ranges up to about 50 px; larger sizes (the title of the main menu) get a larger atlas
    // instead of failing.
    int atlas = kAtlasSize;
    std::vector<unsigned char> bitmap;
    int ok = 0;
    for (; atlas <= 4 * kAtlasSize; atlas *= 2) {
        bitmap.assign(static_cast<std::size_t>(atlas) * static_cast<std::size_t>(atlas), 0);
        stbtt_pack_context pack;
        if (stbtt_PackBegin(&pack, bitmap.data(), atlas, atlas, 0, 2, nullptr) == 0) return "font atlas allocation failed";
        stbtt_PackSetOversampling(&pack, static_cast<unsigned>(oversampling), static_cast<unsigned>(oversampling));
        // One range per call: stb_truetype 1.26 reuses the index of the missing glyph of one range in the next
        // (stbtt_PackFontRangesRenderIntoRects, "missing_glyph"), which reads outside a shorter range. Since phase 2.11
        // only characters the font has are asked, so no missing glyph is packed at all.
        ok = 1;
        for (PackJob& j : jobs) {
            j.chars.assign(j.request.size(), stbtt_packedchar{});
            stbtt_pack_range pr{};
            pr.font_size = j.font_size;
            pr.array_of_unicode_codepoints = j.request.data();
            pr.num_chars = static_cast<int>(j.request.size());
            pr.chardata_for_range = j.chars.data();
            const Face& from = j.fallback ? *fb : *face;
            ok &= stbtt_PackFontRanges(&pack, from.data.data(), 0, &pr, 1) != 0 ? 1 : 0;
        }
        stbtt_PackEnd(&pack);
        if (ok != 0) break;
    }
    if (ok == 0) return "font atlas too small for " + ttf.generic_string();

    face_ = std::move(face);
    options_ = options;
    name_ = ttf.filename().generic_string();
    pixel_height_ = size;
    scale_ = scale;
    int ascent = 0, descent = 0, gap = 0;
    stbtt_GetFontVMetrics(&face_->info, &ascent, &descent, &gap);
    ascent_ = static_cast<float>(ascent) * scale_;
    descent_ = static_cast<float>(descent) * scale_;
    line_gap_ = static_cast<float>(gap) * scale_;
    range_first_.clear();
    range_offset_.clear();
    glyphs_.clear();
    present_.clear();
    fallback_.clear();
    missing_.clear();
    kerning_.clear();
    for (std::size_t r = 0; r < std::size(kRanges); ++r) {
        range_first_.push_back(kRanges[r].first);
        range_offset_.push_back(static_cast<std::uint32_t>(glyphs_.size()));
        const std::size_t n = kRanges[r].last - kRanges[r].first + 1;
        glyphs_.resize(glyphs_.size() + n, GlyphQuad{});
        present_.resize(present_.size() + n, false);
        fallback_.resize(fallback_.size() + n, false);
    }
    for (const PackJob& j : jobs) {
        for (std::size_t i = 0; i < j.slot.size(); ++i) {
            float x = 0, y = 0;
            stbtt_aligned_quad q;
            stbtt_GetPackedQuad(j.chars.data(), atlas, atlas, static_cast<int>(i), &x, &y, &q, 0);
            const std::size_t index = range_offset_[j.range] + (j.slot[i] - kRanges[j.range].first);
            glyphs_[index] = GlyphQuad{q.x0, q.y0, q.x1, q.y1, q.s0, q.t0, q.s1, q.t1, x};
            present_[index] = true;
            fallback_[index] = j.fallback;
        }
    }
    replacement_ = has_glyph(kReplacement) ? kReplacement : '?';
    digit_advance_ = 0;
    for (std::uint32_t d = '0'; d <= '9'; ++d)
        if (const GlyphQuad* g = glyph(d)) digit_advance_ = std::max(digit_advance_, g->advance);

    if (gl::GenTextures == nullptr) return {};  // no OpenGL: metrics only
    if (texture_ == 0) gl::GenTextures(1, &texture_);
    gl::BindTexture(gl::kTexture2D, texture_);
    gl::TexParameteri(gl::kTexture2D, gl::kTextureMinFilter, static_cast<gl::GLint>(gl::kLinear));
    gl::TexParameteri(gl::kTexture2D, gl::kTextureMagFilter, static_cast<gl::GLint>(gl::kLinear));
    gl::TexParameteri(gl::kTexture2D, gl::kTextureWrapS, static_cast<gl::GLint>(gl::kClampToEdge));
    gl::TexParameteri(gl::kTexture2D, gl::kTextureWrapT, static_cast<gl::GLint>(gl::kClampToEdge));
    gl::PixelStorei(gl::kUnpackAlignment, 1);
    gl::TexImage2D(gl::kTexture2D, 0, static_cast<gl::GLint>(gl::kR8), atlas, atlas, 0, gl::kRed, gl::kUnsignedByte, bitmap.data());
    return {};
}

const GlyphQuad* FontAtlas::glyph(std::uint32_t cp) const {
    if (cp >= 0x20 && cp <= 0x17F && !range_offset_.empty()) {  // Latin: the first range, the common case
        const std::uint32_t index = cp - 0x20;
        return index < glyphs_.size() && present_[index] ? &glyphs_[index] : nullptr;
    }
    for (std::size_t r = range_first_.size(); r-- > 0;) {
        if (cp < range_first_[r]) continue;
        const std::uint32_t end = r + 1 < range_offset_.size() ? range_offset_[r + 1] : static_cast<std::uint32_t>(glyphs_.size());
        const std::uint32_t index = range_offset_[r] + (cp - range_first_[r]);
        if (index >= end || !present_[index]) return nullptr;
        return &glyphs_[index];
    }
    return nullptr;
}

bool FontAtlas::from_fallback(std::uint32_t cp) const {
    const GlyphQuad* g = glyph(cp);
    return g != nullptr && fallback_[static_cast<std::size_t>(g - glyphs_.data())];
}

std::size_t FontAtlas::fallback_glyphs() const { return static_cast<std::size_t>(std::count(fallback_.begin(), fallback_.end(), true)); }

std::vector<std::uint32_t> FontAtlas::compose(const std::vector<std::uint32_t>& in) {
    std::vector<std::uint32_t> out;
    out.reserve(in.size());
    for (const std::uint32_t cp : in) {
        if (is_mark(cp) && !out.empty())
            if (const std::uint32_t c = composed(out.back(), cp); c != 0) {
                out.back() = c;
                continue;
            }
        out.push_back(cp);
    }
    return out;
}

std::vector<std::uint32_t> FontAtlas::codepoints(const std::string& text) const {
    std::vector<std::uint32_t> out;
    for (std::uint32_t cp : compose(decode_utf8(text))) {
        if (cp == '\t') cp = ' ';
        if (cp < 0x20) continue;  // control characters are not drawn
        if (glyph(cp) != nullptr) {
            out.push_back(cp);
            continue;
        }
        const bool fold = options_.missing == MissingGlyph::FoldToAscii;
        if (missing_.insert(cp).second) {
            char hex[16];
            std::snprintf(hex, sizeof hex, "U+%04X", static_cast<unsigned>(cp));
            std::cerr << "AETERNUM: font " << name_ << " has no glyph " << hex
                      << (fold ? ", folded to ASCII" : ", drawn as the replacement glyph") << "\n";
        }
        if (!fold) {
            out.push_back(replacement_);
            continue;
        }
        // The closest ASCII letters (e.g. "Ḩalab" -> "Halab").
        for (const char c : map::ascii_fold(encode_utf8(cp))) {
            if (glyph(static_cast<unsigned char>(c)) != nullptr) out.push_back(static_cast<unsigned char>(c));
        }
    }
    return out;
}

float FontAtlas::kerning(std::uint32_t left, std::uint32_t right) const {
    if (!face_) return 0;
    if (from_fallback(left) || from_fallback(right)) return 0;  // phase 2.11: no kerning across two fonts
    const std::uint64_t key = (static_cast<std::uint64_t>(left) << 32) | right;
    if (const auto it = kerning_.find(key); it != kerning_.end()) return it->second;
    int units = 0;
    if (!face_->gpos.empty()) {
        units = face_->gpos.advance(static_cast<std::uint16_t>(stbtt_FindGlyphIndex(&face_->info, static_cast<int>(left))),
                                    static_cast<std::uint16_t>(stbtt_FindGlyphIndex(&face_->info, static_cast<int>(right))));
    } else {
        units = stbtt_GetCodepointKernAdvance(&face_->info, static_cast<int>(left), static_cast<int>(right));
    }
    const float k = static_cast<float>(units) * scale_;
    kerning_.emplace(key, k);
    return k;
}

namespace {
bool is_digit(std::uint32_t cp) { return cp >= '0' && cp <= '9'; }
}  // namespace

float FontAtlas::measure(const std::string& text, float size, float tracking, bool tabular) const {
    if (!loaded()) return 0;
    const float scale = size / pixel_height_;
    float width = 0;
    const auto cps = codepoints(text);
    for (std::size_t i = 0; i < cps.size(); ++i) {
        const bool fixed = tabular && is_digit(cps[i]);
        if (i > 0) width += (fixed || (tabular && is_digit(cps[i - 1])) ? 0.0f : kerning(cps[i - 1], cps[i])) * scale + tracking;
        width += (fixed ? digit_advance_ : glyph(cps[i])->advance) * scale;
    }
    return width;
}

void FontAtlas::layout(const std::string& text, float x, float baseline, float size, float tracking, std::vector<GlyphQuad>& out, bool tabular) const {
    if (!loaded()) return;
    const float scale = size / pixel_height_;
    float pen = x;
    std::uint32_t prev = 0;
    for (const std::uint32_t cp : codepoints(text)) {
        const bool fixed = tabular && is_digit(cp);
        if (prev != 0) pen += (fixed || (tabular && is_digit(prev)) ? 0.0f : kerning(prev, cp)) * scale + tracking;
        const GlyphQuad& g = *glyph(cp);
        // A tabular digit takes the width of the widest digit, centred in it: columns of figures line up.
        const float advance = fixed ? digit_advance_ : g.advance;
        const float shift = fixed ? (digit_advance_ - g.advance) * 0.5f * scale : 0.0f;
        out.push_back(GlyphQuad{pen + shift + g.x0 * scale, baseline + g.y0 * scale, pen + shift + g.x1 * scale, baseline + g.y1 * scale, g.s0, g.t0,
                                g.s1, g.t1, advance * scale});
        pen += advance * scale;
        prev = cp;
    }
}

std::vector<std::string> FontAtlas::wrap(const std::string& text, float size, float width, float tracking) const {
    std::vector<std::string> lines;
    std::string line, word;
    const auto flush_word = [&]() {
        if (word.empty()) return;
        const std::string candidate = line.empty() ? word : line + " " + word;
        if (measure(candidate, size, tracking) <= width) {
            line = candidate;
            word.clear();
            return;
        }
        if (!line.empty()) {
            lines.push_back(line);
            line.clear();
        }
        if (measure(word, size, tracking) <= width) {
            line = word;
            word.clear();
            return;
        }
        // A word wider than the line: broken between characters.
        std::string part;
        for (const std::uint32_t cp : decode_utf8(word)) {
            const std::string ch = encode_utf8(cp);
            if (!part.empty() && measure(part + ch, size, tracking) > width) {
                lines.push_back(part);
                part.clear();
            }
            part += ch;
        }
        line = part;
        word.clear();
    };
    for (const std::uint32_t cp : decode_utf8(text)) {
        if (cp == '\n') {
            flush_word();
            lines.push_back(line);
            line.clear();
        } else if (cp == ' ' || cp == '\t') {
            flush_word();
        } else {
            word += encode_utf8(cp);
        }
    }
    flush_word();
    if (!line.empty() || lines.empty()) lines.push_back(line);
    return lines;
}

std::string FontAtlas::ellipsize(const std::string& text, float size, float width, float tracking) const {
    if (measure(text, size, tracking) <= width) return text;
    const std::string dots = has_glyph(0x2026) ? "\xE2\x80\xA6" : "...";
    // Phase 2.10: in one pass. The widths of every prefix are summed once, in the order measure() sums them, then the
    // longest prefix (trailing spaces dropped) whose width with the dots fits is taken: the same result as measuring
    // each shorter string again (which cost O(n²) and made the long labels of the war tab's buttons slow).
    const std::vector<std::uint32_t> cps = compose(decode_utf8(text));  // the letters of the text, cut between them
    const std::vector<std::uint32_t> dcps = codepoints(dots);   // what is drawn for the dots
    const float scale = size / pixel_height_;
    // What measure() draws for each letter (a control character nothing, a missing one its replacement or its ASCII
    // folding): the drawn glyphs in order, and after how many of them each letter of the text ends.
    std::vector<std::uint32_t> drawn;
    std::vector<std::size_t> ends(cps.size(), 0);
    for (std::size_t i = 0; i < cps.size(); ++i) {
        for (const std::uint32_t g : codepoints(encode_utf8(cps[i]))) drawn.push_back(g);
        ends[i] = drawn.size();
    }
    std::vector<float> prefix(drawn.size() + 1, 0.0f);
    for (std::size_t i = 0; i < drawn.size(); ++i) {
        float w = prefix[i];
        if (i > 0) w += kerning(drawn[i - 1], drawn[i]) * scale + tracking;
        prefix[i + 1] = w + glyph(drawn[i])->advance * scale;
    }
    for (std::size_t len = cps.size(); len-- > 0;) {
        std::size_t end = len;
        while (end > 0 && cps[end - 1] == ' ') --end;
        if (end == 0) break;  // nothing left but the dots
        const std::size_t n = ends[end - 1];  // glyphs drawn for the kept letters
        float w = prefix[n];
        for (std::size_t j = 0; j < dcps.size(); ++j) {
            if (n > 0 || j > 0) w += kerning(j == 0 ? drawn[n - 1] : dcps[j - 1], dcps[j]) * scale + tracking;
            w += glyph(dcps[j])->advance * scale;
        }
        if (w <= width) {
            std::string s;
            for (std::size_t k = 0; k < end; ++k) s += encode_utf8(cps[k]);
            return s + dots;
        }
    }
    return measure(dots, size, tracking) <= width ? dots : std::string{};
}

}  // namespace aeternum::render
