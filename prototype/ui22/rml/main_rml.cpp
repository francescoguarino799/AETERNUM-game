// Phase 2.2, prototype B: the same three views with RmlUi 6.3 (the official SDL platform and OpenGL 3 renderer that the
// game already builds for its RmlUi prototype), the same model, strings, fonts, map and input script as prototype A.
//   ui22_rmlui --root REPO [--size WxH] [--scale S] [--display-scale D] [--lang it|en] [--font ss3|plex]
//              [--shot FILE.bmp [--modal]] [--test] [--measure N]

#include <RmlUi/Core.h>
#include <RmlUi_Platform_SDL.h>
#include <RmlUi_Renderer_GL3.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <iostream>

#include "common/shell.hpp"
#include "heraldry/heraldry.hpp"

unsigned int aeternum_rmlui_output_framebuffer() { return 0; }  // the patched GL3 renderer composes into the window

namespace ui22::rml {

struct T {
    Rml::String treasury, treasury_tip, stability, army, army_tip, paused, close, tab0, tab1, tab2, tab3, tab4, more, ledger, empty, sample, disband, recruit,
        recruit_reason, cancel, confirm_title, confirm_body, speed1, speed2, speed3, speed4, speed5;
};
struct RowV {
    Rml::String label, value;
    int tone = 0;
};

// The official renderer reads only TGA: PNG emblems through the game's decoder, premultiplied (as app/rml_prototype.cpp).
class Gl3 final : public RenderInterface_GL3 {
public:
    Rml::TextureHandle LoadTexture(Rml::Vector2i& dimensions, const Rml::String& source) override {
        std::string error;
        auto image = heraldry::decode_image(std::filesystem::path(std::u8string(source.begin(), source.end())), error);
        if (!image) return 0;
        for (std::size_t i = 0; i + 3 < image->rgba.size(); i += 4)
            for (std::size_t k = 0; k < 3; ++k) image->rgba[i + k] = static_cast<std::uint8_t>(image->rgba[i + k] * image->rgba[i + 3] / 255);
        dimensions = Rml::Vector2i(image->width, image->height);
        return GenerateTexture({image->rgba.data(), image->rgba.size()}, dimensions);
    }
};

class RmlBackend final : public Backend, public Rml::EventListener {
public:
    std::string name() const override { return "rmlui"; }

    std::string init(Shell& shell) override {
        shell_ = &shell;
        Rml::String message;
        if (!RmlGL3::Initialize(&message)) return "RmlUi GL3: " + message;
        system_ = std::make_unique<SystemInterface_SDL>(shell.window());
        renderer_ = std::make_unique<Gl3>();
        if (!*renderer_) return "RmlUi GL3 renderer could not be created";
        renderer_->SetViewport(shell.width(), shell.height());
        Rml::SetRenderInterface(renderer_.get());
        Rml::SetSystemInterface(system_.get());
        Rml::Initialise();
        const auto root = shell.options().root;
        for (const auto& f : {shell.font_ui(), shell.font_ui_bold(), shell.font_historic()})
            if (!Rml::LoadFontFace(f.generic_string())) return "RmlUi cannot load " + f.generic_string();
        context_ = Rml::CreateContext("ui22", Rml::Vector2i(shell.width(), shell.height()));
        if (!context_) return "RmlUi context";
        context_->SetDensityIndependentPixelRatio(shell.scale());
        if (std::string e = bind(); !e.empty()) return e;
        doc_ = context_->LoadDocument((root / "prototype/ui22/rml/ui22.rml").generic_string());
        modal_ = context_->LoadDocument((root / "prototype/ui22/rml/modal.rml").generic_string());
        if (!doc_ || !modal_) return "RmlUi documents not loaded (prototype/ui22/rml)";
        doc_->Show();
        modal_->AddEventListener(Rml::EventId::Keydown, this);
        relayout_tabs_ = true;
        return {};
    }

    // Esc closes the dialog; Tab and Enter are RmlUi's own (tab-index: auto, Enter clicks the focused element).
    void ProcessEvent(Rml::Event& event) override {
        if (event.GetParameter<int>("key_identifier", 0) == Rml::Input::KI_ESCAPE && shell_->model().modal) {
            shell_->model().act("modal.cancel");
            dirty_ = true;
            event.StopPropagation();
        }
    }

