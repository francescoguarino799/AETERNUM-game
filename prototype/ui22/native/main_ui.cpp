// Phase 2.2b: the native prototype of phase 2.2 rebuilt on the game's interface layer (src/ui): the same three views,
// the same 24 checks of the input test. The 2.2 version (main_native.cpp with theme/text/ui.cpp) stays as ui22_native_v22.
//   ui22_native --root REPO [--size WxH] [--scale S] [--display-scale D] [--lang it|en] [--shot FILE.bmp [--modal]] [--test]
//               [--measure N]

#include <algorithm>
#include <iostream>

#include "common/shell.hpp"
#include "heraldry/heraldry.hpp"
#include "ui/components.hpp"
#include "ui/sdl_input.hpp"

namespace ui22::native {

namespace ui = aeternum::ui;

class UiBackend final : public Backend {
public:
    std::string name() const override { return "native (src/ui)"; }

    std::string init(Shell& shell) override {
        shell_ = &shell;
        const auto root = shell.options().root;
        if (std::string e = theme_.load(root / "assets/ui/theme/tokens.json"); !e.empty()) return e;
        if (std::string e = fonts_.load(theme_, root); !e.empty()) return e;
        if (std::string e = icons_.load(root / "assets/ui/icons/lucide.json"); !e.empty()) return e;
        std::string error;
        if (auto img = heraldry::decode_image(shell.model().emblem, error)) {
            emblem_ = render::MapRenderer::create_image_texture(img->width, img->height, img->rgba.data());
            emblem_aspect_ = static_cast<float>(img->width) / static_cast<float>(std::max(1, img->height));
        }
        ctx_ = std::make_unique<ui::Context>(theme_, fonts_, &icons_);
        const auto pixels = ui::ornament_pixels(theme_, 64, 24);
        ornament_ = ui::Ornament{render::MapRenderer::create_image_texture(64, 64, pixels.data()), 64, 24, 12.0f};
        ctx_->set_ornament(ornament_);
        return {};
    }

    bool handle(const SDL_Event& e) override {
        const auto event = ui::event_from_sdl(e, shell_->pixel_scale());
        return event && ctx_->handle(*event);
    }
    void resize() override {}
    void strings_changed() override {}

    void frame() override {
        shell_->renderer().begin_overlay(shell_->width(), shell_->height());
        ctx_->begin_frame(static_cast<float>(shell_->width()), static_cast<float>(shell_->height()), shell_->scale(), shell_->seconds());
        hud();
        panel();
        if (shell_->model().modal) modal();
        ui::RendererCanvas canvas(shell_->renderer(), fonts_, ctx_->scale());
        ctx_->end_frame(canvas);
        shell_->renderer().end_overlay();
    }

    std::optional<Rect> rect_of(const std::string& id) override {
        const auto b = ctx_->box(id);
        if (!b) return std::nullopt;
        const float s = ctx_->scale();  // logical units to drawable pixels
        return Rect{b->x * s, b->y * s, b->w * s, b->h * s};
    }
    std::string text_of(const std::string& id) override {
        if (id.rfind("panel.tab.", 0) == 0) {
            const std::size_t i = std::stoul(id.substr(10));
            return i < tabs_.size() ? tabs_[i] : std::string();
        }
        return {};
    }
    bool tooltip(Rect& r, std::string& text) override {
        const auto shown = ctx_->tooltip_shown();
        if (!shown) return false;
        const float s = ctx_->scale();
        r = Rect{shown->rect.x * s, shown->rect.y * s, shown->rect.w * s, shown->rect.h * s};
        text = shown->text;
        return true;
    }
    int tabs_inline() override { return tab_result_.inline_count; }
    int tabs_in_overflow() override { return tab_result_.overflow; }
    bool modal_text_fits() override { return modal_fits_; }
    void shutdown() override {
        ctx_.reset();
        fonts_.release();
        render::MapRenderer::destroy_texture(emblem_);
        render::MapRenderer::destroy_texture(ornament_.texture);
    }

private:
    std::string tr(const std::string& k, const std::map<std::string, std::string>& a = {}) { return shell_->strings().tr(k, a); }
    float tok(const char* t) const { return theme_.size(t); }

