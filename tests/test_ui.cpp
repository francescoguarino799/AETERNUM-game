// Phase 2.2b: the interface's foundation (src/ui, render/font, render/clip). No OpenGL: fonts are loaded for their
// metrics, frames are drawn into a RecordingCanvas, input is fed as ui::Event.

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <set>
#include <sstream>
#include <string>

#include <nlohmann/json.hpp>

#include "map/text.hpp"
#include "render/clip.hpp"
#include "render/font.hpp"
#include "ui/components.hpp"
#include "ui/context.hpp"
#include "ui/layout.hpp"
#include "ui/palette.hpp"

using namespace aeternum;

namespace {

const std::filesystem::path kRoot = AETERNUM_SOURCE_DIR;

std::string read_file(const std::filesystem::path& p) {
    std::ifstream in(p, std::ios::binary);
    std::ostringstream s;
    s << in.rdbuf();
    return s.str();
}

bool valid_utf8(const std::string& s) {
    for (const std::uint32_t cp : render::decode_utf8(s)) {
        if (cp == 0xFFFD) return false;
    }
    return true;
}

// Every string of a localisation file (values only, recursively).
void collect_strings(const nlohmann::json& j, std::vector<std::string>& out) {
    if (j.is_string()) out.push_back(j.get<std::string>());
    else if (j.is_object() || j.is_array()) {
        for (const auto& v : j) collect_strings(v, out);
    }
}

render::FontAtlas& font(const char* file, render::FontOptions options) {
    static std::map<std::string, std::unique_ptr<render::FontAtlas>> cache;
    const std::string key = std::string(file) + std::to_string(static_cast<int>(options.size)) + std::to_string(static_cast<int>(options.missing));
    auto& slot = cache[key];
    if (!slot) {
        slot = std::make_unique<render::FontAtlas>();
        const std::string e = slot->load(kRoot / "assets/fonts" / file, 16.0f, options);
        EXPECT_EQ(e, "");
    }
    return *slot;
}

render::FontOptions ui_options() {
    render::FontOptions o;
    o.size = render::SizeMode::Em;
    o.missing = render::MissingGlyph::Replace;
    o.oversampling = 1;
    return o;
}

// A context with the real theme, fonts and icons, drawing into a recording.
struct Harness {
    ui::Theme theme;
    ui::Fonts fonts;
    ui::Icons icons;
    std::unique_ptr<ui::Context> ctx;
    ui::RecordingCanvas canvas;
    double t = 100.0;
    float w = 1600, h = 900, scale = 1.0f;

    Harness() {
        EXPECT_EQ(theme.load(kRoot / "assets/ui/theme/tokens.json"), "");
        EXPECT_EQ(fonts.load(theme, kRoot), "");
        EXPECT_EQ(icons.load(kRoot / "assets/ui/icons/lucide.json"), "");
        ctx = std::make_unique<ui::Context>(theme, fonts, &icons);
    }
    void frame(const std::function<void(ui::Context&)>& draw, double dt = 1.0 / 60.0) {
        ctx->begin_frame(w, h, scale, t);
        draw(*ctx);
        canvas = ui::RecordingCanvas{};
        ctx->end_frame(canvas);
        t += dt;
    }
    bool event(ui::Event e) { return ctx->handle(e); }
    bool move(float x, float y) { return event(ui::Event{ui::Event::Type::MouseMove, x * scale, y * scale}); }
    bool click(float x, float y) {
        const bool a = event(ui::Event{ui::Event::Type::MouseDown, x * scale, y * scale});
        const bool b = event(ui::Event{ui::Event::Type::MouseUp, x * scale, y * scale});
        return a || b;
    }
    bool wheel(float x, float y, float notches) {
        ui::Event e{ui::Event::Type::Wheel, x * scale, y * scale};
        e.wheel = notches;
        return event(e);
    }
    bool key(ui::Key k, bool shift = false) {
        ui::Event e{ui::Event::Type::KeyDown};
        e.key = k;
        e.shift = shift;
        return event(e);
    }
};

}  // namespace

// ---------------------------------------------------------------- UTF-8

TEST(UiUtf8, DecodesValidSequences) {
    const auto cps = render::decode_utf8("a\xC3\xA8\xE2\x82\xAC\xF0\x9F\x8F\xB0");  // a è € 🏰
    ASSERT_EQ(cps.size(), 4u);
    EXPECT_EQ(cps[0], 0x61u);
    EXPECT_EQ(cps[1], 0xE8u);
    EXPECT_EQ(cps[2], 0x20ACu);
    EXPECT_EQ(cps[3], 0x1F3F0u);
    for (const std::uint32_t cp : cps) EXPECT_EQ(render::decode_utf8(render::encode_utf8(cp)), std::vector<std::uint32_t>{cp});
}

