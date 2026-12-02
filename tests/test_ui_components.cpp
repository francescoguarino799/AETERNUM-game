// Phase 2.2C: the components completed in this phase (side panel, scroll bar, tabs, tooltips, confirm, icons, frame,
// shortcuts, scale, tabular figures, layout margins). No OpenGL: real fonts for metrics, a RecordingCanvas, ui::Event.

#include <gtest/gtest.h>

#include <chrono>
#include <cmath>
#include <filesystem>
#include <functional>
#include <memory>
#include <set>
#include <string>

#include "app/commands.hpp"
#include "app/preferences.hpp"
#include "render/font.hpp"
#include "ui/components.hpp"
#include "ui/frame.hpp"
#include "ui/scale.hpp"
#include "ui/shortcuts.hpp"
#include "ui/toast.hpp"

using namespace aeternum;

namespace {

const std::filesystem::path kRoot = AETERNUM_SOURCE_DIR;

struct Bench {
    ui::Theme theme;
    ui::Fonts fonts;
    ui::Icons icons;
    ui::Shortcuts shortcuts;
    std::unique_ptr<ui::Context> ctx;
    ui::RecordingCanvas canvas;
    double t = 100.0;
    float w = 1600, h = 900, scale = 1.0f;

    Bench() {
        EXPECT_EQ(theme.load(kRoot / "assets/ui/theme/tokens.json"), "");
        EXPECT_EQ(fonts.load(theme, kRoot), "");
        EXPECT_EQ(icons.load(kRoot / "assets/ui/icons/lucide.json"), "");
        EXPECT_EQ(icons.add(kRoot / "assets/ui/icons/aeternum.json"), "");  // the project's own (phase 2.9), as the game loads them
        ctx = std::make_unique<ui::Context>(theme, fonts, &icons);
        ctx->set_shortcuts(&shortcuts);
    }
    void frame(const std::function<void(ui::Context&)>& draw, double dt = 1.0 / 60.0) {
        ctx->begin_frame(w, h, scale, t);
        draw(*ctx);
        canvas = ui::RecordingCanvas{};
        ctx->end_frame(canvas);
        t += dt;
    }
    bool send(ui::Event::Type type, float x, float y) { return ctx->handle(ui::Event{type, x * scale, y * scale}); }
    bool click(float x, float y) {
        const bool a = send(ui::Event::Type::MouseDown, x, y);
        const bool b = send(ui::Event::Type::MouseUp, x, y);
        return a || b;
    }
    bool key(ui::Key k, bool shift = false) {
        ui::Event e{ui::Event::Type::KeyDown};
        e.key = k;
        e.shift = shift;
        return ctx->handle(e);
    }
    void hover(float x, float y, const std::function<void(ui::Context&)>& draw) {
        send(ui::Event::Type::MouseMove, x, y);
        frame(draw);
        frame(draw, 0.5);
        frame(draw);
    }
    ui::Rect box(const std::string& id) {
        const auto b = ctx->box(id);
        EXPECT_TRUE(b.has_value()) << id;
        return b.value_or(ui::Rect{-100, -100, 1, 1});
    }
    // Some text of the last frame is exactly `s`.
    bool has_text(const std::string& s) const {
        for (const auto& c : canvas.commands)
            if (c.kind == ui::RecordingCanvas::Command::Kind::Text && c.text == s) return true;
        return false;
    }
};

render::FontOptions ui_font() {
    render::FontOptions o;
    o.size = render::SizeMode::Em;
    o.missing = render::MissingGlyph::Replace;
    o.oversampling = 1;
    return o;
}

}  // namespace

// ---------------------------------------------------------------- text and layout

TEST(UiText, TabularFiguresLineUp) {
    render::FontAtlas f;
    ASSERT_EQ(f.load(kRoot / "assets/fonts/SourceSans3-Regular.ttf", 16.0f, ui_font()), "");
    const float one = f.measure("1111", 16, 0, true);
    for (const char* s : {"0000", "8888", "4747", "1907"}) EXPECT_FLOAT_EQ(f.measure(s, 16, 0, true), one) << s;
    // Dates and amounts of the same pattern end at the same x.
    EXPECT_FLOAT_EQ(f.measure("11/01/1444", 16, 0, true), f.measure("28/09/1821", 16, 0, true));
    EXPECT_FLOAT_EQ(f.measure("+1,11 €", 16, 0, true), f.measure("+9,08 €", 16, 0, true));
    std::vector<render::GlyphQuad> q;
    f.layout("10", 0, 0, 16, 0, q, true);
    ASSERT_EQ(q.size(), 2u);
    EXPECT_FLOAT_EQ(q[0].advance, q[1].advance);
}

// ---------------------------------------------------------------- phase 2.11: Vietnamese and the fallback font

namespace {

// Every Vietnamese letter with its own form or a tone, lowercase and uppercase (precomposed, NFC).
const char* const kVietnameseLetters =
    "ĂăÂâĐđÊêÔôƠơƯư"
    "ÀÁẢÃẠàáảãạẰẮẲẴẶằắẳẵặẦẤẨẪẬầấẩẫậÈÉẺẼẸèéẻẽẹỀẾỂỄỆềếểễệÌÍỈĨỊìíỉĩịÒÓỎÕỌòóỏõọỒỐỔỖỘồốổỗộỜỚỞỠỢờớởỡợÙÚỦŨỤùúủũụỪỨỬỮỰừứửữựỲÝỶỸỴỳýỷỹỵ";
// Real text: the dataset's name of the state, and the opening of the Bình Ngô đại cáo of Nguyễn Trãi (1428).
const char* const kVietnameseTexts[] = {"Đại Việt", "ĐẠI VIỆT", "Bình Ngô đại cáo", "Nguyễn Trãi",
                                        "Như nước Đại Việt ta từ trước, vốn xưng nền văn hiến đã lâu"};

render::FontOptions with_fallback(render::FontOptions o, bool small_caps) {
    o.fallback = kRoot / "assets/fonts/SourceSans3-Regular.ttf";
    o.small_caps = small_caps;
    return o;
}

render::GlyphQuad only_quad(const render::FontAtlas& f, const std::string& s, float size) {
    std::vector<render::GlyphQuad> q;
    f.layout(s, 0, 0, size, 0, q);
    EXPECT_EQ(q.size(), 1u) << s;
    return q.empty() ? render::GlyphQuad{} : q.front();
}

}  // namespace

TEST(UiTextVietnamese, SourceSansDrawsEveryLetterAndToneWithoutReplacement) {
    render::FontAtlas f;
    ASSERT_EQ(f.load(kRoot / "assets/fonts/SourceSans3-Regular.ttf", 16.0f, ui_font()), "");
    const std::vector<std::uint32_t> letters = render::decode_utf8(kVietnameseLetters);
    ASSERT_EQ(letters.size(), 134u);
    for (const std::uint32_t cp : letters) {
        EXPECT_TRUE(f.has_glyph(cp)) << std::hex << cp;
        EXPECT_FALSE(f.from_fallback(cp));
    }
    for (const char* s : kVietnameseTexts) {
        std::vector<render::GlyphQuad> q;
        f.layout(s, 0, 0, 16, 0, q);
        EXPECT_EQ(q.size(), render::decode_utf8(s).size()) << s;  // one glyph per letter, none dropped
        EXPECT_GT(f.measure(s, 16), 0.0f);
    }
    EXPECT_TRUE(f.missing().empty()) << "no letter was drawn as the replacement glyph";
    EXPECT_EQ(f.fallback_glyphs(), 0u) << "Source Sans needs no fallback";
}

TEST(UiTextVietnamese, CombiningMarksAreDrawnAsThePrecomposedLetter) {
    render::FontAtlas f;
    ASSERT_EQ(f.load(kRoot / "assets/fonts/SourceSans3-Regular.ttf", 16.0f, ui_font()), "");
    // "Việt" as e + dot below + circumflex, and as e + circumflex + dot below (both canonical-equivalent to "ệ").
    const std::string nfc = "Vi\xE1\xBB\x87t", nfd1 = "Vie\xCC\xA3\xCC\x82t", nfd2 = "Vie\xCC\x82\xCC\xA3t";
    EXPECT_FLOAT_EQ(f.measure(nfd1, 16), f.measure(nfc, 16));
    EXPECT_FLOAT_EQ(f.measure(nfd2, 16), f.measure(nfc, 16));
    std::vector<render::GlyphQuad> a, b;
    f.layout(nfd1, 0, 0, 16, 0, a);
    f.layout(nfc, 0, 0, 16, 0, b);
    ASSERT_EQ(a.size(), 4u);
    ASSERT_EQ(b.size(), 4u);
    for (std::size_t i = 0; i < a.size(); ++i) EXPECT_FLOAT_EQ(a[i].s0, b[i].s0) << "the same glyph of the atlas";
    // Italian accents typed as combining marks become the Latin-1 letters.
    EXPECT_EQ(render::FontAtlas::compose(render::decode_utf8("citta\xCC\x80")), render::decode_utf8("citt\xC3\xA0"));
    EXPECT_EQ(render::FontAtlas::compose(render::decode_utf8("q\xCC\x82")).size(), 2u) << "no precomposed letter: the mark stays";
}