    bool handle(const SDL_Event& e) override {
        SDL_Event copy = e;
        if (e.type == SDL_EVENT_MOUSE_MOTION) { mx_ = e.motion.x * shell_->pixel_scale(); my_ = e.motion.y * shell_->pixel_scale(); }
        const bool propagate = RmlSDL::InputEventHandler(context_, shell_->window(), copy);
        if (std::getenv("UI22_DEBUG") && (e.type == SDL_EVENT_MOUSE_BUTTON_UP || e.type == SDL_EVENT_MOUSE_BUTTON_DOWN)) { Rml::Element* h = context_->GetHoverElement(); std::fprintf(stderr, e.type == SDL_EVENT_MOUSE_BUTTON_DOWN ? "rmlui DOWN at %.0f,%.0f hover %s modal visible %d\n" : "rmlui up at %.0f,%.0f hover %s modal visible %d\n", e.button.x, e.button.y, h ? h->GetId().c_str() : "-", modal_->IsVisible() ? 1 : 0); Rml::Element* fe = context_->GetFocusElement(); std::fprintf(stderr, "      focus %s\n", fe ? fe->GetId().c_str() : "-"); }
        if (std::getenv("UI22_DEBUG") && e.type == SDL_EVENT_KEY_DOWN) { Rml::Element* f = context_->GetFocusElement(); std::fprintf(stderr, "rmlui key %d focus %s propagate %d modal visible %d\n", static_cast<int>(e.key.key), f ? f->GetId().c_str() : "-", propagate ? 1 : 0, modal_->IsVisible() ? 1 : 0); }
        bool taken = !propagate;
        // A click outside the dialog must not take the focus from its buttons: RmlUi gives it to the nearest focusable
        // ancestor of what was clicked (the document), so the last button that had it gets it back.
        if (modal_->IsVisible()) {
            Rml::Element* f = context_->GetFocusElement();
            if (f && f != modal_ && f->GetOwnerDocument() == modal_) modal_focus_ = f;
            else if (modal_focus_ && (f == modal_ || f == nullptr)) modal_focus_->Focus(true);
        } else modal_focus_ = nullptr;
        if (e.type == SDL_EVENT_MOUSE_BUTTON_UP && menu_open_) {  // a click elsewhere closes the "more" menu
            Rml::Element* h = context_->GetHoverElement();
            bool inside = false;
            for (Rml::Element* p = h; p; p = p->GetParentNode()) if (p->GetId() == "more-menu" || p->GetId() == "tab-more") inside = true;
            if (!inside) { menu_open_ = false; dirty_ = true; }
        }
        // Over an element of the UI the map gets nothing (RmlUi already says so for clicks and wheel; motion too).
        if (e.type == SDL_EVENT_MOUSE_MOTION || e.type == SDL_EVENT_MOUSE_BUTTON_DOWN || e.type == SDL_EVENT_MOUSE_BUTTON_UP || e.type == SDL_EVENT_MOUSE_WHEEL)
            taken = taken || context_->IsMouseInteracting();
        if (e.type == SDL_EVENT_KEY_DOWN || e.type == SDL_EVENT_KEY_UP) taken = shell_->model().modal && !propagate;
        return taken;
    }

    void resize() override {
        renderer_->SetViewport(shell_->width(), shell_->height());
        context_->SetDimensions(Rml::Vector2i(shell_->width(), shell_->height()));
        context_->SetDensityIndependentPixelRatio(shell_->scale());
        relayout_tabs_ = true;
    }
    void strings_changed() override {
        fill_strings();
        dirty_ = true;
        relayout_tabs_ = true;
    }

