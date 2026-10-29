#include "ui_rml/rml_ui.hpp"

#include <RmlUi/Core.h>

#include <algorithm>

namespace aeternum::ui_rml {

namespace {
constexpr const char* kContextName = "aeternum";
}  // namespace

struct RmlUiManager::Model {
    Rml::DataModelHandle handle;
};

RmlUiManager::RmlUiManager() = default;

RmlUiManager::~RmlUiManager() { shutdown(); }

std::string RmlUiManager::init(Rml::RenderInterface& render, Rml::SystemInterface& system, const RmlUiConfig& config) {
    if (running()) return "RmlUi: already running";
    config_ = config;
    Rml::SetSystemInterface(&system);
    Rml::SetRenderInterface(&render);
    if (!Rml::Initialise()) return "RmlUi: Rml::Initialise failed";
    for (std::size_t i = 0; i < config.fonts.size(); ++i) {
        if (!Rml::LoadFontFace(config.fonts[i].generic_string(), i == 0)) {
            Rml::Shutdown();
            return "RmlUi: cannot load the font " + config.fonts[i].generic_string();
        }
    }
    context_ = Rml::CreateContext(kContextName, Rml::Vector2i(config.width, config.height), &render);
    if (context_ == nullptr) {
        Rml::Shutdown();
        return "RmlUi: cannot create the context";
    }
    context_->SetDensityIndependentPixelRatio(config.dp_ratio);
    if (!bind_model()) {
        shutdown();
        return "RmlUi: cannot create the data model";
    }
    if (std::string error = reload(); !error.empty()) {
        shutdown();
        return error;
    }
    return {};
}

void RmlUiManager::shutdown() {
    if (context_ == nullptr) return;
    model_.reset();
    document_ = nullptr;
    Rml::RemoveContext(kContextName);
    context_ = nullptr;
    Rml::Shutdown();  // releases fonts, textures and geometry through the render interface
}

std::string RmlUiManager::reload() {
    if (context_ == nullptr) return "RmlUi: not running";
    if (document_ != nullptr) {
        document_->Close();
        document_ = nullptr;
        context_->Update();  // a closed document is released at the next update
        Rml::Factory::ClearStyleSheetCache();
        Rml::Factory::ClearTemplateCache();
    }
    document_ = context_->LoadDocument(config_.document.generic_string());
    if (document_ == nullptr) return "RmlUi: cannot load " + config_.document.generic_string();
    document_->Show();
    return {};
}

bool RmlUiManager::bind_model() {
    Rml::DataModelConstructor c = context_->CreateDataModel("hud");
    if (!c) return false;
    if (auto line = c.RegisterStruct<HudLine>()) {
        line.RegisterMember("label", &HudLine::label);
        line.RegisterMember("value", &HudLine::value);
    }
    c.RegisterArray<std::vector<HudLine>>();
    c.RegisterArray<std::vector<std::string>>();
    c.RegisterArray<std::vector<int>>();

    c.Bind("played", &view_.played);
    c.Bind("state_name", &view_.state_name);
    c.Bind("government", &view_.government);
    c.Bind("status", &view_.status);
    c.Bind("capital", &view_.capital);
    c.Bind("ruler", &view_.ruler);
    c.Bind("provinces", &view_.provinces);
    c.Bind("emblem", &view_.emblem);
    c.Bind("date", &view_.date);
    c.Bind("paused", &view_.paused);
    c.Bind("speed", &view_.speed);
    c.Bind("speed_levels", &view_.speed_levels);
    c.Bind("pause_label", &view_.pause_label);
    c.Bind("has_economy", &view_.has_economy);
    c.Bind("treasury", &view_.treasury);
    c.Bind("balance", &view_.balance);
    c.Bind("balance_negative", &view_.balance_negative);
    c.Bind("income", &view_.income);
    c.Bind("expenses", &view_.expenses);
    c.Bind("debt", &view_.debt);
    c.Bind("stability", &view_.stability);
    c.Bind("development", &view_.development);
    c.Bind("income_lines", &view_.income_lines);
    c.Bind("expense_lines", &view_.expense_lines);
    c.Bind("regiments", &view_.regiments);
    c.Bind("armies", &view_.armies);
    c.Bind("training", &view_.training);
    c.Bind("upkeep", &view_.upkeep);
    c.Bind("commanders", &view_.commanders);
    c.Bind("wars", &view_.wars);
    c.Bind("panel_open", &panel_open_);
    c.Bind("tab", &tab_);
    c.Bind("tip_title", &tip_title_);
    c.Bind("tip_text", &tip_text_);
    c.Bind("tip_x", &tip_x_);
    c.Bind("tip_y", &tip_y_);

    // Buttons: the request goes to the game, which decides through its own rules.
    c.BindEventCallback("act", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& args) {
        if (!args.empty() && on_action_) on_action_(args[0].Get<Rml::String>());
    });
    c.BindEventCallback("set_speed", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& args) {
        if (!args.empty() && on_action_) on_action_("speed:" + std::to_string(args[0].Get<int>()));
    });
    // Tooltips: the key of the element under the cursor, "" when it leaves.
    c.BindEventCallback("tip", [this](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList& args) {
        show_tip(args.empty() ? std::string{} : args[0].Get<Rml::String>(), event.GetParameter<float>("mouse_x", 0.0f),
                 event.GetParameter<float>("mouse_y", 0.0f));
    });
    model_ = std::make_unique<Model>();
    model_->handle = c.GetModelHandle();
    return true;
}