TEST(UiTextVietnamese, ImFellTakesOnlyTheLettersItLacksFromTheFallbackOnItsBaseline) {
    render::FontOptions o;  // as the map's and the panel's titles: pixel height, oversampled
    render::FontAtlas plain, f;
    ASSERT_EQ(plain.load(kRoot / "assets/fonts/IMFeENrm28P.ttf", 40.0f, o), "");
    ASSERT_EQ(f.load(kRoot / "assets/fonts/IMFeENrm28P.ttf", 40.0f, with_fallback(o, false)), "");
    for (const std::uint32_t cp : render::decode_utf8(kVietnameseLetters)) EXPECT_TRUE(f.has_glyph(cp)) << std::hex << cp;
    EXPECT_FALSE(f.from_fallback(U'a'));
    EXPECT_FALSE(f.from_fallback(U'Đ')) << "Đ is IM FELL's own";
    EXPECT_TRUE(f.from_fallback(U'ạ')) << "ạ is not in IM FELL";
    for (const char* s : kVietnameseTexts) {
        std::vector<render::GlyphQuad> q;
        f.layout(s, 0, 0, 40, 0, q);
        EXPECT_EQ(q.size(), render::decode_utf8(s).size()) << s;
    }
    EXPECT_TRUE(f.missing().empty()) << "nothing folded to ASCII";
    // Italian and English are drawn exactly as without the fallback.
    for (const char* s : {"Città, perché è là: «Repubblica di Venezia»", "Kingdom of England — 1444", "Ducato di Württemberg"}) {
        EXPECT_FLOAT_EQ(f.measure(s, 40), plain.measure(s, 40)) << s;
    }
    // On the same baseline, at the font's x-height: "ơ" sits where "o" sits, and is about as wide.
    const render::GlyphQuad o_own = only_quad(f, "o", 40), o_fb = only_quad(f, "\xC6\xA1", 40);
    EXPECT_NEAR(o_fb.y1, o_own.y1, 1.5f);
    EXPECT_GT(o_fb.x1 - o_fb.x0, 0.5f * (o_own.x1 - o_own.x0));
    EXPECT_LT(o_fb.x1 - o_fb.x0, 2.0f * (o_own.x1 - o_own.x0));
}

TEST(UiTextVietnamese, SmallCapsDrawMissingLowercaseAsSmallCapitals) {
    render::FontOptions o;
    render::FontAtlas f;
    ASSERT_EQ(f.load(kRoot / "assets/fonts/IMFeENsc28P.ttf", 48.0f, with_fallback(o, true)), "");
    EXPECT_TRUE(f.from_fallback(U'ơ'));  // ơ
    EXPECT_TRUE(f.from_fallback(U'Ơ'));  // Ơ
    const render::GlyphQuad small = only_quad(f, "\xC6\xA1", 48), capital = only_quad(f, "\xC6\xA0", 48);
    // The same glyph shape (the fallback's capital), smaller: as IM FELL's own small capital "o" against "O".
    EXPECT_LT(small.y1 - small.y0, capital.y1 - capital.y0);
    EXPECT_NEAR(small.y1, capital.y1, 1.5f) << "both on the baseline";
    std::vector<render::GlyphQuad> q;
    f.layout("Đại Việt", 0, 0, 48, 0, q);
    EXPECT_EQ(q.size(), 8u);
    EXPECT_TRUE(f.missing().empty());
}

TEST(UiLayoutMargins, MarginsSpaceOneItemOnly) {
    ui::Item a{50}, b{50};
    b.margin = ui::Insets{10, 4, 6, 4};
    const auto l = ui::arrange(ui::Axis::Row, ui::Rect{0, 0, 200, 40}, {a, b}, 5);
    EXPECT_FLOAT_EQ(l.rects[0].x, 0);
    EXPECT_FLOAT_EQ(l.rects[1].x, 65);  // 50 + gap 5 + left margin 10
    EXPECT_FLOAT_EQ(l.rects[1].y, 4);
    EXPECT_FLOAT_EQ(l.rects[1].h, 32);
    EXPECT_FALSE(l.overflow);
    const auto tight = ui::arrange(ui::Axis::Row, ui::Rect{0, 0, 110, 40}, {a, b}, 5);
    EXPECT_TRUE(tight.rects[0].w + tight.rects[1].w <= 110 - 5 - 16 + 0.01f);  // margins are kept, the items shrink
}

// ---------------------------------------------------------------- shortcuts and scale

TEST(UiShortcuts, MatchScopesConflictsAndLabels) {
    ui::Shortcuts s;
    EXPECT_EQ(s.add({"game.pause", "Pausa", "Ferma o riprende il tempo", ui::Scope::Map, {{"Space"}}}), "");
    EXPECT_EQ(s.add({"game.save", "Salva", "Salvataggio rapido", ui::Scope::Global, {{"F5"}}}), "");
    EXPECT_EQ(s.add({"dev.rml", "RmlUi", "Prototipo", ui::Scope::Developer, {{"F7"}}}), "");
    EXPECT_EQ(s.add({"game.faster", "Più veloce", "", ui::Scope::Map, {{"PageUp"}, {"Plus", true}}}), "");
    // Same key in overlapping scopes: reported.
    EXPECT_NE(s.add({"game.other", "Altro", "", ui::Scope::Global, {{"Space"}}}).find("Spazio"), std::string::npos);
    EXPECT_EQ(s.conflicts().size(), 1u);
    EXPECT_EQ(s.rebind("game.other", {{"O"}}), "");
    EXPECT_TRUE(s.conflicts().empty());

    ASSERT_NE(s.match({"Space"}, false, false), nullptr);
    EXPECT_EQ(s.match({"Space"}, false, false)->id, "game.pause");
    EXPECT_EQ(s.match({"Space", false, true}, false, false)->id, "game.pause");  // Shift does not change a plain key
    EXPECT_EQ(s.match({"Space", true}, false, false), nullptr);                // Ctrl does
    EXPECT_EQ(s.match({"Space"}, true, false), nullptr);                       // the map's keys are off under a modal
    EXPECT_EQ(s.match({"F5"}, true, false)->id, "game.save");                  // global ones are not
    EXPECT_EQ(s.match({"F7"}, false, false), nullptr);                         // developer only
    EXPECT_EQ(s.match({"F7"}, false, true)->id, "dev.rml");
    EXPECT_EQ(s.match({"Plus", true}, false, false)->id, "game.faster");

    EXPECT_EQ(s.keys_label("game.pause"), "Spazio");
    EXPECT_EQ(s.keys_label("game.faster"), "PagSu / Ctrl++");
    EXPECT_EQ(ui::key_label("PageDown"), "PagGiù");
    EXPECT_EQ(s.rebind("nothing", {}), "unknown command nothing");
}

TEST(UiScaleSteps, EffectiveIsDisplayTimesUser) {
    ui::UiScale s;
    EXPECT_EQ(s.steps().size(), 11u);
    EXPECT_FLOAT_EQ(s.snap(0.87f), 0.85f);
    EXPECT_FLOAT_EQ(s.snap(1.22f), 1.20f);
    EXPECT_FLOAT_EQ(s.snap(3.0f), 1.50f);
    s.set_display(1.5f);
    s.set_user(1.2f);
    EXPECT_FLOAT_EQ(s.effective(), 1.8f);
    s.step(+1);
    EXPECT_FLOAT_EQ(s.user(), 1.30f);
    for (int i = 0; i < 20; ++i) s.step(-1);
    EXPECT_FLOAT_EQ(s.user(), 0.85f);
    // The steps of the tokens are the ones used.
    ui::Theme t;
    ASSERT_EQ(t.load(kRoot / "assets/ui/theme/tokens.json"), "");
    EXPECT_EQ(t.user_scale_steps(), s.steps());
}

