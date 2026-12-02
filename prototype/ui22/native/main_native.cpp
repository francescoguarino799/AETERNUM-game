// Phase 2.2, prototype A: the three views with native components over the game's overlay renderer.
//   ui22_native --root REPO [--size WxH] [--scale S] [--display-scale D] [--lang it|en] [--font ss3|plex]
//               [--shot FILE.bmp [--modal]] [--test] [--measure N]

#include <algorithm>
#include <iostream>

#include "common/shell.hpp"
#include "heraldry/heraldry.hpp"
#include "native/text.hpp"
#include "native/theme.hpp"
#include "native/ui.hpp"

namespace ui22::native {

class NativeBackend final : public Backend {
public:
    std::string name() const override { return "native"; }

    std::string init(Shell& shell) override {
        shell_ = &shell;
        if (std::string e = theme_.load(shell.options().root / "assets/ui/theme/tokens.json"); !e.empty()) return e;
        if (std::string e = fonts_.load(shell.font_ui(), shell.font_ui_bold(), shell.font_historic()); !e.empty()) return e;
        std::string error;
        if (auto img = heraldry::decode_image(shell.model().emblem, error)) {
            emblem_ = render::MapRenderer::create_image_texture(img->width, img->height, img->rgba.data());
            emblem_aspect_ = static_cast<float>(img->width) / static_cast<float>(std::max(1, img->height));
        }
        ui_ = std::make_unique<Ui>(shell.renderer(), theme_, fonts_);
        return {};
    }

    bool handle(const SDL_Event& e) override { return ui_->handle(e, shell_->pixel_scale()); }
    void resize() override {}
    void strings_changed() override {}

    void frame() override {
        theme_.scale = shell_->scale();
        ui_->begin(shell_->width(), shell_->height(), shell_->seconds());
        hud();
        panel();
        if (shell_->model().modal) modal();
        else was_modal_ = false;
        ui_->end();
    }

    std::optional<Rect> rect_of(const std::string& id) override {
        const std::string key = id == "hud" ? "hud" : id == "panel" ? "panel" : id == "modal" ? "modal" : id;
        if (auto b = ui_->box(key)) return Rect{b->x, b->y, b->w, b->h};
        return std::nullopt;
    }
    std::string text_of(const std::string& id) override {
        if (id.rfind("panel.tab.", 0) == 0) {
            const int i = std::stoi(id.substr(10));
            return i < static_cast<int>(tabs_.size()) ? tabs_[i] : std::string();
        }
        return {};
    }
    bool tooltip(Rect& r, std::string& text) override {
        Box b;
        if (!ui_->tooltip_shown(b, text)) return false;
        r = Rect{b.x, b.y, b.w, b.h};
        return true;
    }
    int tabs_inline() override { return ui_->tabs_inline; }
    int tabs_in_overflow() override { return ui_->tabs_overflow; }
    bool modal_text_fits() override { return modal_fits_; }
    void shutdown() override {
        fonts_.release();
        render::MapRenderer::destroy_texture(emblem_);
    }

private:
    std::string tr(const std::string& k, const std::map<std::string, std::string>& a = {}) { return shell_->strings().tr(k, a); }
    float px(const std::string& t) { return theme_.px(t); }
    float px(float v) { return theme_.px(v); }