TEST(UiUtf8, InvalidSequencesBecomeReplacementOneByteAtATime) {
    EXPECT_EQ(render::decode_utf8("\xC0\xAF"), (std::vector<std::uint32_t>{0xFFFD, 0xFFFD}));  // overlong
    EXPECT_EQ(render::decode_utf8("\xE2\x82"), (std::vector<std::uint32_t>{0xFFFD, 0xFFFD}));  // cut
    EXPECT_EQ(render::decode_utf8("\xED\xA0\x80"), (std::vector<std::uint32_t>{0xFFFD, 0xFFFD, 0xFFFD}));  // surrogate
    EXPECT_EQ(render::decode_utf8("a\xFF" "b"), (std::vector<std::uint32_t>{'a', 0xFFFD, 'b'}));
    EXPECT_EQ(render::decode_utf8("\xE2\x82" "A"), (std::vector<std::uint32_t>{0xFFFD, 0xFFFD, 'A'}));  // the next character survives
}

// ---------------------------------------------------------------- fonts

TEST(UiFont, SizeModesMeanWhatTheySay) {
    render::FontOptions legacy;
    render::FontAtlas& px = font("SourceSans3-Regular.ttf", legacy);
    EXPECT_NEAR(px.ascent(16) - px.descent(16), 16.0f, 0.01f);  // ascent to descent
    render::FontAtlas& em = font("SourceSans3-Regular.ttf", ui_options());
    // Source Sans 3 (hhea): 1000 units per em, ascent 1000, descent -326: the em square is 16 px, the box larger.
    EXPECT_NEAR(em.ascent(16), 16.0f, 0.01f);
    EXPECT_NEAR(em.descent(16), -5.216f, 0.01f);
    EXPECT_GT(em.measure("Venezia", 16), px.measure("Venezia", 16) * 1.3f);
}

TEST(UiFont, KerningIsAppliedAlikeInMeasureAndLayout) {
    render::FontAtlas& f = font("SourceSans3-Regular.ttf", ui_options());
    EXPECT_LT(f.kerning('A', 'V'), 0.0f);
    EXPECT_LT(f.measure("AV", 16), f.measure("A", 16) + f.measure("V", 16));
    for (const std::string s : {"AVAWAY", "Tolosa, 1444", "L\xE2\x80\x99" "imperatore \xE2\x80\x94 \xE2\x82\xAC 3,5"}) {
        std::vector<render::GlyphQuad> q;
        f.layout(s, 10.0f, 0.0f, 16.0f, 0.0f, q);
        ASSERT_FALSE(q.empty());
        // The pen after the last glyph, with the same kerning, is where measure() ends.
        float pen = 10.0f;
        std::vector<std::uint32_t> cps = render::decode_utf8(s);
        for (std::size_t i = 0; i < cps.size(); ++i) {
            if (i > 0) pen += f.kerning(cps[i - 1], cps[i]);
            pen += q[i].advance;
        }
        EXPECT_NEAR(pen - 10.0f, f.measure(s, 16), 0.01f) << s;
    }
}

TEST(UiFont, ExtendedPunctuationEuroAndMinusHaveRealGlyphs) {
    render::FontAtlas& f = font("SourceSans3-Regular.ttf", ui_options());
    for (const std::uint32_t cp : {0x2013u, 0x2014u, 0x2018u, 0x2019u, 0x201Cu, 0x201Du, 0x2022u, 0x2026u, 0x20ACu, 0x2212u, 0xABu, 0xBBu}) {
        EXPECT_TRUE(f.has_glyph(cp)) << std::hex << cp;
    }
}

TEST(UiFont, MissingCharacterIsVisibleAndLogged) {
    render::FontAtlas& f = font("SourceSans3-Semibold.ttf", ui_options());
    const std::string han = "\xE4\xB8\x80";  // U+4E00, in no font of the game
    EXPECT_GT(f.measure(han, 16), 0.0f);    // drawn as the replacement glyph, not dropped
    EXPECT_FLOAT_EQ(f.measure(han, 16), f.measure("\xEF\xBF\xBD", 16));
    EXPECT_TRUE(f.missing().contains(0x4E00u));
    // The map's names keep folding to ASCII, and say so too.
    render::FontAtlas& map = font("IMFeENsc28P.ttf", render::FontOptions{});
    const std::string halab = "\xE1\xB8\xA8" "alab";  // Ḩalab
    EXPECT_FLOAT_EQ(map.measure(halab, 16), map.measure(map::ascii_fold(halab), 16));
    EXPECT_TRUE(map.missing().contains(0x1E28u));
}