TEST(UiScaleSteps, EverySizeScalesTogether) {
    // The same panel at 100% and 150%: hit areas, text and scroll bar all grow by the same factor in pixels.
    std::optional<ui::Rect> boxes[2];
    for (int k = 0; k < 2; ++k) {
        Bench b;
        b.scale = k == 0 ? 1.0f : 1.5f;
        b.w = 1600 * b.scale, b.h = 900 * b.scale;
        const auto draw = [&](ui::Context& c) {
            ui::list(c, "rows", ui::Rect{100, 100, 300, 200}, 50, 30, [&](int i, const ui::Rect& r) {
                (void)ui::button(c, "row." + std::to_string(i), "Riga", r, ui::ButtonOptions::of(ui::ButtonStyle::Quiet));
            });
        };
        b.frame(draw);
        b.frame(draw);
        boxes[k] = b.ctx->box("rows.thumb");
        EXPECT_TRUE(b.ctx->wants_mouse(110 * b.scale, 110 * b.scale));
    }
    ASSERT_TRUE(boxes[0] && boxes[1]);
    EXPECT_FLOAT_EQ(boxes[0]->x, boxes[1]->x);  // logical units: the same layout
    EXPECT_FLOAT_EQ(boxes[0]->h, boxes[1]->h);
}

// ---------------------------------------------------------------- icons and frame

TEST(UiIconRegistry, SemanticNamesResolveWithToneAndSize) {
    Bench b;
    for (const auto& [name, spec] : ui::Icons::semantic()) {
        EXPECT_NE(b.icons.find(name), nullptr) << name;
        EXPECT_TRUE(b.theme.has(spec.size)) << name;
        EXPECT_TRUE(b.theme.has(spec.tone)) << name;
        EXPECT_FALSE(spec.tooltip.empty()) << name;
    }
    EXPECT_EQ(b.icons.find("action.close"), b.icons.find("x"));
    EXPECT_EQ(b.icons.version(), "0.460.0");
    // An icon button names itself in its tooltip.
    const auto draw = [](ui::Context& c) { (void)ui::icon_button(c, "close", "action.close", ui::Rect{10, 10, 30, 30}); };
    b.frame(draw);
    b.hover(25, 25, draw);
    ASSERT_TRUE(b.ctx->tooltip_shown().has_value());
    EXPECT_EQ(b.ctx->tooltip_shown()->text, "Chiudi");
}

TEST(UiFrameNineSlice, CornersKeepTheirSize) {
    const auto parts = ui::nine_slice(ui::Rect{10, 20, 300, 120}, 12, 64, 24);
    ASSERT_EQ(parts.size(), 8u);  // the centre is the panel's own surface
    for (const auto& p : parts) {
        const bool corner_x = p.dest.w == 12, corner_y = p.dest.h == 12;
        if (corner_x && corner_y) {  // a corner: square, and its whole texture corner
            EXPECT_FLOAT_EQ(p.uv.u1 - p.uv.u0, 24.0f / 64.0f);
            EXPECT_FLOAT_EQ(p.uv.v1 - p.uv.v0, 24.0f / 64.0f);
        }
    }
    EXPECT_FLOAT_EQ(parts.front().dest.x, 10);
    EXPECT_FLOAT_EQ(parts.back().dest.x + parts.back().dest.w, 310);
    EXPECT_FLOAT_EQ(parts.back().dest.y + parts.back().dest.h, 140);
    // Smaller than two corners: still square corners, never stretched.
    for (const auto& p : ui::nine_slice(ui::Rect{0, 0, 16, 40}, 12, 64, 24)) {
        if (p.dest.w > 0 && p.dest.h > 0 && p.dest.w == 8 && p.dest.h == 8) EXPECT_FLOAT_EQ(p.uv.u1 - p.uv.u0, p.uv.v1 - p.uv.v0);
    }
}

TEST(UiFrameNineSlice, OrnamentEdgesAreUniformAlongTheirLength) {
    ui::Theme t;
    ASSERT_EQ(t.load(kRoot / "assets/ui/theme/tokens.json"), "");
    const int size = 64, slice = 24;
    const auto px = ui::ornament_pixels(t, size, slice);
    ASSERT_EQ(px.size(), static_cast<std::size_t>(size * size * 4));
    const auto at = [&](int x, int y, int c) { return px[static_cast<std::size_t>((y * size + x) * 4 + c)]; };
    EXPECT_EQ(at(size / 2, size / 2, 3), 0);  // the centre is transparent
    EXPECT_GT(at(size / 2, 1, 3), 200);       // the outer rule
    for (int y = 0; y < slice; ++y) {         // the top edge: every column between the corners is the same
        for (int x = slice; x < size - slice; ++x) {
            for (int c = 0; c < 4; ++c) EXPECT_EQ(at(x, y, c), at(slice, y, c));
        }
    }
    bool lozenge = false;
    for (int y = 5; y < slice; ++y)
        for (int x = 5; x < slice; ++x) lozenge = lozenge || (at(x, y, 3) > 200 && at(x, y, 0) == t.color("text.gold").r);
    EXPECT_TRUE(lozenge);
}

// Phase 2.15: the ornament belongs to the modal windows only; a panel has one thin rule.
TEST(UiFrameNineSlice, OnlyModalWindowsUseTheOrnament) {
    Bench b;
    b.ctx->set_ornament(ui::Ornament{7, 64, 24, 12});
    const auto images = [&] {
        int parts = 0;
        for (const auto& cmd : b.canvas.commands) parts += cmd.kind == ui::RecordingCanvas::Command::Kind::Image ? 1 : 0;
        return parts;
    };
    b.frame([](ui::Context& c) { (void)ui::panel(c, "p", ui::Rect{100, 100, 400, 300}); });
    EXPECT_EQ(images(), 0) << "a panel: no ornament";
    b.frame([](ui::Context& c) {
        c.begin_modal("m", ui::Rect{100, 100, 400, 300}, "");
        c.end_modal();
    });
    EXPECT_EQ(images(), 8) << "a modal window: the ornament's nine parts but the centre";
}

// ---------------------------------------------------------------- side panel

TEST(UiSidePanel, ResizesBetweenLimitsCollapsesAndCloses) {
    Bench b;
    ui::SidePanel last;
    bool closed = false;
    ui::SidePanelSpec spec;
    spec.title = "Repubblica di Venezia";
    spec.subtitle = "Repubblica oligarchica";
    spec.default_width = 440, spec.min_width = 380, spec.max_width = 560;
    spec.footer_height = 46;
    const auto draw = [&](ui::Context& c) {
        last = ui::side_panel(c, "card", ui::Rect{0, 60, 1600, 840}, spec);
        if (last.closed) closed = true;
    };
    b.frame(draw);
    b.frame(draw);
    EXPECT_FLOAT_EQ(last.width, 440);
    EXPECT_FLOAT_EQ(last.frame.x + last.frame.w, 1600);
    EXPECT_GT(last.body.y, last.header.y + last.header.h);
    EXPECT_LT(last.body.y + last.body.h, last.footer.y);
    // An empty spot of the body: taken, never the map's.
    EXPECT_TRUE(b.click(last.body.x + 50, last.body.y + 50));

    // Drag the inner edge 80 to the left: wider by 80.
    const ui::Rect edge = b.box("card.resize");
    b.send(ui::Event::Type::MouseDown, edge.x + 4, 400);
    b.frame(draw);
    b.send(ui::Event::Type::MouseMove, edge.x + 4 - 80, 400);
    b.frame(draw);
    b.send(ui::Event::Type::MouseUp, edge.x + 4 - 80, 400);
    b.frame(draw);
    EXPECT_FLOAT_EQ(last.width, 520);
    // Far beyond the maximum: stops there; far beyond the minimum: stops there.
    b.send(ui::Event::Type::MouseDown, last.frame.x + 1, 400);
    b.frame(draw);
    b.send(ui::Event::Type::MouseMove, 10, 400);
    b.frame(draw);
    EXPECT_FLOAT_EQ(last.width, 560);
    b.send(ui::Event::Type::MouseMove, 1590, 400);
    b.frame(draw);
    b.send(ui::Event::Type::MouseUp, 1590, 400);
    b.frame(draw);
    EXPECT_FLOAT_EQ(last.width, 380);

    // Collapse to a strip, expand again, close.
    const ui::Rect col = b.box("card.collapse");
    b.click(col.x + 5, col.y + 5);
    b.frame(draw);
    b.frame(draw);
    EXPECT_TRUE(last.collapsed);
    EXPECT_LT(last.width, 60);
    EXPECT_TRUE(last.body.empty());
    const ui::Rect ex = b.box("card.expand");
    b.click(ex.x + 5, ex.y + 5);
    b.frame(draw);
    b.frame(draw);
    EXPECT_FALSE(last.collapsed);
    EXPECT_FLOAT_EQ(last.width, 380);  // the width it had
    const ui::Rect cl = b.box("card.close");
    b.click(cl.x + 5, cl.y + 5);
    b.frame(draw);
    EXPECT_TRUE(closed);
}