    // Top bar: identity, three indicators, date, pause and speed.
    void hud() {
        Model& m = shell_->model();
        ui_->layer(Layer::Hud);
        const float W = static_cast<float>(shell_->width()), h = px("topbar.height");
        const Box bar{0, 0, W, h};
        ui_->block("hud", bar);
        ui_->rect(bar, theme_.color("surface.primary"));
        ui_->rect({0, h - 1.0f * theme_.scale, W, 1.0f * theme_.scale}, theme_.color("accent.gold"));
        float x = px("space.4");
        const float title = px("font.lg");
        ui_->text(Face::Historic, title, "AETERNUM", x, h * 0.5f + fonts_.ascent(Face::Historic, title) * 0.36f, theme_.color("text.gold"));
        x += fonts_.measure(Face::Historic, title, "AETERNUM") + px("space.6");
        if (emblem_) {
            const float eh = px(22.0f), ew = eh * emblem_aspect_;
            ui_->image(emblem_, {x, (h - eh) * 0.5f, ew, eh});
            x += ew + px("space.6");
        }
        struct Ind { std::string id, label, value, delta, tip; };
        const Ind inds[] = {
            {"hud.treasury", tr("ui.hud.treasury"), m.treasury, m.treasury_delta, tr("ui.hud.treasury.tip", {{"value", m.treasury}, {"delta", m.treasury_delta}})},
            {"hud.stability", tr("ui.hud.stability"), m.stability, "", ""},
            {"hud.army", tr("ui.hud.armies"), m.men, "", tr("ui.hud.armies.tip", {{"men", m.men}, {"regiments", m.regiments}})},
        };
        const float lsz = px("font.xs"), vsz = px("font.md");
        for (const Ind& i : inds) {
            const float vw = fonts_.measure(Face::UiBold, vsz, i.value) + (i.delta.empty() ? 0 : px("space.1") + fonts_.measure(Face::Ui, lsz, i.delta));
            const float w = std::max(fonts_.measure(Face::Ui, lsz, i.label), vw) + px("space.4");
            const Box b{x, px("space.1"), w, h - px("space.2")};
            ui_->block(i.id, b);
            if (!i.tip.empty()) ui_->tooltip(i.id, i.tip);
            ui_->text(Face::Ui, lsz, i.label, x, px("space.1") + px(16.0f), theme_.color("text.secondary"));
            ui_->text(Face::UiBold, vsz, i.value, x, px("space.1") + px(36.0f), theme_.color("text.primary"));
            if (!i.delta.empty()) ui_->text(Face::Ui, lsz, i.delta, x + fonts_.measure(Face::UiBold, vsz, i.value) + px("space.1"), px("space.1") + px(36.0f), theme_.color("status.success"));
            x += w + px("space.4");
        }
        // Right: speeds, pause, date.
        const float c = px("control.compact"), gap = px("space.1");
        float rx = W - px("space.4");
        for (int s = 5; s >= 1; --s) {
            rx -= c;
            const std::string id = "hud.speed." + std::to_string(s);
            const bool on = m.speed == s;
            if (ui_->button(id, std::string(static_cast<std::size_t>(s), '>'), {rx, (h - c) * 0.5f, c, c}, on ? Style::Primary : Style::Quiet)) m.act("speed:" + std::to_string(s));
            ui_->tooltip(id, tr("ui.hud.speed", {{"n", std::to_string(s)}}));
            rx -= gap;
        }
        rx -= c + px("space.2");
        if (ui_->button("hud.pause", m.paused ? ">" : "II", {rx, (h - c) * 0.5f, c, c}, m.paused ? Style::Danger : Style::Secondary)) m.act("pause");
        const float dsz = px("font.md");
        const float dw = fonts_.measure(Face::UiBold, dsz, m.date) + px("space.6");
        rx -= dw + px("space.3");
        const Box date{rx, (h - c) * 0.5f, dw, c};
        ui_->rect(date, theme_.color("surface.sunken"));
        ui_->border(date, 1.0f * theme_.scale, theme_.color("line.subtle"));
        ui_->text(Face::UiBold, dsz, m.date, rx + px("space.3"), h * 0.5f + fonts_.ascent(Face::UiBold, dsz) * 0.36f, theme_.color("text.gold"));
        if (m.paused) {
            const std::string p = tr("ui.hud.paused");
            const float pw = fonts_.measure(Face::UiBold, px("font.sm"), p);
            ui_->text(Face::UiBold, px("font.sm"), p, rx - pw - px("space.3"), h * 0.5f + fonts_.ascent(Face::UiBold, px("font.sm")) * 0.36f, theme_.color("status.warning"));
        }
    }