    void frame() override {
        Model& m = shell_->model();
        const auto stamp = std::tuple{m.paused, m.speed, m.tab, m.modal, m.lang, m.executed.size(), menu_open_, inline_count_};
        if (dirty_ || stamp != stamp_) { model_.DirtyAllVariables(); dirty_ = false; stamp_ = stamp; }
        // The modal document follows the model; its safe answer has the focus.
        if (m.modal && !modal_->IsVisible()) {
            modal_->Show(Rml::ModalFlag::Modal, Rml::FocusFlag::Document);
            focus_cancel_ = true;  // an element can take the focus only once laid out: after the next Update
        } else if (!m.modal && modal_->IsVisible()) modal_->Hide();
        context_->Update();
        if (focus_cancel_) {
            if (Rml::Element* e = modal_->GetElementById("modal-cancel")) e->Focus(true);
            focus_cancel_ = false;
            context_->Update();
        }
        if (relayout_tabs_) layout_tabs();
        if (Rml::Element* list = doc_->GetElementById("panel-list")) m.scroll = list->GetScrollTop();
        tooltip_frame();
        renderer_->BeginFrame();
        context_->Render();
        renderer_->EndFrame();
    }

    std::optional<Rect> rect_of(const std::string& id) override {
        static const std::map<std::string, std::string> ids = {{"hud", "hud"}, {"panel", "panel"}, {"modal", "modal-box"}, {"panel.header", "panel-header"}, {"panel.list", "panel-list"},
                                                               {"hud.pause", "pause"}, {"hud.treasury", "ind-treasury"}, {"panel.disband", "disband"}, {"panel.disabled", "recruit"},
                                                               {"modal.cancel", "modal-cancel"}, {"modal.confirm", "modal-confirm"}};
        std::string rid;
        if (auto it = ids.find(id); it != ids.end()) rid = it->second;
        else if (id.rfind("hud.speed.", 0) == 0) rid = "speed-" + id.substr(10);
        else if (id.rfind("panel.tab.", 0) == 0) rid = "tab-" + id.substr(10);
        else return std::nullopt;
        Rml::Element* e = (rid.rfind("modal", 0) == 0 ? modal_ : doc_)->GetElementById(rid);
        if (!e || !e->IsVisible()) return std::nullopt;
        const Rml::Vector2f at = e->GetAbsoluteOffset(Rml::BoxArea::Border), size = e->GetBox().GetSize(Rml::BoxArea::Border);
        return Rect{at.x, at.y, size.x, size.y};
    }
    std::string text_of(const std::string& id) override {
        if (id.rfind("panel.tab.", 0) == 0)
            if (Rml::Element* e = doc_->GetElementById("tab-" + id.substr(10))) return e->GetInnerRML();
        return {};
    }
    bool tooltip(Rect& r, std::string& text) override {
        if (tip_text_.empty()) return false;
        r = tip_rect_;
        text = tip_text_;
        return true;
    }
    int tabs_inline() override { return inline_count_; }
    int tabs_in_overflow() override {
        // Reachable through the menu only if the "more" button is there.
        Rml::Element* more = doc_->GetElementById("tab-more");
        return more && more->IsVisible() ? 5 - inline_count_ : 0;
    }
    bool modal_text_fits() override {
        Rml::Element* b = modal_->GetElementById("modal-body");
        return b && b->GetScrollWidth() <= b->GetClientWidth() + 0.5f;
    }
    void shutdown() override {
        Rml::Shutdown();
        renderer_.reset();
        RmlGL3::Shutdown();
    }

private:
    std::string bind() {
        Rml::DataModelConstructor c = context_->CreateDataModel("m");
        if (!c) return "data model";
        if (auto h = c.RegisterStruct<T>()) {
            h.RegisterMember("treasury", &T::treasury); h.RegisterMember("treasury_tip", &T::treasury_tip); h.RegisterMember("stability", &T::stability);
            h.RegisterMember("army", &T::army); h.RegisterMember("army_tip", &T::army_tip); h.RegisterMember("paused", &T::paused); h.RegisterMember("close", &T::close);
            h.RegisterMember("tab0", &T::tab0); h.RegisterMember("tab1", &T::tab1); h.RegisterMember("tab2", &T::tab2); h.RegisterMember("tab3", &T::tab3);
            h.RegisterMember("tab4", &T::tab4); h.RegisterMember("more", &T::more); h.RegisterMember("ledger", &T::ledger); h.RegisterMember("empty", &T::empty);
            h.RegisterMember("sample", &T::sample); h.RegisterMember("disband", &T::disband); h.RegisterMember("recruit", &T::recruit);
            h.RegisterMember("recruit_reason", &T::recruit_reason); h.RegisterMember("cancel", &T::cancel); h.RegisterMember("confirm_title", &T::confirm_title);
            h.RegisterMember("confirm_body", &T::confirm_body); h.RegisterMember("speed1", &T::speed1); h.RegisterMember("speed2", &T::speed2);
            h.RegisterMember("speed3", &T::speed3); h.RegisterMember("speed4", &T::speed4); h.RegisterMember("speed5", &T::speed5);
        }
        if (auto h = c.RegisterStruct<RowV>()) { h.RegisterMember("label", &RowV::label); h.RegisterMember("value", &RowV::value); h.RegisterMember("tone", &RowV::tone); }
        c.RegisterArray<std::vector<RowV>>();
        Model& m = shell_->model();
        for (const Row& r : m.rows) rows_.push_back({r.label, r.value, r.tone});
        fill_strings();
        plex_ = shell_->options().font == "plex";
        c.Bind("t", &t_);
        c.Bind("rows", &rows_);
        c.Bind("paused", &m.paused);
        c.Bind("speed", &m.speed);
        c.Bind("tab", &m.tab);
        c.Bind("date", &m.date);
        c.Bind("treasury", &m.treasury);
        c.Bind("delta", &m.treasury_delta);
        c.Bind("stability", &m.stability);
        c.Bind("men", &m.men);
        c.Bind("state_name", &m.state_name);
        c.Bind("subtitle", &m.state_subtitle);
        c.Bind("emblem", &m.emblem);
        c.Bind("inline_count", &inline_count_);
        c.Bind("menu_open", &menu_open_);
        c.Bind("plex", &plex_);
        c.BindEventCallback("act", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& args) {
            if (args.empty()) return;
            const std::string a = args[0].Get<Rml::String>();
            if (std::getenv("UI22_DEBUG")) std::fprintf(stderr, "rmlui act %s (modal %d)\n", a.c_str(), shell_->model().modal ? 1 : 0);
            if (a == "more") menu_open_ = !menu_open_;
            else {
                if (a.rfind("tab:", 0) == 0) menu_open_ = false;
                shell_->model().act(a);
            }
            dirty_ = true;
        });
        model_ = c.GetModelHandle();
        return {};
    }