TEST(UiSidePanel, MapKeepsHalfAndKeyboardResizes) {
    Bench b;
    b.w = 1280, b.h = 720;
    ui::SidePanel last;
    ui::SidePanelSpec spec;
    spec.title = "Venezia";
    spec.default_width = 900, spec.min_width = 380, spec.max_width = 900;
    const auto draw = [&](ui::Context& c) { last = ui::side_panel(c, "card", ui::Rect{0, 60, 1280, 660}, spec); };
    b.frame(draw);
    EXPECT_FLOAT_EQ(last.width, 640);  // half of the column: the map keeps the rest
    // Focus the edge from the keyboard, then the arrows.
    for (int i = 0; i < 10 && !(b.ctx->focus().focused() == "card.resize" && b.ctx->focus().visible()); ++i) {
        b.key(ui::Key::Tab);
        b.frame(draw);
    }
    ASSERT_EQ(b.ctx->focus().focused(), "card.resize");
    b.key(ui::Key::Right);
    b.frame(draw);
    EXPECT_FLOAT_EQ(last.width, 624);
}

// ---------------------------------------------------------------- scroll and virtualisation

TEST(UiScrollBar, ThumbDragsTrackPagesKeysScroll) {
    Bench b;
    const auto draw = [](ui::Context& c) { ui::list(c, "rows", ui::Rect{100, 100, 300, 300}, 100, 30, [](int, const ui::Rect&) {}); };
    b.frame(draw);
    b.frame(draw);
    const ui::Rect thumb = b.box("rows.thumb");
    EXPECT_FLOAT_EQ(thumb.h, 30);  // 300 × 300 / 3000, at least 28
    // Drag the thumb down by half the free track: half of the content.
    b.send(ui::Event::Type::MouseDown, thumb.x + 2, thumb.y + 5);
    b.frame(draw);
    EXPECT_TRUE(b.send(ui::Event::Type::MouseMove, thumb.x + 200, thumb.y + 5 + 135));  // the drag stays with the thumb
    b.frame(draw);
    b.send(ui::Event::Type::MouseUp, thumb.x + 200, thumb.y + 5 + 135);
    b.frame(draw);
    EXPECT_NEAR(b.ctx->state("rows").scroll, 1350, 0.5f);
    // A click on the track above the thumb: a page up.
    b.click(thumb.x + 2, 105);
    b.frame(draw);
    EXPECT_NEAR(b.ctx->state("rows").scroll, 1350 - 270, 0.5f);
    // The keys, with the focus on the thumb.
    for (int i = 0; i < 10 && !(b.ctx->focus().focused() == "rows.thumb" && b.ctx->focus().visible()); ++i) {
        b.key(ui::Key::Tab);
        b.frame(draw);
    }
    ASSERT_EQ(b.ctx->focus().focused(), "rows.thumb");
    b.key(ui::Key::End);
    b.frame(draw);
    EXPECT_FLOAT_EQ(b.ctx->state("rows").scroll, 2700);
    b.key(ui::Key::Home);
    b.frame(draw);
    EXPECT_FLOAT_EQ(b.ctx->state("rows").scroll, 0);
    b.key(ui::Key::PageDown);
    b.frame(draw);
    EXPECT_FLOAT_EQ(b.ctx->state("rows").scroll, 270);
}

TEST(UiScrollBar, FocusedRowComesIntoView) {
    Bench b;
    const auto draw = [](ui::Context& c) {
        ui::list(c, "rows", ui::Rect{100, 100, 300, 120}, 20, 30, [&](int i, const ui::Rect& r) {
            (void)ui::button(c, "row." + std::to_string(i), "Riga " + std::to_string(i), r, ui::ButtonOptions::of(ui::ButtonStyle::Quiet));
        });
    };
    b.frame(draw);
    for (int i = 0; i < 6; ++i) {  // Tab through the rows: the view follows
        b.key(ui::Key::Tab);
        b.frame(draw);
        b.frame(draw);
    }
    const std::string f = b.ctx->focus().focused();
    ASSERT_EQ(f.rfind("row.", 0), 0u) << f;
    const ui::Rect r = b.box(f);
    EXPECT_GE(r.y, 100 - 0.5f);
    EXPECT_LE(r.y + r.h, 220 + 0.5f);
    EXPECT_GT(b.ctx->state("rows").scroll, 0);
}

// Only the rows in view are drawn: the same work for 200, 1,000 and 5,000 rows.
TEST(UiScrollBar, VirtualisedListsCostTheSameAtAnyLength) {
    for (const int count : {200, 1000, 5000}) {
        Bench b;
        int drawn = 0;
        const auto draw = [&](ui::Context& c) {
            ui::list(c, "rows", ui::Rect{100, 100, 400, 600}, count, 28, [&](int i, const ui::Rect& r) {
                ++drawn;
                c.text(ui::Face::Ui, 16, "Voce " + std::to_string(i), r.x, r.y + 20, ui::Rgba{255, 255, 255, 255});
            });
        };
        b.frame(draw);
        drawn = 0;
        const auto t0 = std::chrono::steady_clock::now();
        for (int f = 0; f < 50; ++f) {
            b.ctx->state("rows").scroll = static_cast<float>(f) * 28.0f * static_cast<float>(count) / 60.0f;
            b.frame(draw);
        }
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / 50.0;
        EXPECT_LE(drawn, 50 * 25) << count;  // 600 / 28 = 21.4: at most 23 rows in view, plus one beyond each edge
        EXPECT_LT(ms, 20.0) << count;        // a generous bound: the point is that it does not grow with the count
        RecordProperty("rows_" + std::to_string(count) + "_ms_per_frame", std::to_string(ms));
    }
}

// ---------------------------------------------------------------- tabs, tooltips, confirm

TEST(UiTabs, DisabledTabsAndArrowKeys) {
    Bench b;
    int active = 0;
    const std::vector<ui::Tab> tabs = {{"Panoramica", true, {}}, {"Economia", false, "Nessuna economia per uno Stato senza province"}, {"Corte", true, {}}};
    const auto draw = [&](ui::Context& c) {
        const auto r = ui::tab_bar(c, "tabs", tabs, active, ui::Rect{100, 100, 800, 38}, "Altre");
        if (r.clicked >= 0) active = r.clicked;
    };
    b.frame(draw);
    const ui::Rect off = b.box("tabs.1");
    b.click(off.x + 5, off.y + 5);
    b.frame(draw);
    EXPECT_EQ(active, 0);  // a disabled tab does nothing
    b.hover(off.x + 5, off.y + 5, draw);
    ASSERT_TRUE(b.ctx->tooltip_shown().has_value());
    EXPECT_NE(b.ctx->tooltip_shown()->text.find("Nessuna economia"), std::string::npos);
    b.key(ui::Key::Tab);  // the first tab
    b.frame(draw);
    ASSERT_EQ(b.ctx->focus().focused(), "tabs.0");
    b.key(ui::Key::Right);  // skips the disabled one
    b.frame(draw);
    EXPECT_EQ(active, 2);
    EXPECT_EQ(b.ctx->focus().focused(), "tabs.2");
    b.key(ui::Key::Left);
    b.frame(draw);
    EXPECT_EQ(active, 0);
}

TEST(UiTabs, EveryTabReachableAt1280) {
    Bench b;
    b.w = 1280, b.h = 720;
    const std::vector<std::string> labels = {"Panoramica", "Provincia", "Governo", "Corte", "Politica", "Società",
                                             "Economia",   "Commercio", "Guerra",  "Diplomazia", "Storia", "Simbolo"};
    ui::TabBarResult r;
    b.frame([&](ui::Context& c) { r = ui::tab_bar(c, "tabs", labels, 0, ui::Rect{860, 120, 418, 38}, "Altre"); });
    EXPECT_EQ(r.inline_count + r.overflow, 12);
    EXPECT_GT(r.inline_count, 0);
    EXPECT_TRUE(b.ctx->box("tabs.more").has_value());
}