    // Right panel: header with the emblem, tabs with "more", a long list, two actions (one disabled, with its reason).
    void panel() {
        Model& m = shell_->model();
        ui_->layer(Layer::Panel);
        const float W = static_cast<float>(shell_->width()), H = static_cast<float>(shell_->height());
        const float pw = std::clamp(W * 0.28f, px("panel.min"), std::min(px("panel.max"), W * 0.5f));
        const float x = W - pw - px("space.3"), y = px("topbar.height") + px("space.3"), ph = H - y - px("space.3");
        const Box p{x, y, pw, ph};
        ui_->block("panel", p);
        ui_->rect(p, theme_.color("surface.primary", 0.97f));
        ui_->border(p, 1.0f * theme_.scale, theme_.color("accent.gold"));
        const float pad = px("space.4");
        // Header
        const float hh = px(92.0f);
        const Box header{x, y, pw, hh};
        ui_->block("panel.header", header);
        float tx = x + pad;
        if (emblem_) {
            const float eh = px(44.0f), ew = eh * emblem_aspect_;
            ui_->image(emblem_, {tx, y + pad, ew, eh});
            ui_->border({tx, y + pad, ew, eh}, 1.0f * theme_.scale, theme_.color("accent.gold"));
            tx += ew + pad;
        }
        const float close = px("control.compact");
        const float tw = x + pw - pad - close - px("space.2") - tx;
        const float tsz = px("font.xl");
        ui_->text(Face::Historic, tsz, fonts_.ellipsize(Face::Historic, tsz, m.state_name, tw), tx, y + pad + fonts_.ascent(Face::Historic, tsz), theme_.color("text.gold"));
        float sy = y + pad + fonts_.ascent(Face::Historic, tsz) + px("space.3") + fonts_.ascent(Face::Ui, px("font.sm"));
        for (const std::string& line : fonts_.wrap(Face::Ui, px("font.sm"), m.state_subtitle, tw)) {
            ui_->text(Face::Ui, px("font.sm"), line, tx, sy, theme_.color("text.secondary"));
            sy += fonts_.line_height(Face::Ui, px("font.sm"));
        }
        ui_->button("panel.close", "\xC3\x97", {x + pw - pad - close, y + pad, close, close}, Style::Quiet);  // ×
        ui_->tooltip("panel.close", tr("ui.action.close"));
        // Tabs
        tabs_ = {tr("ui.panel.tab.overview"), tr("ui.panel.tab.economy"), tr("ui.panel.tab.military"), tr("ui.panel.tab.diplomacy"), tr("ui.panel.tab.court")};
        const float th = px("control.standard");
        const int t = ui_->tab_bar("panel.tab", tabs_, m.tab, {x + 1.0f * theme_.scale, y + hh, pw - 2.0f * theme_.scale, th}, tr("ui.panel.tab.more"));
        if (t >= 0) m.act("tab:" + std::to_string(t));
        // Footer actions
        const float fh = px("control.standard") + pad * 2;
        const float by = y + ph - fh + pad, bw = (pw - pad * 3) * 0.5f;
        if (ui_->button("panel.disband", tr("ui.army.disband"), {x + pad, by, bw, px("control.standard")}, Style::Danger)) m.act("disband.ask");
        ui_->button("panel.disabled", tr("ui.army.recruit"), {x + pad * 2 + bw, by, bw, px("control.standard")}, Style::Secondary, false, tr("ui.army.recruit.reason"));
        ui_->rect({x + pad, y + ph - fh, pw - pad * 2, 1.0f * theme_.scale}, theme_.color("line.subtle"));
        // Body
        const float body_y = y + hh + th + px("space.4");
        const Box body{x + pad, body_y, pw - pad * 2, (y + ph - fh) - body_y - px("space.3")};
        if (m.tab == 1) {
            const float ssz = px("font.sm");
            ui_->text(Face::UiBold, ssz, tr("ui.panel.ledger"), body.x, body.y + fonts_.ascent(Face::UiBold, ssz), theme_.color("text.gold"));
            const Box list{body.x, body.y + px("space.6"), body.w, body.h - px("space.6")};
            const float rh = px(28.0f), sz = px("font.md");
            ui_->scroll_list("panel.list", list, static_cast<int>(m.rows.size()), rh, m.scroll, [&](int i, Box r) {
                const Row& row = m.rows[static_cast<std::size_t>(i)];
                if (i % 2) ui_->rect(r, theme_.color("surface.raised"));
                const float vw = fonts_.measure(Face::UiBold, sz, row.value);
                const float base = r.y + r.h * 0.5f + fonts_.ascent(Face::Ui, sz) * 0.36f;
                ui_->text(Face::Ui, sz, fonts_.ellipsize(Face::Ui, sz, row.label, r.w - vw - px("space.6")), r.x + px("space.2"), base, theme_.color("text.primary"));
                ui_->text(Face::UiBold, sz, row.value, r.x + r.w - vw - px("space.2"), base, theme_.color(row.tone < 0 ? "status.danger" : "status.success"));
            });
        } else {
            const float sz = px("font.md");
            float ly = body.y + fonts_.ascent(Face::Ui, sz);
            ui_->text(Face::Ui, sz, tr("ui.panel.empty"), body.x, ly, theme_.color("text.secondary"));
            ly += fonts_.line_height(Face::Ui, sz) * 1.5f;
            for (const std::string& line : fonts_.wrap(Face::Ui, sz, tr("ui.sample.glyphs"), body.w)) {
                ui_->text(Face::Ui, sz, line, body.x, ly, theme_.color("text.primary"));
                ly += fonts_.line_height(Face::Ui, sz);
            }
        }
    }