    void fill_strings() {
        const Strings& s = shell_->strings();
        const Model& m = shell_->model();
        auto tr = [&](const std::string& k, const std::map<std::string, std::string>& a = {}) { return s.tr(k, a); };
        t_ = T{tr("ui.hud.treasury"), tr("ui.hud.treasury.tip", {{"value", m.treasury}, {"delta", m.treasury_delta}}), tr("ui.hud.stability"), tr("ui.hud.armies"),
               tr("ui.hud.armies.tip", {{"men", m.men}, {"regiments", m.regiments}}), tr("ui.hud.paused"), tr("ui.action.close"), tr("ui.panel.tab.overview"),
               tr("ui.panel.tab.economy"), tr("ui.panel.tab.military"), tr("ui.panel.tab.diplomacy"), tr("ui.panel.tab.court"), tr("ui.panel.tab.more"),
               tr("ui.panel.ledger"), tr("ui.panel.empty"), tr("ui.sample.glyphs"), tr("ui.army.disband"), tr("ui.army.recruit"), tr("ui.army.recruit.reason"),
               tr("ui.action.cancel"), tr("ui.confirm.disband.title"), tr("ui.confirm.disband.body", {{"name", m.army_name}, {"men", m.men}}),
               tr("ui.hud.speed", {{"n", "1"}}), tr("ui.hud.speed", {{"n", "2"}}), tr("ui.hud.speed", {{"n", "3"}}), tr("ui.hud.speed", {{"n", "4"}}), tr("ui.hud.speed", {{"n", "5"}})};
    }