TEST(UiTooltips, SayMoreThanTheLabel) {
    Bench b;
    b.shortcuts.add({"game.pause", "Pausa", "Ferma il tempo", ui::Scope::Map, {{"Space"}}});
    ui::ButtonOptions o = ui::ButtonOptions::of(ui::ButtonStyle::Danger);
    o.description = "Scioglie l'esercito selezionato.";
    o.consequence = "Gli uomini tornano a casa; il costo del reclutamento non è restituito.";
    o.command = "game.pause";
    ui::ButtonOptions plain;
    const auto draw = [&](ui::Context& c) {
        (void)ui::button(c, "a", "Sciogli", ui::Rect{100, 100, 160, 38}, o);
        (void)ui::button(c, "b", "Ok", ui::Rect{300, 100, 160, 38}, plain);
    };
    b.frame(draw);
    b.hover(150, 110, draw);
    ASSERT_TRUE(b.ctx->tooltip_shown().has_value());
    const std::string text = b.ctx->tooltip_shown()->text;
    EXPECT_NE(text.find("Sciogli"), std::string::npos);
    EXPECT_NE(text.find("tornano a casa"), std::string::npos);
    EXPECT_NE(text.find("Scorciatoia: Spazio"), std::string::npos);
    EXPECT_LE(b.ctx->tooltip_shown()->rect.x + b.ctx->tooltip_shown()->rect.w, b.w);
    // A label that says everything gets no tooltip that only repeats it.
    b.hover(350, 110, draw);
    EXPECT_FALSE(b.ctx->tooltip_shown().has_value());
}

TEST(UiTooltips, StayInsideTheWindowNearTheEdges) {
    Bench b;
    ui::ButtonOptions o;
    o.description = "Una descrizione abbastanza lunga da occupare più righe dentro il suggerimento, per vedere dove finisce.";
    const auto draw = [&](ui::Context& c) { (void)ui::button(c, "edge", "Bordo", ui::Rect{1500, 850, 100, 38}, o); };
    b.frame(draw);
    b.hover(1595, 880, draw);
    ASSERT_TRUE(b.ctx->tooltip_shown().has_value());
    const ui::Rect r = b.ctx->tooltip_shown()->rect;
    EXPECT_GE(r.x, 0);
    EXPECT_GE(r.y, 0);
    EXPECT_LE(r.x + r.w, 1600);
    EXPECT_LE(r.y + r.h, 900);
}

TEST(UiConfirm, SizeFollowsTheContentWithinLimits) {
    const auto width_for = [](const std::string& body, float w, float h) {
        Bench b;
        b.w = w, b.h = h;
        const auto draw = [&](ui::Context& c) { (void)ui::confirm(c, "m", "Conferma", body, "Sì", "No"); };
        b.frame(draw);
        b.frame(draw);
        return b.box("m");
    };
    const ui::Rect small = width_for("Breve.", 1600, 900);
    const ui::Rect large = width_for(std::string(40, 'x') + " " + std::string(300, 'y'), 1600, 900);
    EXPECT_FLOAT_EQ(small.w, 360);  // the minimum
    EXPECT_GT(large.w, small.w);
    EXPECT_LE(large.w, 600);        // the maximum
    std::string longest;
    for (int i = 0; i < 80; ++i) longest += "Una riga lunga di conseguenze che non finisce mai. ";
    const ui::Rect tall = width_for(longest, 1280, 720);
    EXPECT_LE(tall.y + tall.h, 720);
    EXPECT_GE(tall.y, 0);
    // The long body scrolls, and the buttons are still there.
    Bench b;
    b.w = 1280, b.h = 720;
    const auto draw = [&](ui::Context& c) { (void)ui::confirm(c, "m", "Conferma", longest, "Sì", "No"); };
    b.frame(draw);
    b.frame(draw);
    EXPECT_TRUE(b.ctx->box("m.body").has_value());
    EXPECT_TRUE(b.ctx->box("m.confirm").has_value());
    EXPECT_TRUE(b.ctx->box("m.cancel").has_value());
}

TEST(UiConfirm, ClickOutsideNeitherClosesNorMovesTheFocus) {
    Bench b;
    bool open = true;
    const auto draw = [&](ui::Context& c) {
        if (open && ui::confirm(c, "m", "Conferma", "Testo", "Sì", "No") != ui::ConfirmResult::None) open = false;
    };
    b.frame(draw);
    b.frame(draw);
    ASSERT_EQ(b.ctx->focus().focused(), "m.cancel");
    EXPECT_TRUE(b.click(5, 5));
    b.frame(draw);
    EXPECT_TRUE(open);
    EXPECT_EQ(b.ctx->focus().focused(), "m.cancel");
    EXPECT_TRUE(b.ctx->focus().visible());
}

// ---------------------------------------------------------------- the order of the layers

TEST(UiLayerStack, EventGoesToTheTopmostLayerFirst) {
    Bench b;
    std::vector<std::string> got;
    const auto draw = [&](ui::Context& c) {
        const ui::Rect r{100, 100, 200, 100};
        for (const auto& [layer, id] : std::vector<std::pair<ui::Layer, std::string>>{
                 {ui::Layer::Hud, "hud"}, {ui::Layer::Panel, "panel"}, {ui::Layer::Overlay, "overlay"}}) {
            c.set_layer(layer);
            if (c.interact(id, r).clicked) got.push_back(id);
        }
        c.set_layer(ui::Layer::Hud);
    };
    b.frame(draw);
    b.click(150, 150);
    b.frame(draw);
    EXPECT_EQ(got, std::vector<std::string>{"overlay"});
    EXPECT_FALSE(b.click(1000, 600));  // nothing there: the map's
}

// The game's keyboard commands: every key of the map scene before phase 2.2C has its command, and none conflicts.
TEST(UiShortcuts, GameCommandTableIsCompleteAndConflictFree) {
    ui::Shortcuts s;
    EXPECT_EQ(app::register_game_commands(s), "");
    EXPECT_TRUE(s.conflicts().empty());
    const std::pair<const char*, const char*> keys[] = {
        {"1", "map.mode.physical"}, {"2", "map.mode.political"}, {"7", "map.mode.economy"}, {"9", "map.mode.evolution"},
        {"K", "map.straits"},       {"C", "map.emblems"},        {"B", "map.modern_borders"}, {"R", "map.rivers"},
        {"H", "map.world"},         {"J", "ui.journal"},         {"M", "ui.messages"},         {"P", "map.province_borders"}, {"O", "map.occupation"},         {"Enter", "army.confirm_route"}, {"Backspace", "army.stop"},
        {"Delete", "army.disband"}, {"Escape", "game.back"},     {"Space", "game.pause"},     {"PageUp", "game.faster"},
        {"PageDown", "game.slower"}, {"F1", "ui.help"},          {"F10", "game.menu"},
        {"F5", "game.save"},        {"A", "map.pan_left"},       {"Left", "map.pan_left"},
        {"D", "map.pan_right"},     {"W", "map.pan_up"},         {"S", "map.pan_down"},       {"Plus", "map.zoom_in"},
        {"Minus", "map.zoom_out"},  {"F12", "game.screenshot"},
    };
    for (const auto& [key, id] : keys) {
        const ui::Command* c = s.match({key}, false, false);
        ASSERT_NE(c, nullptr) << key;
        EXPECT_EQ(c->id, id) << key;
        EXPECT_FALSE(c->label.empty()) << id;
        EXPECT_EQ(s.match({key}, false, true)->id, id) << "the same in developer mode";
    }
    // Phase 2.3: the developer tools answer only in developer mode (--debug), and never under a modal.
    const std::pair<const char*, const char*> dev[] = {
        {"E", "dev.editor"}, {"F3", "dev.debug"}, {"F8", "dev.gallery"}, {"F7", "dev.rmlui"},
        {"3", "map.mode.provinces"}, {"4", "map.mode.review"}, {"5", "map.mode.diagnostics"}, {"6", "map.mode.seas"},
    };
    for (const auto& [key, id] : dev) {
        EXPECT_EQ(s.match({key}, false, false), nullptr) << key << ": hidden without --debug";
        const ui::Command* c = s.match({key}, false, true);
        ASSERT_NE(c, nullptr) << key;
        EXPECT_EQ(c->id, id);
        EXPECT_EQ(c->scope, ui::Scope::Developer);
        EXPECT_EQ(s.match({key}, true, true), nullptr) << key << ": not under a modal";
    }
    EXPECT_EQ(s.keys_label("map.pan_left"), "Freccia sinistra / A");
}