TEST(UiFont, WrapAndEllipsisNeverCutACharacter) {
    render::FontAtlas& f = font("SourceSans3-Regular.ttf", ui_options());
    const std::string text = "Città già più così perché — l\xE2\x80\x99" "età dell\xE2\x80\x99" "oro: 1.250 € «subito» "
                             "Supercalifragilistichespiralidosoèàùì";
    for (const float width : {40.0f, 73.0f, 120.0f, 260.0f}) {
        const auto lines = f.wrap(text, 16, width);
        ASSERT_FALSE(lines.empty());
        for (const std::string& l : lines) {
            EXPECT_TRUE(valid_utf8(l)) << l;
            EXPECT_LE(f.measure(l, 16), width + 0.01f) << l;
        }
        const std::string cut = f.ellipsize(text, 16, width);
        EXPECT_TRUE(valid_utf8(cut)) << cut;
        EXPECT_LE(f.measure(cut, 16), width + 0.01f);
        EXPECT_EQ(cut.substr(cut.size() - 3), "\xE2\x80\xA6");
    }
    EXPECT_EQ(f.ellipsize("Venezia", 16, 500), "Venezia");
    EXPECT_EQ(f.wrap("uno\ndue", 16, 500), (std::vector<std::string>{"uno", "due"}));
}

// Every character of the Italian and English strings has a glyph in the interface's typefaces.
TEST(UiFont, LocalisationCorpusIsCovered) {
    std::vector<std::string> strings;
    for (const char* lang : {"it", "en"}) collect_strings(nlohmann::json::parse(read_file(kRoot / "assets/localization" / (std::string(lang) + ".json"))), strings);
    ASSERT_GT(strings.size(), 40u);
    for (const char* file : {"SourceSans3-Regular.ttf", "SourceSans3-Semibold.ttf"}) {
        render::FontAtlas& f = font(file, ui_options());
        std::set<std::uint32_t> missing;
        for (const std::string& s : strings) {
            EXPECT_TRUE(valid_utf8(s)) << s;
            for (const std::uint32_t cp : render::decode_utf8(s)) {
                if (cp >= 0x20 && !f.has_glyph(cp)) missing.insert(cp);
            }
        }
        EXPECT_TRUE(missing.empty()) << file << ": " << missing.size() << " characters without a glyph, first U+" << std::hex
                                     << (missing.empty() ? 0u : *missing.begin());
    }
}

// ---------------------------------------------------------------- clip and shapes

TEST(UiClip, NestedClipsIntersect) {
    const render::ClipRect a{0, 0, 100, 100}, b{50, 20, 100, 30};
    const render::ClipRect c = render::intersect(a, b);
    EXPECT_FLOAT_EQ(c.x, 50);
    EXPECT_FLOAT_EQ(c.w, 50);
    EXPECT_FLOAT_EQ(c.h, 30);
    EXPECT_TRUE(render::intersect(c, render::ClipRect{0, 60, 100, 10}).empty());
}

TEST(UiClip, ScissorBoxIsFramebufferPixelsFromTheBottom) {
    // Logical 10,20 120x40 at 150% on a 1920x1080 framebuffer.
    const auto fb = render::to_framebuffer(render::ClipRect{10, 20, 120, 40}, 1.5f);
    EXPECT_FLOAT_EQ(fb.x, 15);
    EXPECT_FLOAT_EQ(fb.h, 60);
    const auto box = render::scissor_box(fb, 1920, 1080);
    EXPECT_EQ(box, (std::array<int, 4>{15, 1080 - 90, 180, 60}));
    // Half pixels: the pixels whose centre is inside; and never outside the framebuffer.
    EXPECT_EQ(render::scissor_box(render::ClipRect{0.4f, 0.6f, 10.0f, 10.0f}, 100, 100), (std::array<int, 4>{0, 89, 10, 10}));
    EXPECT_EQ(render::scissor_box(render::ClipRect{-50, -50, 400, 400}, 100, 100), (std::array<int, 4>{0, 0, 100, 100}));
}

TEST(UiClip, RoundedOutlineStaysInsideAndScalesItsSegments) {
    EXPECT_EQ(render::corner_steps(1), 2);
    EXPECT_EQ(render::corner_steps(10), 5);
    EXPECT_EQ(render::corner_steps(40), 8);
    const auto pts = render::rounded_outline(10, 20, 100, 50, 6, render::corner_steps(6));
    EXPECT_EQ(pts.size(), 4u * 4u);
    for (const auto& p : pts) {
        EXPECT_GE(p[0], 10 - 1e-3f);
        EXPECT_LE(p[0], 110 + 1e-3f);
        EXPECT_GE(p[1], 20 - 1e-3f);
        EXPECT_LE(p[1], 70 + 1e-3f);
    }
    EXPECT_NEAR(pts.front()[0], 104, 1e-3f);  // the top of the top right corner
    EXPECT_NEAR(pts.front()[1], 20, 1e-3f);
}

// ---------------------------------------------------------------- layout