    // Top bar: identity, three indicators, date, pause and speed (icons from Lucide).
    void hud() {
        Model& m = shell_->model();
        ui::Context& c = *ctx_;
        c.set_layer(ui::Layer::Hud);
        const ui::Rect vp = c.viewport();
        const float h = tok("topbar.height");
        ui::Rect bar{0, 0, vp.w, h};
        c.block("hud", bar);
        c.fill(bar, theme_.color("surface.primary"));
        c.fill(ui::Rect{0, h - 1, vp.w, 1}, theme_.color("accent.gold"));
        ui::Rect row = ui::inset(bar, ui::Insets::xy(tok("space.4"), 0));
        const float title = tok("font.lg");
        const float tw = c.text_width(ui::Face::Historic, title, "AETERNUM");
        ui::label(c, ui::take_left(row, tw, tok("space.6")), "AETERNUM", ui::text_style(c, ui::Face::Historic, "font.lg", "text.gold"));
        if (emblem_) {
            const float eh = 22.0f;
            const ui::Rect er = ui::take_left(row, eh * emblem_aspect_, tok("space.6"));
            c.image(emblem_, ui::Rect{er.x, (h - eh) * 0.5f, er.w, eh});
        }
        struct Ind {
            std::string id, label, value, delta, tip;
        };
        const Ind inds[] = {
            {"hud.treasury", tr("ui.hud.treasury"), m.treasury, m.treasury_delta, tr("ui.hud.treasury.tip", {{"value", m.treasury}, {"delta", m.treasury_delta}})},
            {"hud.stability", tr("ui.hud.stability"), m.stability, "", ""},
            {"hud.army", tr("ui.hud.armies"), m.men, "", tr("ui.hud.armies.tip", {{"men", m.men}, {"regiments", m.regiments}})},
        };
        const float lsz = tok("font.xs"), vsz = tok("font.md");
        for (const Ind& i : inds) {
            const float vw = c.text_width(ui::Face::UiBold, vsz, i.value) + (i.delta.empty() ? 0 : tok("space.1") + c.text_width(ui::Face::Ui, lsz, i.delta));
            const float w = std::max(c.text_width(ui::Face::Ui, lsz, i.label), vw) + tok("space.4");
            const ui::Rect b = ui::take_left(row, w, tok("space.4"));
            const ui::Rect cell{b.x, tok("space.1"), w, h - tok("space.2")};
            c.block(i.id, cell);
            c.tooltip(i.id, i.tip);
            c.text(ui::Face::Ui, lsz, i.label, cell.x, cell.y + 16.0f, theme_.color("text.secondary"));
            c.text(ui::Face::UiBold, vsz, i.value, cell.x, cell.y + 36.0f, theme_.color("text.primary"));
            if (!i.delta.empty()) {
                c.text(ui::Face::Ui, lsz, i.delta, cell.x + c.text_width(ui::Face::UiBold, vsz, i.value) + tok("space.1"), cell.y + 36.0f, theme_.color("status.success"));
            }
        }
        // Right: speeds, pause, date.
        const float cs = tok("control.compact"), gap = tok("space.1");
        ui::Rect right = ui::inset(bar, ui::Insets::xy(tok("space.4"), (h - cs) * 0.5f));
        for (int s = 5; s >= 1; --s) {
            const std::string id = "hud.speed." + std::to_string(s);
            ui::ButtonOptions o = ui::ButtonOptions::of(ui::ButtonStyle::Quiet);
            o.selected = m.speed == s;
            o.description = tr("ui.hud.speed", {{"n", std::to_string(s)}});
            const ui::Rect b = ui::take_right(right, cs, gap);
            // The number of the speed: an icon and a number do not fit a compact square, and five equal icons say nothing.
            if (ui::button(c, id, std::to_string(s), b, o)) m.act("speed:" + std::to_string(s));
        }
        (void)ui::take_right(right, tok("space.2"));
        ui::ButtonOptions p = ui::ButtonOptions::of(m.paused ? ui::ButtonStyle::Danger : ui::ButtonStyle::Secondary);
        p.icon = m.paused ? "time.play" : "time.pause";
        p.description = m.paused ? tr("ui.hud.paused") : tr("ui.hud.speed", {{"n", std::to_string(m.speed)}});
        if (ui::button(c, "hud.pause", {}, ui::take_right(right, cs, tok("space.3")), p)) m.act("pause");
        const float dsz = tok("font.md");
        const float dw = c.text_width(ui::Face::UiBold, dsz, m.date) + tok("space.6");
        const ui::Rect date = ui::take_right(right, dw, tok("space.3"));
        c.fill(date, theme_.color("surface.sunken"), tok("radius.control"));
        c.frame(date, tok("border.hairline"), theme_.color("line.subtle"), tok("radius.control"));
        ui::label(c, date, m.date, ui::TextStyle{ui::Face::UiBold, dsz, theme_.color("text.gold"), ui::Align::Center});
        if (m.paused) {
            const std::string paused = tr("ui.hud.paused");
            const float pw = c.text_width(ui::Face::UiBold, tok("font.sm"), paused);
            ui::label(c, ui::take_right(right, pw), paused, ui::text_style(c, ui::Face::UiBold, "font.sm", "status.warning"));
        }
    }