// Phase 2.3: a modal over another one (a confirmation over the pause) covers it whole, text included: the canvas is
// flushed between them. A single modal is drawn as before, without a flush of its own.
TEST(UiModal, ModalOverModalCoversItsText) {
    Bench b;
    bool second = false;
    const auto draw = [&](ui::Context& c) {
        c.begin_modal("first", ui::Rect{40, 40, 400, 600}, "");
        c.text(ui::Face::Ui, 16, "under", 60, 80, ui::Rgba{255, 255, 255, 255});
        c.end_modal();
        if (second) (void)ui::confirm(c, "second", "Titolo", "Testo", "Sì", "No");
    };
    using Kind = ui::RecordingCanvas::Command::Kind;
    const auto flush_between = [&] {
        bool seen_text = false;
        for (const auto& cmd : b.canvas.commands) {
            if (cmd.kind == Kind::Text && cmd.text == "under") seen_text = true;
            if (cmd.kind == Kind::Flush && seen_text) return true;
            if (cmd.kind == Kind::Text && cmd.text == "Titolo") return false;  // the second modal began without a flush
        }
        return false;
    };
    const auto flushes = [&] {
        int n = 0;
        for (const auto& cmd : b.canvas.commands) n += cmd.kind == Kind::Flush ? 1 : 0;
        return n;
    };
    b.frame(draw);
    const int alone = flushes();
    second = true;
    b.frame(draw);
    EXPECT_TRUE(flush_between()) << "the text of the first modal is drawn before the veil of the second";
    EXPECT_EQ(flushes(), alone + 1);
}

// Phase 2.4: the map's tooltip follows the cursor where no element is; over an element it gives way.
TEST(UiTooltip, CursorTooltipOnlyOverNothing) {
    Bench b;
    const auto draw = [&](ui::Context& c) {
        (void)ui::button(c, "btn", "Pulsante", ui::Rect{100, 100, 120, 38});
        ui::TooltipContent tip;
        tip.title = "Venezia";
        tip.rows = {"Stato: Repubblica di Venezia", "Occupata da nessuno"};
        c.cursor_tooltip(std::move(tip));
    };
    b.hover(600, 400, draw);  // the map
    auto shown = b.ctx->tooltip_shown();
    ASSERT_TRUE(shown.has_value());
    EXPECT_NE(shown->text.find("Venezia"), std::string::npos);
    EXPECT_NE(shown->text.find("Stato: Repubblica di Venezia"), std::string::npos);
    EXPECT_LE(shown->rect.x + shown->rect.w, b.w) << "inside the window";
    b.hover(1590, 890, draw);  // the corner: it moves back inside
    shown = b.ctx->tooltip_shown();
    ASSERT_TRUE(shown.has_value());
    EXPECT_LE(shown->rect.x + shown->rect.w, b.w);
    EXPECT_LE(shown->rect.y + shown->rect.h, b.h);
    b.hover(150, 119, draw);  // over the button: never the map's
    shown = b.ctx->tooltip_shown();
    EXPECT_TRUE(!shown.has_value() || shown->text.find("Venezia") == std::string::npos);
}

// Phase 2.4: a native surface registered under the components takes the click; a component drawn over it wins.
TEST(UiInput, NativeSurfacesBlockTheMapUnderTheComponents) {
    Bench b;
    int pressed = 0;
    const auto draw = [&](ui::Context& c) {
        c.set_layer(ui::Layer::Panel);
        if (ui::button(c, "panel.button", "Azione", ui::Rect{220, 220, 100, 38})) ++pressed;
        c.set_layer(ui::Layer::Hud);
        c.block("native.panel.0", ui::Rect{200, 200, 400, 300});  // registered last, in the lowest layer
    };
    b.frame(draw);
    b.frame(draw);
    EXPECT_TRUE(b.click(500, 400)) << "the empty surface takes the click: the map never sees it";
    EXPECT_EQ(b.ctx->router().at(500, 400)->id, "native.panel.0");
    b.click(250, 239);
    b.frame(draw);
    EXPECT_EQ(pressed, 1) << "the component over the surface gets its click";
    EXPECT_FALSE(b.click(900, 700)) << "outside every surface: the map's";
}

// Phase 2.3: the scale steps the preferences accept are the steps of the tokens and of ui::UiScale.
TEST(UiScale, PreferenceChoicesAreTheTokenSteps) {
    ui::Theme theme;
    ASSERT_EQ(theme.load(kRoot / "assets/ui/theme/tokens.json"), "");
    const auto& steps = ui::UiScale::default_steps();
    const auto& choices = app::ui_scale_choices();
    ASSERT_EQ(choices.size(), steps.size());
    ASSERT_EQ(theme.user_scale_steps().size(), steps.size());
    for (std::size_t i = 0; i < steps.size(); ++i) {
        EXPECT_EQ(choices[i], static_cast<int>(std::lround(steps[i] * 100.0f)));
        EXPECT_FLOAT_EQ(theme.user_scale_steps()[i], steps[i]);
    }
    EXPECT_EQ(choices.front(), 85);
    EXPECT_EQ(choices.back(), 150);
}

// Phase 2.3: on/off, with the state written; Enter and Space with the focus; nothing when disabled.
TEST(UiComponents, ToggleChangesAndSaysItsState) {
    Bench b;
    bool value = false, enabled = true;
    int changes = 0;
    const auto draw = [&](ui::Context& c) {
        if (ui::toggle(c, "t", ui::Rect{100, 100, 160, 38}, value, enabled, "Non disponibile qui")) ++changes;
    };
    b.frame(draw);
    EXPECT_TRUE(b.has_text("Disattivo"));
    b.click(120, 119);
    b.frame(draw);
    EXPECT_TRUE(value);
    EXPECT_EQ(changes, 1);
    b.frame(draw);
    EXPECT_TRUE(b.has_text("Attivo"));
    b.key(ui::Key::Space);  // the focus came with the click, but it is not shown yet: keys are the game's
    b.frame(draw);
    EXPECT_TRUE(value);
    b.key(ui::Key::Tab);
    b.frame(draw);
    b.key(ui::Key::Space);
    b.frame(draw);
    EXPECT_FALSE(value);
    enabled = false;
    b.frame(draw);
    b.click(120, 119);
    b.frame(draw);
    EXPECT_FALSE(value) << "disabled: no change";
}

// Phase 2.3: one value of a list between two arrows; stops at the ends.
TEST(UiComponents, ChoiceStepsThroughItsValues) {
    Bench b;
    const std::vector<std::string> values{"Disattivato", "Ogni mese", "Ogni 6 mesi", "Ogni anno"};
    int index = 3;
    const auto draw = [&](ui::Context& c) { (void)ui::choice(c, "c", ui::Rect{100, 100, 260, 38}, values, index); };
    b.frame(draw);
    EXPECT_TRUE(b.has_text("Ogni anno"));
    const auto next = b.ctx->box("c.next"), prev = b.ctx->box("c.previous");
    ASSERT_TRUE(next && prev);
    b.click(next->x + next->w / 2, next->y + next->h / 2);
    b.frame(draw);
    EXPECT_EQ(index, 3) << "the last value: the arrow is off";
    b.click(prev->x + prev->w / 2, prev->y + prev->h / 2);
    b.frame(draw);
    EXPECT_EQ(index, 2);
    b.frame(draw);
    EXPECT_TRUE(b.has_text("Ogni 6 mesi"));
    index = 0;
    b.click(prev->x + prev->w / 2, prev->y + prev->h / 2);
    b.frame(draw);
    EXPECT_EQ(index, 0) << "the first value: the arrow is off";
}

// ---------------------------------------------------------------- toasts (phase 2.5)

namespace {

ui::ToastSpec spec(const std::string& text, ui::ToastSeverity severity, const std::string& action = {}, const std::string& label = {}) {
    ui::ToastSpec s;
    s.text = text;
    s.severity = severity;
    s.action = action;
    s.action_label = label;
    return s;
}

}  // namespace

TEST(UiToast, QueueLimitsDeduplicatesAndPrefersTheSevere) {
    ui::ToastQueue q;
    double now = 10;
    q.push(spec("uno", ui::ToastSeverity::Info), now);
    q.push(spec("due", ui::ToastSeverity::Success), now += 0.1);
    q.push(spec("tre", ui::ToastSeverity::Info), now += 0.1);
    q.push(spec("quattro", ui::ToastSeverity::Info), now += 0.1);
    EXPECT_EQ(q.visible().size(), ui::ToastQueue::kVisible);
    EXPECT_EQ(q.waiting().size(), 1u) << "the fourth waits";
    // The same words again: counted, not repeated.
    const std::uint64_t id = q.push(spec("due", ui::ToastSeverity::Success), now += 0.1);
    EXPECT_EQ(q.visible().size(), 3u);
    EXPECT_EQ(q.waiting().size(), 1u);
    for (const ui::Toast& t : q.visible())
        if (t.id == id) EXPECT_EQ(t.count, 2);
    // An error takes the place of the mildest shown, which waits again (in front of the milder waiting ones).
    q.push(spec("errore", ui::ToastSeverity::Error), now += 0.1);
    EXPECT_EQ(q.visible().size(), 3u);
    bool error_shown = false;
    for (const ui::Toast& t : q.visible()) error_shown = error_shown || t.spec.severity == ui::ToastSeverity::Error;
    EXPECT_TRUE(error_shown);
    ASSERT_EQ(q.waiting().size(), 2u);
    q.push(spec("avviso", ui::ToastSeverity::Warning), now += 0.1);  // full: the warning replaces the remaining info
    EXPECT_EQ(q.waiting().front().spec.severity, ui::ToastSeverity::Info);
    // Time passes: the info and success leave first, the waiting ones come in.
    q.update(now + ui::ToastQueue::duration_of(ui::ToastSeverity::Success) + 0.5, false);
    EXPECT_LE(q.visible().size(), 3u);
    for (const ui::Toast& t : q.visible()) EXPECT_GT(t.expires, now + 4.0);
    q.update(now + 60, false);
    q.update(now + 120, false);
    q.update(now + 180, false);
    EXPECT_TRUE(q.visible().empty());
    EXPECT_TRUE(q.waiting().empty()) << "everything is shown once, then goes";
}