    // Confirmation: a veil over everything, title, consequences, Cancel (default focus) and the dangerous action.
    void modal() {
        Model& m = shell_->model();
        ui_->layer(Layer::Modal);
        const float W = static_cast<float>(shell_->width()), H = static_cast<float>(shell_->height());
        ui_->block("modal.veil", {0, 0, W, H});
        ui_->rect({0, 0, W, H}, theme_.color("surface.overlay"));
        const float w = std::min(px(520.0f), W - px("space.8") * 2), pad = px("space.6");
        const float tsz = px("font.xl"), bsz = px("font.md");
        const std::vector<std::string> lines = fonts_.wrap(Face::Ui, bsz, tr("ui.confirm.disband.body", {{"name", m.army_name}, {"men", m.men}}), w - pad * 2);
        modal_fits_ = true;
        for (const std::string& l : lines) modal_fits_ = modal_fits_ && fonts_.measure(Face::Ui, bsz, l) <= w - pad * 2 + 0.5f;
        const float lh = fonts_.line_height(Face::Ui, bsz);
        const float h = pad + tsz * 1.2f + px("space.4") + lh * static_cast<float>(lines.size()) + px("space.6") + px("control.standard") + pad;
        const Box box{(W - w) * 0.5f, (H - h) * 0.5f, w, h};
        ui_->block("modal", box);
        ui_->rect(box, theme_.color("surface.primary"));
        ui_->border(box, 1.0f * theme_.scale, theme_.color("accent.gold"));
        float y = box.y + pad + fonts_.ascent(Face::Historic, tsz);
        ui_->text(Face::Historic, tsz, tr("ui.confirm.disband.title"), box.x + pad, y, theme_.color("text.gold"));
        y += px("space.4") + px("space.2");
        for (const std::string& l : lines) {
            y += lh;
            ui_->text(Face::Ui, bsz, l, box.x + pad, y - lh * 0.25f, theme_.color("text.primary"));
        }
        if (!was_modal_) ui_->set_focus("modal.cancel");  // the safe answer is the default
        was_modal_ = true;
        const float bw = (w - pad * 3) * 0.5f, by = box.y + h - pad - px("control.standard");
        ui_->focusable("modal.cancel");
        ui_->focusable("modal.confirm");
        if (ui_->button("modal.cancel", tr("ui.action.cancel"), {box.x + pad, by, bw, px("control.standard")}, Style::Secondary)) { m.act("modal.cancel"); return; }
        if (ui_->button("modal.confirm", tr("ui.army.disband"), {box.x + pad * 2 + bw, by, bw, px("control.standard")}, Style::Danger)) { m.act("modal.confirm"); return; }
        if (ui_->key(SDLK_ESCAPE)) m.act("modal.cancel");
    }

    Shell* shell_ = nullptr;
    Theme theme_;
    Fonts fonts_;
    std::unique_ptr<Ui> ui_;
    gl::GLuint emblem_ = 0;
    float emblem_aspect_ = 1.5f;
    std::vector<std::string> tabs_;
    bool was_modal_ = false, modal_fits_ = false;
};

}  // namespace ui22::native

int main(int argc, char** argv) {
    ui22::Shell shell(ui22::parse_options(argc, argv));
    ui22::native::NativeBackend backend;
    return shell.run(backend);
}