TEST(UiLayout, RowSharesFreeSpaceWithGapAndPadding) {
    const ui::Rect area{0, 0, 300, 40};
    const auto l = ui::arrange(ui::Axis::Row, area, {{50}, {0, 1}, {0, 2}}, 10, ui::Insets::all(5));
    ASSERT_EQ(l.rects.size(), 3u);
    EXPECT_FLOAT_EQ(l.rects[0].x, 5);
    EXPECT_FLOAT_EQ(l.rects[0].w, 50);
    EXPECT_FLOAT_EQ(l.rects[1].x, 65);
    EXPECT_FLOAT_EQ(l.rects[1].w, 220.0f / 3);  // (290 inside - 20 of gaps - 50) shared 1:2
    EXPECT_FLOAT_EQ(l.rects[2].w, 440.0f / 3);
    EXPECT_FLOAT_EQ(l.rects[2].x + l.rects[2].w, 295);
    EXPECT_FLOAT_EQ(l.rects[1].h, 30);   // stretched across
    EXPECT_FALSE(l.overflow);
}

TEST(UiLayout, MaximumsFreezeAndTheRestGoesToOthers) {
    ui::Item capped{0, 1};
    capped.main.max = 40;
    const auto l = ui::arrange(ui::Axis::Row, ui::Rect{0, 0, 200, 10}, {capped, {0, 1}});
    EXPECT_FLOAT_EQ(l.rects[0].w, 40);
    EXPECT_FLOAT_EQ(l.rects[1].w, 160);
}

TEST(UiLayout, ShortageShrinksToMinimumsThenSaysOverflow) {
    ui::Item a{100}, b{100};
    a.main.min = 80, b.main.min = 30;
    const auto fits = ui::arrange(ui::Axis::Row, ui::Rect{0, 0, 150, 10}, {a, b});
    EXPECT_FALSE(fits.overflow);
    EXPECT_NEAR(fits.rects[0].w + fits.rects[1].w, 150, 0.01f);
    EXPECT_GE(fits.rects[0].w, 80);
    const auto over = ui::arrange(ui::Axis::Row, ui::Rect{0, 0, 90, 10}, {a, b});
    EXPECT_TRUE(over.overflow);  // explicit, not a silent overlap
    EXPECT_FLOAT_EQ(over.rects[0].w, 80);
    EXPECT_FLOAT_EQ(over.rects[1].w, 30);
}

TEST(UiLayout, ColumnAlignsAcrossAndJustifies) {
    ui::Item i{20};
    i.cross = 40;
    const auto l = ui::arrange(ui::Axis::Column, ui::Rect{0, 0, 100, 100}, {i, i}, 10, {}, ui::Align::Center, ui::Align::End);
    EXPECT_FLOAT_EQ(l.rects[0].x, 30);
    EXPECT_FLOAT_EQ(l.rects[0].w, 40);
    EXPECT_FLOAT_EQ(l.rects[0].y, 50);  // 100 - 50 used
    EXPECT_FLOAT_EQ(l.rects[1].y, 80);
    ui::Rect r{0, 0, 100, 100};
    const ui::Rect top = ui::take_top(r, 30, 5);
    EXPECT_FLOAT_EQ(top.h, 30);
    EXPECT_FLOAT_EQ(r.y, 35);
    EXPECT_FLOAT_EQ(r.h, 65);
}

// ---------------------------------------------------------------- theme and icons

TEST(UiTheme, LoadsTheTokensAndRejectsWhatIsMissing) {
    ui::Theme t;
    ASSERT_EQ(t.load(kRoot / "assets/ui/theme/tokens.json"), "");
    EXPECT_EQ(t.color("surface.primary").r, 0x18);
    EXPECT_EQ(t.color("surface.overlay").a, 153);  // alpha 0.6
    EXPECT_FLOAT_EQ(t.size("font.md"), 16);
    EXPECT_FLOAT_EQ(t.size("radius.modal"), 10);
    EXPECT_EQ(t.font_file("ui"), "assets/fonts/SourceSans3-Regular.ttf");
    const ui::Rgba magenta = t.color("no.such.token");  // a typo is impossible to miss
    EXPECT_EQ(magenta.r, 255);
    EXPECT_EQ(magenta.g, 0);

    const std::string text = read_file(kRoot / "assets/ui/theme/tokens.json");
    nlohmann::json j = nlohmann::json::parse(text);
    j["color"].erase("focus.ring");
    ui::Theme missing;
    EXPECT_NE(missing.load_text(j.dump()).find("focus.ring"), std::string::npos);
    EXPECT_FALSE(missing.loaded());
    j = nlohmann::json::parse(text);
    j["contrast_pairs"][0]["fg"] = "text.nowhere";
    ui::Theme broken;
    EXPECT_NE(broken.load_text(j.dump()).find("text.nowhere"), std::string::npos);
    j = nlohmann::json::parse(text);
    j["color"]["text.primary"]["hex"] = "F2EFE6";
    EXPECT_NE(ui::Theme{}.load_text(j.dump()).find("text.primary"), std::string::npos);
}