TEST(UiToast, WaitingListIsBoundedAndHoverKeepsAToast) {
    ui::ToastQueue q;
    for (int i = 0; i < 40; ++i) q.push(spec("notizia " + std::to_string(i), ui::ToastSeverity::Info), 1.0 + i * 0.01);
    EXPECT_EQ(q.visible().size(), ui::ToastQueue::kVisible);
    EXPECT_EQ(q.waiting().size(), ui::ToastQueue::kWaiting);
    const std::uint64_t first = q.visible().front().id;
    q.hold(first, 4.9, 3.0);
    q.update(5.5, false);  // past its 4 s, but the mouse is on it
    bool kept = false;
    for (const ui::Toast& t : q.visible()) kept = kept || t.id == first;
    EXPECT_TRUE(kept);
    const std::size_t waiting = q.waiting().size();
    q.set_limit(1);
    EXPECT_EQ(q.visible().size(), 1u) << "a short window shows fewer";
    EXPECT_EQ(q.waiting().size(), waiting + 2) << "the others wait, none is lost";
    q.set_limit(3);
    q.update(5.6, false);
    EXPECT_EQ(q.visible().size(), 3u);
    q.dismiss(first);
    for (const ui::Toast& t : q.visible()) EXPECT_NE(t.id, first);
    q.clear();
    EXPECT_TRUE(q.visible().empty() && q.waiting().empty());
}

TEST(UiToast, SeverityReadsWithoutColourAndClicksWork) {
    Bench b;
    ui::ToastQueue q;
    std::string action;
    bool animations = false;
    const auto draw = [&](ui::Context& c) {
        q.update(c.now(), animations);
        const std::string a = ui::draw_toasts(c, q, 800, 860, 400);
        if (!a.empty()) action = a;
    };
    q.push(spec("Il tesoro è in disavanzo.", ui::ToastSeverity::Warning, "messages", "apre i messaggi"), b.t);
    q.push(spec("Salvataggio riuscito.", ui::ToastSeverity::Success), b.t);
    q.push(spec("Salvataggio non riuscito.", ui::ToastSeverity::Error), b.t);
    b.frame(draw);
    EXPECT_TRUE(b.has_text("Avviso"));
    EXPECT_TRUE(b.has_text("Fatto"));
    EXPECT_TRUE(b.has_text("Errore"));
    EXPECT_TRUE(b.has_text("Il tesoro è in disavanzo."));
    for (const ui::Toast& t : q.visible()) EXPECT_FLOAT_EQ(t.shown, 1.0f) << "no animation: shown at once";
    // Each severity has its own icon (shape), not only its own colour.
    std::set<std::string> icons;
    for (const ui::ToastSeverity s : {ui::ToastSeverity::Info, ui::ToastSeverity::Success, ui::ToastSeverity::Warning, ui::ToastSeverity::Error})
        icons.insert(ui::ToastQueue::icon(s));
    EXPECT_EQ(icons.size(), 4u);
    // A click on the body runs the action and closes it; the close button only closes.
    const ui::Toast warning = q.visible().front();
    const ui::Rect body = b.box("toast." + std::to_string(warning.id));
    b.click(body.x + 30, body.y + body.h - 8);
    b.frame(draw);
    EXPECT_EQ(action, "messages");
    for (const ui::Toast& t : q.visible()) EXPECT_NE(t.id, warning.id);
    const ui::Toast other = q.visible().front();
    const ui::Rect close = b.box("toast." + std::to_string(other.id) + ".close");
    action.clear();
    b.click(close.x + close.w / 2, close.y + close.h / 2);
    b.frame(draw);
    EXPECT_TRUE(action.empty());
    for (const ui::Toast& t : q.visible()) EXPECT_NE(t.id, other.id);
    // With the animations on, a new one slides in over a fraction of a second.
    animations = true;
    q.push(spec("Nuova notizia.", ui::ToastSeverity::Info), b.t);
    b.frame(draw);
    b.frame(draw);
    float shown = 0;
    for (const ui::Toast& t : q.visible())
        if (t.spec.text == "Nuova notizia.") shown = t.shown;
    EXPECT_GT(shown, 0.0f);
    EXPECT_LT(shown, 1.0f);
    for (int i = 0; i < 20; ++i) b.frame(draw);
    for (const ui::Toast& t : q.visible())
        if (t.spec.text == "Nuova notizia.") EXPECT_FLOAT_EQ(t.shown, 1.0f);
}

TEST(UiToast, ToastsTakeTheMouseAndTheHudIconsExist) {
    Bench b;
    ui::ToastQueue q;
    q.push(spec("Una notizia.", ui::ToastSeverity::Info), b.t);
    const auto draw = [&](ui::Context& c) { (void)ui::draw_toasts(c, q, 800, 860, 400); };
    b.frame(draw);
    const ui::Rect body = b.box("toast." + std::to_string(q.visible().front().id));
    EXPECT_TRUE(b.ctx->wants_mouse(body.x + 10, body.y + 10)) << "a toast is not the map";
    for (const char* name : {"hud.treasury", "hud.stability", "hud.debt", "hud.provinces", "hud.army", "hud.wars", "hud.messages", "time.pause", "time.play",
                             "time.faster", "time.slower", "nav.government", "nav.society", "nav.economy", "nav.war", "nav.diplomacy", "nav.journal",
                             "minimap.emblems", "minimap.legend", "minimap.world", "minimap.help", "minimap.map", "nav.overflow", "hud.more"}) {
        EXPECT_NE(b.icons.find(name), nullptr) << name;
    }
}

// ---------------------------------------------------------------- phase 2.8: disabled actions and the keyboard

TEST(UiAccessibility, DisabledActionsAreReachedByTabAndSayWhy) {
    Bench b;
    int done = 0;
    ui::ButtonOptions off = ui::ButtonOptions::of(ui::ButtonStyle::Secondary);
    off.enabled = false;
    off.reason = "Serve almeno due reggimenti.";
    const auto draw = [&](ui::Context& c) {
        if (ui::button(c, "first", "Ferma", ui::Rect{100, 100, 160, 38})) ++done;
        if (ui::button(c, "split", "Dividi", ui::Rect{300, 100, 160, 38}, off)) done += 100;
    };
    b.frame(draw);
    b.key(ui::Key::Tab);
    b.frame(draw);
    ASSERT_EQ(b.ctx->focus().focused(), "first");
    b.key(ui::Key::Tab);  // the disabled one is in the order
    b.frame(draw);
    ASSERT_EQ(b.ctx->focus().focused(), "split");
    EXPECT_TRUE(b.ctx->focus().visible());
    // Its reason is shown beside it with no mouse over it, under the button.
    ASSERT_TRUE(b.ctx->tooltip_shown().has_value());
    EXPECT_NE(b.ctx->tooltip_shown()->text.find("Serve almeno due reggimenti"), std::string::npos);
    EXPECT_GE(b.ctx->tooltip_shown()->rect.y, 138.0f);
    EXPECT_NEAR(b.ctx->tooltip_shown()->rect.x, 300.0f, 0.5f);
    // A focus ring is drawn around it.
    bool ring = false;
    for (const auto& cmd : b.canvas.commands)
        if (cmd.kind == ui::RecordingCanvas::Command::Kind::Frame && cmd.rect.x < 300 && cmd.rect.x > 290 && cmd.rect.w > 160) ring = true;
    EXPECT_TRUE(ring);
    // Enter and Space do nothing on it.
    b.key(ui::Key::Enter);
    b.frame(draw);
    b.key(ui::Key::Space);
    b.frame(draw);
    EXPECT_EQ(done, 0);
    // A click on it neither runs it nor takes the focus.
    b.key(ui::Key::Tab, true);
    b.frame(draw);
    ASSERT_EQ(b.ctx->focus().focused(), "first");
    b.click(350, 110);
    b.frame(draw);
    EXPECT_EQ(done, 0);
    EXPECT_NE(b.ctx->focus().focused(), "split");
    // The enabled one still works from the keyboard.
    for (int i = 0; i < 3 && b.ctx->focus().focused() != "first"; ++i) {
        b.key(ui::Key::Tab);
        b.frame(draw);
    }
    ASSERT_EQ(b.ctx->focus().focused(), "first");
    b.key(ui::Key::Enter);
    b.frame(draw);
    EXPECT_EQ(done, 1);
}