void RmlUiManager::show_tip(const std::string& key, float x, float y) {
    const HudTip* tip = key.empty() ? nullptr : view_.tip(key);
    tip_key_ = tip ? key : std::string{};
    tip_title_ = tip ? tip->title : std::string{};
    tip_text_ = tip ? tip->text : std::string{};
    if (tip != nullptr && context_ != nullptr) {
        // Below and to the right of the cursor, kept inside the window.
        const float dp = context_->GetDensityIndependentPixelRatio();
        const Rml::Vector2i size = context_->GetDimensions();
        const float w = 330.0f * dp, h = 140.0f * dp;
        tip_x_ = std::clamp(x + 16.0f * dp, 4.0f, std::max(4.0f, static_cast<float>(size.x) - w));
        tip_y_ = y + 22.0f * dp + h > static_cast<float>(size.y) ? std::max(4.0f, y - h) : y + 22.0f * dp;
    }
    if (model_) {
        for (const char* name : {"tip_title", "tip_text", "tip_x", "tip_y"}) model_->handle.DirtyVariable(name);
    }
}

bool RmlUiManager::set_view(const HudView& view) {
    if (view == view_) return false;
    view_ = view;
    if (model_) model_->handle.DirtyAllVariables();
    // An open tooltip follows the numbers it explains.
    if (!tip_key_.empty()) {
        const HudTip* tip = view_.tip(tip_key_);
        tip_title_ = tip ? tip->title : std::string{};
        tip_text_ = tip ? tip->text : std::string{};
    }
    return true;
}

void RmlUiManager::set_panel_open(bool open) {
    if (open == panel_open_) return;
    panel_open_ = open;
    if (!open) show_tip({}, 0, 0);  // the element under the cursor may disappear with the panel
    if (model_) model_->handle.DirtyVariable("panel_open");
}

void RmlUiManager::resize(int width, int height, float dp_ratio) {
    config_.width = width;
    config_.height = height;
    config_.dp_ratio = dp_ratio;
    if (context_ == nullptr) return;
    context_->SetDimensions(Rml::Vector2i(width, height));
    context_->SetDensityIndependentPixelRatio(dp_ratio);
}

bool RmlUiManager::mouse_move(int x, int y, int modifiers) { return context_ != nullptr && !context_->ProcessMouseMove(x, y, modifiers); }
bool RmlUiManager::mouse_down(int button, int modifiers) { return context_ != nullptr && !context_->ProcessMouseButtonDown(button, modifiers); }
bool RmlUiManager::mouse_up(int button, int modifiers) { return context_ != nullptr && !context_->ProcessMouseButtonUp(button, modifiers); }
bool RmlUiManager::mouse_wheel(float delta_y, int modifiers) {
    if (context_ == nullptr) return false;
    // Over a panel the wheel belongs to the panel (it scrolls), even when there is nothing to scroll.
    const bool over = over_ui();
    const bool used = !context_->ProcessMouseWheel(Rml::Vector2f(0.0f, delta_y), modifiers);
    return used || over;
}

bool RmlUiManager::over_ui() const { return context_ != nullptr && context_->IsMouseInteracting(); }

void RmlUiManager::update() {
    if (context_ != nullptr) context_->Update();
}

void RmlUiManager::render() {
    if (context_ != nullptr) context_->Render();
}

}  // namespace aeternum::ui_rml