// src/ui/palette.hpp is generated from the tokens (tools/ui_design/tokens_to_cpp.js): it must not drift from them.
TEST(UiTheme, GeneratedPaletteMatchesTheTokens) {
    ui::Theme t;
    ASSERT_EQ(t.load(kRoot / "assets/ui/theme/tokens.json"), "");
    const nlohmann::json j = nlohmann::json::parse(read_file(kRoot / "assets/ui/theme/tokens.json"));
    EXPECT_EQ(std::size(ui::palette::kAll), j.at("color").size());
    for (const auto& [token, color] : ui::palette::kAll) {
        ASSERT_TRUE(t.has(token)) << token;
        const ui::Rgba expected = t.color(token);
        EXPECT_EQ(color.r, expected.r) << token;
        EXPECT_EQ(color.g, expected.g) << token;
        EXPECT_EQ(color.b, expected.b) << token;
        EXPECT_EQ(color.a, expected.a) << token;
    }
}

TEST(UiIcons, LucideReleaseIsRecordedAndComplete) {
    ui::Icons icons;
    ASSERT_EQ(icons.load(kRoot / "assets/ui/icons/lucide.json"), "");
    EXPECT_EQ(icons.version(), "0.460.0");
    EXPECT_NE(icons.source().find("ISC"), std::string::npos);
    EXPECT_TRUE(std::filesystem::exists(kRoot / "assets/ui/icons/LICENSE-lucide.txt"));
    for (const std::string& name : ui::Icons::required()) {
        const auto* paths = icons.find(name);
        ASSERT_NE(paths, nullptr) << name;
        for (const ui::IconPath& p : *paths) {
            for (const auto& pt : p.points) {
                EXPECT_GE(pt[0], 0.0f);
                EXPECT_LE(pt[0], 24.0f);
                EXPECT_GE(pt[1], 0.0f);
                EXPECT_LE(pt[1], 24.0f);
            }
        }
    }
    EXPECT_NE(ui::Icons{}.load_text(R"({"icons":{"play":[]}})").find("missing icon"), std::string::npos);
    Harness hs;
    hs.frame([](ui::Context& c) { c.icon("check", ui::Rect{0, 0, 24, 24}, ui::Rgba{255, 255, 255, 255}); });
    int lines = 0;
    for (const auto& cmd : hs.canvas.commands) lines += cmd.kind == ui::RecordingCanvas::Command::Kind::Line;
    EXPECT_EQ(lines, 2);  // M20 6 9 17 l-5-5: two strokes
}

// ---------------------------------------------------------------- input

TEST(UiInput, PanelTakesItsEmptyAreasAndTheMapGetsTheRest) {
    Harness hs;
    const auto draw = [](ui::Context& c) { (void)ui::panel(c, "panel", ui::Rect{1000, 60, 500, 700}, "Venezia"); };
    hs.frame(draw);
    EXPECT_TRUE(hs.click(1200, 500));   // an empty spot of the panel: not the map's (U14)
    hs.frame(draw);
    EXPECT_FALSE(hs.click(400, 500));   // the map
    EXPECT_FALSE(hs.move(400, 500));
    EXPECT_TRUE(hs.move(1200, 500));
}

TEST(UiInput, TopLayerFirstAndTooltipsTakeNothing) {
    Harness hs;
    int under = 0, over = 0;
    const auto draw = [&](ui::Context& c) {
        c.set_layer(ui::Layer::Panel);
        if (ui::button(c, "under", "Sotto", ui::Rect{100, 100, 200, 38})) ++under;
        c.set_layer(ui::Layer::Overlay);
        if (ui::button(c, "over", "Sopra", ui::Rect{150, 100, 200, 38})) ++over;
        c.set_layer(ui::Layer::Hud);
        c.tooltip("over", "Un suggerimento lungo abbastanza da coprire il pulsante di sotto");
    };
    hs.frame(draw);
    hs.click(200, 110);  // both are there: the higher layer wins, though the lower was drawn later in the code
    hs.frame(draw);
    EXPECT_EQ(over, 1);
    EXPECT_EQ(under, 0);
    hs.click(120, 110);
    hs.frame(draw);
    EXPECT_EQ(under, 1);
    // The tooltip shows after a hover, and a click on it reaches what is below.
    hs.move(200, 110);
    hs.frame(draw);
    hs.frame(draw, 0.5);
    hs.frame(draw);
    const auto tip = hs.ctx->tooltip_shown();
    ASSERT_TRUE(tip.has_value());
    EXPECT_LE(tip->rect.x + tip->rect.w, hs.w);
    const float tx = tip->rect.x + tip->rect.w - 4, ty = tip->rect.y + tip->rect.h - 4;
    ASSERT_GT(ty, 138.0f);       // a point of the tooltip outside both buttons
    EXPECT_FALSE(hs.click(tx, ty));  // goes to the map
}