    // Right panel: header with the emblem, tabs with "more", a long list, two actions (one disabled, with its reason).
    void panel() {
        Model& m = shell_->model();
        ui::Context& c = *ctx_;
        c.set_layer(ui::Layer::Panel);
        const ui::Rect vp = c.viewport();
        const float pw = std::clamp(vp.w * 0.28f, tok("panel.min"), std::min(tok("panel.max"), vp.w * 0.5f));
        const float top = tok("topbar.height") + tok("space.3");
        const ui::Rect p{vp.w - pw - tok("space.3"), top, pw, vp.h - top - tok("space.3")};
        ui::Rect inner = ui::panel(c, "panel", p);
        // Header
        ui::Rect header = ui::take_top(inner, 92.0f - tok("space.4"), 0);
        c.block("panel.header", ui::Rect{p.x, p.y, p.w, 92.0f});
        if (emblem_) {
            const float eh = 44.0f;
            const ui::Rect er = ui::take_left(header, eh * emblem_aspect_, tok("space.4"));
            const ui::Rect img{er.x, er.y, er.w, eh};
            c.image(emblem_, img);
            c.frame(img, tok("border.hairline"), theme_.color("accent.gold"));
        }
        const float close = tok("control.compact");
        ui::ButtonOptions co = ui::ButtonOptions::of(ui::ButtonStyle::Quiet);
        co.description = tr("ui.action.close");
        const ui::Rect close_column = ui::take_right(header, close, tok("space.2"));
        (void)ui::icon_button(c, "panel.close", "action.close", ui::Rect{close_column.x, close_column.y, close, close}, co);
        const float tsz = tok("font.xl");
        ui::label(c, ui::take_top(header, tsz * 1.3f, tok("space.1")), m.state_name, ui::text_style(c, ui::Face::Historic, "font.xl", "text.gold"), "panel.title");
        (void)ui::paragraph(c, header, m.state_subtitle, ui::text_style(c, ui::Face::Ui, "font.sm", "text.secondary"));
        // Tabs
        tabs_ = {tr("ui.panel.tab.overview"), tr("ui.panel.tab.economy"), tr("ui.panel.tab.military"), tr("ui.panel.tab.diplomacy"), tr("ui.panel.tab.court")};
        const ui::Rect tabs{p.x + 1, p.y + 92.0f, p.w - 2, tok("control.standard")};
        tab_result_ = ui::tab_bar(c, "panel.tab", tabs_, m.tab, tabs, tr("ui.panel.tab.more"));
        if (tab_result_.clicked >= 0) m.act("tab:" + std::to_string(tab_result_.clicked));
        // Footer actions
        const float pad = tok("space.4"), ch = tok("control.standard");
        const float fh = ch + pad * 2;
        const float bw = (p.w - pad * 3) * 0.5f, by = p.y + p.h - fh + pad;
        if (ui::button(c, "panel.disband", tr("ui.army.disband"), ui::Rect{p.x + pad, by, bw, ch}, ui::ButtonOptions::of(ui::ButtonStyle::Danger))) {
            m.act("disband.ask");
        }
        ui::ButtonOptions off = ui::ButtonOptions::of(ui::ButtonStyle::Secondary);
        off.enabled = false;
        off.reason = tr("ui.army.recruit.reason");
        (void)ui::button(c, "panel.disabled", tr("ui.army.recruit"), ui::Rect{p.x + pad * 2 + bw, by, bw, ch}, off);
        c.fill(ui::Rect{p.x + pad, p.y + p.h - fh, p.w - pad * 2, 1}, theme_.color("line.subtle"));
        // Body
        const float body_y = tabs.y + tabs.h + tok("space.4");
        const ui::Rect body{p.x + pad, body_y, p.w - pad * 2, (p.y + p.h - fh) - body_y - tok("space.3")};
        if (m.tab == 1) {
            const float ssz = tok("font.sm");
            ui::Rect b = body;
            ui::label(c, ui::take_top(b, ssz * 1.5f, tok("space.2")), tr("ui.panel.ledger"), ui::text_style(c, ui::Face::UiBold, "font.sm", "text.gold"));
            c.state("panel.list").scroll = m.scroll;
            const float sz = tok("font.md");
            ui::list(c, "panel.list", b, static_cast<int>(m.rows.size()), 28.0f, [&](int i, const ui::Rect& r) {
                const Row& row = m.rows[static_cast<std::size_t>(i)];
                if (i % 2) c.fill(r, theme_.color("surface.raised"));
                const float vw = c.text_width(ui::Face::UiBold, sz, row.value);
                const float base = c.centred_baseline(ui::Face::Ui, sz, r.y, r.h);
                c.text(ui::Face::Ui, sz, c.ellipsize(ui::Face::Ui, sz, row.label, r.w - vw - tok("space.6")), r.x + tok("space.2"), base, theme_.color("text.primary"));
                c.text(ui::Face::UiBold, sz, row.value, r.x + r.w - vw - tok("space.2"), base, theme_.color(row.tone < 0 ? "status.danger" : "status.success"));
            });
            m.scroll = c.state("panel.list").scroll;
        } else {
            ui::Rect b = body;
            const float sz = tok("font.md");
            ui::label(c, ui::take_top(b, c.line_height(ui::Face::Ui, sz) * 1.5f), tr("ui.panel.empty"), ui::text_style(c, ui::Face::Ui, "font.md", "text.secondary"));
            (void)ui::paragraph(c, b, tr("ui.sample.glyphs"), ui::text_style(c, ui::Face::Ui, "font.md", "text.primary"));
        }
    }