    // No container queries in RCSS: the tabs that fit are found by laying them all out once and measuring them.
    void layout_tabs() {
        relayout_tabs_ = false;
        inline_count_ = 5;
        model_.DirtyVariable("inline_count");
        context_->Update();
        Rml::Element* bar = doc_->GetElementById("tabbar");
        if (!bar) return;
        const float avail = bar->GetBox().GetSize(Rml::BoxArea::Content).x;
        std::vector<float> w;
        for (int i = 0; i < 5; ++i)
            if (Rml::Element* e = doc_->GetElementById("tab-" + std::to_string(i))) w.push_back(e->GetBox().GetSize(Rml::BoxArea::Border).x);
        float total = 0;
        for (float x : w) total += x;
        if (std::getenv("UI22_DEBUG")) { std::fprintf(stderr, "rmlui tabs: avail %.1f total %.1f:", avail, total); for (float v : w) std::fprintf(stderr, " %.1f", v); std::fprintf(stderr, "\n"); }
        if (total > avail) {
            const float more = 90.0f * shell_->scale();  // the "more" button: its own width is known only once it is shown
            float used = 0;
            int n = 0;
            while (n < static_cast<int>(w.size()) && used + w[static_cast<std::size_t>(n)] <= avail - more) used += w[static_cast<std::size_t>(n++)];
            inline_count_ = n;
        }
        model_.DirtyVariable("inline_count");
        context_->Update();
    }

    void tooltip_frame() {
        Rml::Element* tip = doc_->GetElementById("tip");
        Rml::Element* over = context_->GetHoverElement();
        Rml::Element* owner = nullptr;
        for (Rml::Element* p = over; p; p = p->GetParentNode())
            if (!p->GetAttribute<Rml::String>("data-tip", "").empty()) { owner = p; break; }
        const double now = shell_->seconds();
        if (owner != tip_owner_) { tip_owner_ = owner; tip_since_ = now; }
        const bool show = owner && now - tip_since_ >= 0.35;
        if (!show) {
            if (!tip_text_.empty()) { tip->SetProperty("display", "none"); context_->Update(); }
            tip_text_.clear();
            return;
        }
        const std::string text = owner->GetAttribute<Rml::String>("data-tip", "");
        if (text != tip_text_) {
            std::string esc;
            for (char ch : text) esc += ch == '<' ? "&lt;" : ch == '>' ? "&gt;" : ch == '&' ? "&amp;" : std::string(1, ch);
            tip->SetInnerRML(esc);
            tip_text_ = text;
        }
        // Placed by the cursor, then kept inside the window once its size is known.
        const float s = shell_->scale();
        float x = mx_ + 14 * s, y = my_ + 20 * s;
        tip->SetProperty("display", "block");
        tip->SetProperty("left", std::to_string(static_cast<int>(x)) + "px");
        tip->SetProperty("top", std::to_string(static_cast<int>(y)) + "px");
        context_->Update();
        const Rml::Vector2f size = tip->GetBox().GetSize(Rml::BoxArea::Border);
        if (x + size.x > static_cast<float>(shell_->width())) x = std::max(0.0f, mx_ - size.x - 8 * s);
        if (y + size.y > static_cast<float>(shell_->height())) y = std::max(0.0f, my_ - size.y - 8 * s);
        tip->SetProperty("left", std::to_string(static_cast<int>(x)) + "px");
        tip->SetProperty("top", std::to_string(static_cast<int>(y)) + "px");
        context_->Update();
        tip_rect_ = Rect{x, y, size.x, size.y};
    }

    Shell* shell_ = nullptr;
    std::unique_ptr<SystemInterface_SDL> system_;
    std::unique_ptr<Gl3> renderer_;
    Rml::Context* context_ = nullptr;
    Rml::ElementDocument* doc_ = nullptr;
    Rml::ElementDocument* modal_ = nullptr;
    Rml::DataModelHandle model_;
    T t_;
    std::vector<RowV> rows_;
    int inline_count_ = 5;
    bool menu_open_ = false, plex_ = false, dirty_ = true, relayout_tabs_ = true, focus_cancel_ = false;
    std::tuple<bool, int, int, bool, std::string, std::size_t, bool, int> stamp_{};
    float mx_ = -1, my_ = -1;
    Rml::Element* tip_owner_ = nullptr;
    Rml::Element* modal_focus_ = nullptr;
    double tip_since_ = 0;
    std::string tip_text_;
    Rect tip_rect_;
};

}  // namespace ui22::rml

int main(int argc, char** argv) {
    ui22::Shell shell(ui22::parse_options(argc, argv));
    ui22::rml::RmlBackend backend;
    return shell.run(backend);
}