TEST(UiInput, DisabledButtonSaysWhyAndDoesNothing) {
    Harness hs;
    int clicks = 0;
    ui::ButtonOptions o;
    o.enabled = false;
    o.reason = "Servono 50 ducati";
    const auto draw = [&](ui::Context& c) {
        if (ui::button(c, "recruit", "Arruola", ui::Rect{100, 100, 160, 38}, o)) ++clicks;
    };
    hs.frame(draw);
    EXPECT_TRUE(hs.click(150, 110));  // taken: it does not fall through to the map
    hs.move(150, 110);
    hs.frame(draw);
    hs.frame(draw, 0.5);
    hs.frame(draw);
    EXPECT_EQ(clicks, 0);
    ASSERT_TRUE(hs.ctx->tooltip_shown().has_value());
    EXPECT_NE(hs.ctx->tooltip_shown()->text.find("Servono 50 ducati"), std::string::npos);  // the reason, under the name
}

TEST(UiInput, ModalBlocksEverythingAndKeepsTheFocus) {
    Harness hs;
    bool open = false;
    int hud = 0, confirmed = 0, cancelled = 0;
    const auto draw = [&](ui::Context& c) {
        if (ui::button(c, "hud.pause", "Pausa", ui::Rect{10, 10, 80, 30})) ++hud;
        if (!open) return;
        switch (ui::confirm(c, "disband", "Sciogliere l'esercito?", "Duemila uomini tornano a casa.", "Sciogli", "Annulla")) {
            case ui::ConfirmResult::Confirm: ++confirmed, open = false; break;
            case ui::ConfirmResult::Cancel: ++cancelled, open = false; break;
            case ui::ConfirmResult::None:
            case ui::ConfirmResult::Extra: break;  // no third answer in this dialog
        }
    };
    hs.frame(draw);
    hs.click(40, 20);
    hs.frame(draw);
    EXPECT_EQ(hud, 1);

    open = true;
    hs.frame(draw);
    hs.frame(draw);
    EXPECT_TRUE(hs.ctx->modal_open());
    EXPECT_EQ(hs.ctx->focus().focused(), "disband.cancel");  // the safe answer
    EXPECT_TRUE(hs.click(40, 20));     // the bar under the veil: taken, and not pressed
    EXPECT_TRUE(hs.click(5, 890));     // outside the window of the modal: taken, nothing happens
    hs.frame(draw);
    EXPECT_EQ(hud, 1);
    EXPECT_TRUE(open);
    EXPECT_TRUE(hs.key(ui::Key::Space));
    hs.frame(draw);
    EXPECT_EQ(cancelled, 1);           // Space on the default focus cancels
    EXPECT_FALSE(open);
    hs.frame(draw);
    EXPECT_FALSE(hs.ctx->modal_open());

    open = true;
    hs.frame(draw);
    hs.frame(draw);
    EXPECT_TRUE(hs.key(ui::Key::Tab));
    EXPECT_EQ(hs.ctx->focus().focused(), "disband.confirm");
    EXPECT_TRUE(hs.key(ui::Key::Tab));  // the focus stays inside the modal
    EXPECT_EQ(hs.ctx->focus().focused(), "disband.cancel");
    EXPECT_TRUE(hs.key(ui::Key::Tab, true));
    EXPECT_EQ(hs.ctx->focus().focused(), "disband.confirm");
    EXPECT_TRUE(hs.key(ui::Key::Enter));
    hs.frame(draw);
    EXPECT_EQ(confirmed, 1);

    open = true;
    hs.frame(draw);
    hs.frame(draw);
    EXPECT_TRUE(hs.key(ui::Key::Escape));
    hs.frame(draw);
    EXPECT_EQ(cancelled, 2);
    hs.frame(draw);
    EXPECT_FALSE(hs.ctx->modal_open());
    EXPECT_FALSE(hs.key(ui::Key::Escape));  // nothing open: Esc is the game's
}

TEST(UiInput, FocusIsGivenBackWhenTheModalCloses) {
    Harness hs;
    bool open = false;
    const auto draw = [&](ui::Context& c) {
        (void)ui::button(c, "a", "A", ui::Rect{10, 10, 80, 30});
        (void)ui::button(c, "b", "B", ui::Rect{100, 10, 80, 30});
        if (open && ui::confirm(c, "m", "T", "B", "Ok", "No") != ui::ConfirmResult::None) open = false;
    };
    hs.frame(draw);
    hs.key(ui::Key::Tab);
    hs.key(ui::Key::Tab);
    EXPECT_EQ(hs.ctx->focus().focused(), "b");
    EXPECT_TRUE(hs.ctx->focus().visible());
    open = true;
    hs.frame(draw);
    EXPECT_EQ(hs.ctx->focus().focused(), "m.cancel");
    hs.frame(draw);
    hs.key(ui::Key::Escape);
    hs.frame(draw);
    hs.frame(draw);
    EXPECT_EQ(hs.ctx->focus().focused(), "b");
}