    // Confirmation: the Confirm component (veil, Cancel as default focus, Esc).
    void modal() {
        Model& m = shell_->model();
        ui::Context& c = *ctx_;
        const std::string body = tr("ui.confirm.disband.body", {{"name", m.army_name}, {"men", m.men}});
        const float w = std::min(520.0f, c.viewport().w - tok("space.8") * 2), pad = tok("space.6");
        modal_fits_ = true;
        for (const std::string& l : c.wrap(ui::Face::Ui, tok("font.md"), body, w - pad * 2)) {
            modal_fits_ = modal_fits_ && c.text_width(ui::Face::Ui, tok("font.md"), l) <= w - pad * 2 + 0.5f;
        }
        switch (ui::confirm(c, "modal", tr("ui.confirm.disband.title"), body, tr("ui.army.disband"), tr("ui.action.cancel"))) {
            case ui::ConfirmResult::Confirm: m.act("modal.confirm"); break;
            case ui::ConfirmResult::Cancel: m.act("modal.cancel"); break;
            case ui::ConfirmResult::None: break;
        }
    }

    Shell* shell_ = nullptr;
    ui::Theme theme_;
    ui::Fonts fonts_;
    ui::Icons icons_;
    std::unique_ptr<ui::Context> ctx_;
    gl::GLuint emblem_ = 0;
    ui::Ornament ornament_{};
    float emblem_aspect_ = 1.5f;
    std::vector<std::string> tabs_;
    ui::TabBarResult tab_result_;
    bool modal_fits_ = false;
};

}  // namespace ui22::native

int main(int argc, char** argv) {
    ui22::Shell shell(ui22::parse_options(argc, argv));
    ui22::native::UiBackend backend;
    return shell.run(backend);
}