TEST(UiAccessibility, MouseTooltipWinsOverTheFocusedOne) {
    Bench b;
    ui::ButtonOptions a, c2;
    a.description = "Prima azione.";
    c2.description = "Seconda azione.";
    const auto draw = [&](ui::Context& c) {
        (void)ui::button(c, "a", "Uno", ui::Rect{100, 100, 160, 38}, a);
        (void)ui::button(c, "b", "Due", ui::Rect{300, 100, 160, 38}, c2);
    };
    b.frame(draw);
    b.key(ui::Key::Tab);
    b.frame(draw);
    ASSERT_TRUE(b.ctx->tooltip_shown().has_value());
    EXPECT_NE(b.ctx->tooltip_shown()->text.find("Prima azione"), std::string::npos);
    b.hover(350, 110, draw);
    ASSERT_TRUE(b.ctx->tooltip_shown().has_value());
    EXPECT_NE(b.ctx->tooltip_shown()->text.find("Seconda azione"), std::string::npos);
    // Tab again: the keyboard was used last, the focused element's tooltip shows though the cursor rests on the other.
    b.key(ui::Key::Tab);  // a -> b -> a
    b.frame(draw);
    b.key(ui::Key::Tab);
    b.frame(draw);
    ASSERT_EQ(b.ctx->focus().focused(), "a");
    ASSERT_TRUE(b.ctx->tooltip_shown().has_value());
    EXPECT_NE(b.ctx->tooltip_shown()->text.find("Prima azione"), std::string::npos);
}

TEST(UiAccessibility, WrapLinesKeepsEveryLetterAndBreaksIdsNaturally) {
    Bench b;
    const std::string path = "build/reports/provinces/diagnostics.geojson";
    const std::string text = "Fonte: " + path + " · regola territoriale attribuita";
    std::vector<std::string> lines;
    b.frame([&](ui::Context& c) { lines = ui::wrap_lines(c, ui::Face::Ui, 14, text, 120); });
    ASSERT_GT(lines.size(), 2u);
    std::string joined;
    for (const std::string& l : lines) {
        EXPECT_EQ(l.find("…"), std::string::npos) << "nothing cut";
        joined += l;
    }
    std::string letters = text;
    std::erase(letters, ' ');
    std::erase(joined, ' ');
    EXPECT_EQ(joined, letters) << "every letter is kept";
    // The path is broken after a slash, not in the middle of a word.
    bool after_slash = false;
    for (const std::string& l : lines)
        if (!l.empty() && l.back() == '/') after_slash = true;
    EXPECT_TRUE(after_slash);
    // Each line fits.
    b.frame([&](ui::Context& c) {
        for (const std::string& l : lines) EXPECT_LE(c.text_width(ui::Face::Ui, 14, l), 120.5f) << l;
    });
    // A newline starts a new line; an empty text is one empty line.
    b.frame([&](ui::Context& c) {
        EXPECT_EQ(ui::wrap_lines(c, ui::Face::Ui, 14, "a\nb", 400).size(), 2u);
        EXPECT_EQ(ui::wrap_lines(c, ui::Face::Ui, 14, "", 400).size(), 1u);
    });
}

TEST(UiShortcuts, HelpGroupsComeFromTheCommandTable) {
    ui::Shortcuts s;
    ASSERT_EQ(app::register_game_commands(s), "");
    const auto player = app::help_groups(s, false);
    const auto developer = app::help_groups(s, true);
    std::set<std::string> titles;
    std::size_t player_items = 0;
    for (const auto& g : player) {
        titles.insert(g.title);
        player_items += g.items.size();
        EXPECT_NE(g.title, "Sviluppo") << "the developer tools only in developer mode";
        for (const auto& item : g.items) EXPECT_FALSE(item.keys.empty()) << item.label;
    }
    EXPECT_TRUE(titles.contains("Tempo"));
    EXPECT_TRUE(titles.contains("Mappe e livelli"));
    EXPECT_TRUE(titles.contains("Eserciti"));
    // Every command with keys appears once, plus the four lines of the mouse.
    std::size_t with_keys = 0;
    for (const ui::Command& cmd : s.commands()) {
        if (cmd.scope == ui::Scope::Developer || s.keys_label(cmd.id).empty()) continue;
        ++with_keys;
    }
    EXPECT_EQ(player_items, with_keys + 4);
    // The keys shown are the table's: rebinding a command changes the help.
    bool f1 = false;
    for (const auto& g : player)
        for (const auto& item : g.items) f1 = f1 || (item.label == "Aiuto" && item.keys == s.keys_label("ui.help"));
    EXPECT_TRUE(f1);
    bool dev = false;
    for (const auto& g : developer) dev = dev || g.title == "Sviluppo";
    EXPECT_TRUE(dev);
}


// ---------------------------------------------------------------- phase 2.9: the map modes' icons

TEST(UiIconRegistry, OwnIconsAddWithoutTakingALucideName) {
    ui::Icons lucide;
    ASSERT_EQ(lucide.load(kRoot / "assets/ui/icons/lucide.json"), "") << "Lucide alone is complete for its own names";
    EXPECT_EQ(lucide.find("map.religion"), nullptr) << "the sanctuary is not a Lucide icon";
    for (const char* mode : {"map.political", "map.physical", "map.economy", "map.evolution"}) EXPECT_NE(lucide.find(mode), nullptr) << mode;
    EXPECT_EQ(lucide.add(kRoot / "assets/ui/icons/aeternum.json"), "");
    EXPECT_NE(lucide.find("map.religion"), nullptr);
    EXPECT_NE(lucide.add(kRoot / "assets/ui/icons/aeternum.json"), "") << "the same name twice is refused";
    ui::Icons twice;
    ASSERT_EQ(twice.load(kRoot / "assets/ui/icons/lucide.json"), "");
    EXPECT_NE(twice.add(kRoot / "assets/ui/icons/lucide.json"), "") << "Lucide names cannot be drawn again by another file";
    for (const std::string& own : ui::Icons::required_own()) EXPECT_TRUE(ui::Icons::is_own(own)) << own;
    EXPECT_FALSE(ui::Icons::required_own().empty());
}

// ---------------------------------------------------------------- phase 2.10: ellipsis in one pass

TEST(UiText, EllipsizeInOnePassGivesTheSameTextAsMeasuringEveryPrefix) {
    Bench b;
    const render::FontAtlas& atlas = b.fonts.atlas(ui::Face::UiBold, 16);
    // The previous algorithm: drop a letter, trim the spaces, measure again.
    const auto reference = [&](const std::string& text, float width) {
        if (atlas.measure(text, 16, 0) <= width) return text;
        const std::string dots = "\xE2\x80\xA6";
        std::string s = text;
        while (!s.empty()) {
            while (!s.empty() && (static_cast<unsigned char>(s.back()) & 0xC0) == 0x80) s.pop_back();  // a whole letter: its continuation bytes,
            if (!s.empty()) s.pop_back();                                                               // then its first byte
            std::string t = s;
            while (!t.empty() && t.back() == ' ') t.pop_back();
            if (atlas.measure(t + dots, 16, 0) <= width) return t + dots;
        }
        return atlas.measure(dots, 16, 0) <= width ? dots : std::string{};
    };
    const std::vector<std::string> texts = {
        "Il sovrano resta: la guarnigione resiste meglio per 180 giorni, ma se la città cade può essere preso o ucciso",
        "Evacua le scorte: richiede 15 giorni; porta altrove parte delle scorte",
        "Città e repubblica di Zurigo · difende",
        "a b  c   d",
        "Ő Đại Việt — Ä Ö Ü ß « » ‘’",
        "parola_lunghissima_senza_spazi_srb_podunavski",
        "",
    };
    int checked = 0;
    for (const std::string& text : texts)
        for (float w = 0; w <= 420; w += 3.5f) {
            EXPECT_EQ(atlas.ellipsize(text, 16, w), reference(text, w)) << text << " at " << w;
            ++checked;
        }
    EXPECT_GT(checked, 800);
}