TEST(UiInput, ClickAndHitAreasAreClippedLikeTheDrawing) {
    Harness hs;
    std::vector<int> clicked;
    const auto draw = [&](ui::Context& c) {
        ui::list(c, "rows", ui::Rect{100, 100, 300, 100}, 50, 30, [&](int i, const ui::Rect& row) {
            if (ui::button(c, "row." + std::to_string(i), "Riga " + std::to_string(i), row, ui::ButtonOptions::of(ui::ButtonStyle::Quiet))) clicked.push_back(i);
        });
    };
    hs.frame(draw);
    // Row 3 spans y 190..220: only 190..200 is inside the view and can be clicked.
    ASSERT_TRUE(hs.ctx->box("row.3").has_value());
    EXPECT_FLOAT_EQ(hs.ctx->box("row.3")->h, 10);
    EXPECT_FALSE(hs.click(150, 210));
    hs.frame(draw);
    EXPECT_TRUE(clicked.empty());
    hs.click(150, 195);
    hs.frame(draw);
    EXPECT_EQ(clicked, std::vector<int>{3});
    // What was drawn of the rows carries the clip of the view.
    bool row_text_clipped = false;
    for (const auto& cmd : hs.canvas.commands) {
        if (cmd.kind == ui::RecordingCanvas::Command::Kind::Text && cmd.text == "Riga 3") row_text_clipped = cmd.clipped && cmd.clip.y + cmd.clip.h == 200;
    }
    EXPECT_TRUE(row_text_clipped);
    EXPECT_EQ(hs.canvas.clip_depth(), 0);
}

TEST(UiInput, WheelScrollsTheListUnlessSomethingHigherCoversIt) {
    Harness hs;
    bool modal = false;
    const auto draw = [&](ui::Context& c) {
        ui::list(c, "rows", ui::Rect{100, 100, 300, 300}, 200, 30, [](int, const ui::Rect&) {});
        if (modal) (void)ui::confirm(c, "m", "T", "B", "Ok", "No");
    };
    hs.frame(draw);
    EXPECT_TRUE(hs.wheel(200, 200, -2));
    hs.frame(draw);
    EXPECT_FLOAT_EQ(hs.ctx->state("rows").scroll, 180);  // 2 notches of 3 rows
    EXPECT_FALSE(hs.wheel(800, 200, -2));                 // the map's
    hs.frame(draw);
    EXPECT_FLOAT_EQ(hs.ctx->state("rows").scroll, 180);
    hs.wheel(200, 200, 100);
    hs.frame(draw);
    EXPECT_FLOAT_EQ(hs.ctx->state("rows").scroll, 0);     // clamped
    modal = true;
    hs.frame(draw);
    EXPECT_TRUE(hs.wheel(200, 200, -2));
    hs.frame(draw);
    EXPECT_FLOAT_EQ(hs.ctx->state("rows").scroll, 0);     // under the veil: nothing moves
}

TEST(UiInput, TabsThatDoNotFitGoToMoreAndTheMenuCloses) {
    Harness hs;
    int active = 0;
    const std::vector<std::string> labels = {"Panoramica", "Economia", "Esercito", "Diplomazia", "Corte", "Commercio", "Religione"};
    ui::TabBarResult last;
    const auto draw = [&](ui::Context& c) {
        last = ui::tab_bar(c, "tabs", labels, active, ui::Rect{100, 100, 420, 38}, "Altre");
        if (last.clicked >= 0) active = last.clicked;
    };
    hs.frame(draw);
    EXPECT_GT(last.overflow, 0);
    EXPECT_EQ(last.inline_count + last.overflow, 7);
    const ui::Rect more = *hs.ctx->box("tabs.more");
    EXPECT_LE(more.x + more.w, 520.01f);
    hs.click(more.x + 5, more.y + 5);
    hs.frame(draw);
    EXPECT_TRUE(hs.ctx->menu_open("tabs"));
    hs.frame(draw);
    const ui::Rect item = *hs.ctx->box("tabs.6");
    hs.click(item.x + 5, item.y + 5);
    hs.frame(draw);
    EXPECT_EQ(active, 6);
    EXPECT_FALSE(hs.ctx->menu_open("tabs"));
    hs.click(more.x + 5, more.y + 5);
    hs.frame(draw);
    EXPECT_TRUE(hs.key(ui::Key::Escape));  // Esc closes the menu first
    EXPECT_FALSE(hs.ctx->menu_open("tabs"));
    hs.click(more.x + 5, more.y + 5);
    hs.frame(draw);
    hs.click(5, 5);  // a click elsewhere closes it
    hs.frame(draw);
    EXPECT_FALSE(hs.ctx->menu_open("tabs"));
}

TEST(UiInput, KeyboardFocusIsDrawnAndActivates) {
    Harness hs;
    int a = 0;
    const auto draw = [&](ui::Context& c) {
        if (ui::button(c, "a", "Avanti", ui::Rect{10, 10, 100, 38})) ++a;
    };
    hs.frame(draw);
    EXPECT_FALSE(hs.key(ui::Key::Space));  // no focus shown: Space is the game's (pause)
    EXPECT_TRUE(hs.key(ui::Key::Tab));
    hs.frame(draw);
    bool ring = false;
    for (const auto& cmd : hs.canvas.commands) {
        ring = ring || (cmd.kind == ui::RecordingCanvas::Command::Kind::Frame && cmd.rect.x < 10 && cmd.width == 2);
    }
    EXPECT_TRUE(ring);
    EXPECT_TRUE(hs.key(ui::Key::Enter));
    hs.frame(draw);
    EXPECT_EQ(a, 1);
    EXPECT_TRUE(hs.key(ui::Key::Escape));  // hides the focus
    EXPECT_FALSE(hs.key(ui::Key::Space));
}

TEST(UiInput, SliderAndNumberInputStayInRange) {
    Harness hs;
    float v = 0.5f;
    int n = 3;
    const auto draw = [&](ui::Context& c) {
        (void)ui::slider(c, "s", ui::Rect{100, 100, 214, 30}, v, 0.0f, 1.0f, 0.1f);
        (void)ui::number_input(c, "n", ui::Rect{100, 200, 160, 38}, n, 1, 5);
    };
    hs.frame(draw);
    hs.event(ui::Event{ui::Event::Type::MouseDown, 307, 115});  // the right end of the track
    hs.frame(draw);
    hs.event(ui::Event{ui::Event::Type::MouseUp, 307, 115});
    EXPECT_FLOAT_EQ(v, 1.0f);
    hs.frame(draw);
    hs.click(1500, 800);   // the map: the interface lets the focus go
    hs.frame(draw);
    hs.key(ui::Key::Tab);  // the first in Tab order: the slider
    hs.key(ui::Key::Left);
    hs.frame(draw);
    EXPECT_NEAR(v, 0.9f, 1e-5f);
    hs.key(ui::Key::Home);
    hs.frame(draw);
    EXPECT_FLOAT_EQ(v, 0.0f);
    for (int i = 0; i < 4; ++i) {
        hs.click(250, 215);  // +
        hs.frame(draw);
    }
    EXPECT_EQ(n, 5);  // the maximum: + is disabled there
}

// ---------------------------------------------------------------- frame

TEST(UiFrame, LayersAreReplayedInOrderAndClipsBalanced) {
    Harness hs;
    hs.frame([](ui::Context& c) {
        c.set_layer(ui::Layer::Modal);
        c.fill(ui::Rect{0, 0, 10, 10}, ui::Rgba{1, 0, 0, 255});
        c.set_layer(ui::Layer::Hud);
        c.push_clip(ui::Rect{0, 0, 50, 50});
        c.push_clip(ui::Rect{25, 25, 50, 50});
        c.fill(ui::Rect{0, 0, 100, 100}, ui::Rgba{2, 0, 0, 255});
        // one pop forgotten: the frame closes it
        c.pop_clip();
        c.push_clip(ui::Rect{0, 0, 5, 5});
    });
    ASSERT_GE(hs.canvas.commands.size(), 4u);
    std::vector<int> order;
    for (const auto& cmd : hs.canvas.commands) {
        if (cmd.kind == ui::RecordingCanvas::Command::Kind::Rect) order.push_back(cmd.color.r);
    }
    EXPECT_EQ(order, (std::vector<int>{2, 1}));  // the HUD under the modal
    EXPECT_EQ(hs.canvas.max_clip_depth, 2);
    EXPECT_EQ(hs.canvas.clip_depth(), 0);
    for (const auto& cmd : hs.canvas.commands) {
        if (cmd.kind == ui::RecordingCanvas::Command::Kind::Rect && cmd.color.r == 2) {
            EXPECT_FLOAT_EQ(cmd.clip.x, 25);
            EXPECT_FLOAT_EQ(cmd.clip.w, 25);
        }
    }
}

TEST(UiFrame, ScaleTurnsPixelsIntoLogicalUnits) {
    Harness hs;
    hs.scale = 1.5f;
    hs.w = 2400, hs.h = 1350;
    int clicks = 0;
    const auto draw = [&](ui::Context& c) {
        EXPECT_FLOAT_EQ(c.viewport().w, 1600);
        if (ui::button(c, "b", "Ok", ui::Rect{100, 100, 80, 38})) ++clicks;
    };
    hs.frame(draw);
    hs.click(110, 110);  // logical: Harness multiplies by the scale
    hs.frame(draw);
    EXPECT_EQ(clicks, 1);
    EXPECT_TRUE(hs.ctx->wants_mouse(165, 165));   // framebuffer pixels
    EXPECT_FALSE(hs.ctx->wants_mouse(100, 100));
    // Text is measured at the pixel size it is drawn at: 16 at 150% is 24 px.
    EXPECT_NEAR(hs.ctx->text_width(ui::Face::Ui, 16, "Venezia"), hs.fonts.measure(ui::Face::Ui, 24, "Venezia") / 1.5f, 1e-4f);
}
