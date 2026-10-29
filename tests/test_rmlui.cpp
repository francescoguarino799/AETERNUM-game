// RmlUi prototype (docs/rmlui-evaluation.md): the manager with the real
// document, style sheet and fonts of assets/, without a window. A counting
// render interface stands for OpenGL (what RmlUi creates it must release) and a
// system interface records every message RmlUi logs: an error or warning in the
// RML or RCSS fails the test. The values come from the real 1444 campaign.

#include <gtest/gtest.h>

#include <RmlUi/Core.h>

#include <algorithm>

#include "sim/clock.hpp"
#include "sim/economy.hpp"
#include "sim/military.hpp"
#include "test_support.hpp"
#include "ui_rml/hud_view.hpp"
#include "ui_rml/rml_ui.hpp"
#include "world/campaign.hpp"

using namespace aeternum;

namespace {

class CountingRenderer final : public Rml::RenderInterface {
public:
    Rml::CompiledGeometryHandle CompileGeometry(Rml::Span<const Rml::Vertex>, Rml::Span<const int>) override {
        ++geometry_live;
        return ++next;
    }
    void RenderGeometry(Rml::CompiledGeometryHandle, Rml::Vector2f, Rml::TextureHandle) override { ++draws; }
    void ReleaseGeometry(Rml::CompiledGeometryHandle) override { --geometry_live; }
    Rml::TextureHandle LoadTexture(Rml::Vector2i& dimensions, const Rml::String& source) override {
        loaded.push_back(source);
        dimensions = {8, 8};
        ++textures_live;
        return ++next;
    }
    Rml::TextureHandle GenerateTexture(Rml::Span<const Rml::byte>, Rml::Vector2i) override {
        ++textures_live;
        return ++next;
    }
    void ReleaseTexture(Rml::TextureHandle) override { --textures_live; }
    void EnableScissorRegion(bool) override {}
    void SetScissorRegion(Rml::Rectanglei) override {}

    int geometry_live = 0, textures_live = 0, draws = 0;
    std::vector<std::string> loaded;
    std::uintptr_t next = 0;
};

class RecordingSystem final : public Rml::SystemInterface {
public:
    double GetElapsedTime() override { return time; }
    bool LogMessage(Rml::Log::Type type, const Rml::String& message) override {
        if (type == Rml::Log::LT_ERROR || type == Rml::Log::LT_ASSERT || type == Rml::Log::LT_WARNING) problems.push_back(message);
        return true;
    }
    double time = 0;
    std::vector<std::string> problems;
};

ui_rml::RmlUiConfig config(int w = 1600, int h = 900) {
    ui_rml::RmlUiConfig c;
    c.document = test::source_dir() / "assets/ui/rml/prototype.rml";
    c.fonts = {test::source_dir() / "assets/fonts/IMFeENrm28P.ttf", test::source_dir() / "assets/fonts/IMFeENsc28P.ttf"};
    c.width = w;
    c.height = h;
    return c;
}

// The 1444 campaign with the economy and the armies, as the game installs them.
struct Campaign {
    sim::EconomyRules er;
    sim::MilitaryRules mr;
    std::optional<sim::Simulation> sim;
    sim::SimulationClock clock;
    Campaign() {
        geo::IssueLog log;
        er = *sim::load_economy_rules(test::source_dir() / "data/rules/economy.json", log);
        mr = *sim::load_military_rules(test::source_dir() / "data/rules/military.json", log, &er);
        auto c = world::load_campaign(test::source_dir() / "data/campaigns/world_1444/campaign.json", log);
        sim::Setup setup;
        setup.scenario = "world_1444";
        setup.player = "VEN";
        sim.emplace(std::move(*c), setup);
        sim::install_core_rules(*sim);
        sim::install_economy(*sim, er, nullptr);
    }
    [[nodiscard]] ui_rml::HudView view(const std::string& selected = "") const {
        ui_rml::HudSources in;
        in.state = &sim->state();
        in.economy = &er;
        in.military = &mr;
        in.clock = &clock;
        in.selected = selected;
        return ui_rml::make_hud_view(in);
    }
};

Rml::Vector2f centre(Rml::Element* e) {
    const Rml::Vector2f at = e->GetAbsoluteOffset(Rml::BoxArea::Border);
    const Rml::Vector2f size = e->GetBox().GetSize(Rml::BoxArea::Border);
    return at + size * 0.5f;
}

// A click as the game sends it: move, press, release. Returns whether the UI used the press.
bool click(ui_rml::RmlUiManager& m, Rml::Element* e) {
    const Rml::Vector2f p = centre(e);
    m.mouse_move(static_cast<int>(p.x), static_cast<int>(p.y), 0);
    const bool used = m.mouse_down(0, 0);
    m.mouse_up(0, 0);
    m.update();
    return used;
}

std::string text_of(Rml::Element* e) { return e ? e->GetInnerRML() : std::string{}; }

struct Fixture {
    CountingRenderer render;
    RecordingSystem system;
    ui_rml::RmlUiManager ui;
    Campaign game;
    std::vector<std::string> actions;
    explicit Fixture(int w = 1600, int h = 900) {
        const std::string error = ui.init(render, system, config(w, h));
        EXPECT_TRUE(error.empty()) << error;
        // As in the game (Application::rml_action): requests go through the clock.
        ui.set_action_handler([this](const std::string& a) {
            actions.push_back(a);
            if (a == "pause") game.clock.toggle_pause();
            if (a.rfind("speed:", 0) == 0) game.clock.set_speed(std::stoi(a.substr(6)));
        });
        ui.set_view(game.view());
        ui.update();
    }
    Rml::Element* id(const std::string& name) const { return ui.document()->GetElementById(name); }
};

}  // namespace

TEST(RmlUi, DocumentStyleAndFontsLoadWithoutAnyError) {
    Fixture f;
    ASSERT_TRUE(f.ui.running());
    ASSERT_NE(f.ui.document(), nullptr);
    EXPECT_EQ(f.ui.document()->GetTitle(), "AETERNUM: prototipo RmlUi");
    EXPECT_TRUE(f.system.problems.empty()) << f.system.problems.front();
    // The style sheet is applied: the bar stands inside the 7 dp frame, 40 dp high.
    Rml::Element* bar = f.id("bar");
    ASSERT_NE(bar, nullptr);
    EXPECT_FLOAT_EQ(bar->GetBox().GetSize(Rml::BoxArea::Border).y, 40.0f);
    EXPECT_FLOAT_EQ(bar->GetAbsoluteOffset(Rml::BoxArea::Border).x, 7.0f);
    f.ui.render();
    EXPECT_GT(f.render.draws, 0) << "the document produces geometry";
}

TEST(RmlUi, ShutdownReleasesEveryTextureAndGeometryAndCanStartAgain) {
    CountingRenderer render;
    RecordingSystem system;
    for (int round = 0; round < 2; ++round) {
        ui_rml::RmlUiManager ui;
        ASSERT_EQ(ui.init(render, system, config()), "");
        Campaign game;
        ui.set_view(game.view());
        ui.update();
        ui.render();
        EXPECT_GT(render.geometry_live, 0);
        EXPECT_GT(render.textures_live, 0) << "font glyphs";
        ui.shutdown();
        EXPECT_FALSE(ui.running());
        EXPECT_EQ(render.geometry_live, 0) << "round " << round;
        EXPECT_EQ(render.textures_live, 0) << "round " << round;
    }
    // A missing document is an error, not a crash, and leaves nothing behind.
    ui_rml::RmlUiManager bad;
    ui_rml::RmlUiConfig c = config();
    c.document = test::source_dir() / "assets/ui/rml/missing.rml";
    EXPECT_NE(bad.init(render, system, c), "");
    EXPECT_FALSE(bad.running());
    EXPECT_EQ(render.textures_live, 0);
}

TEST(RmlUi, TheBarShowsTheRealDateAndTreasuryAndFollowsTheSimulation) {
    Fixture f;
    const sim::CountryEconomy& ven = f.game.sim->state().countries.at("VEN");
    EXPECT_EQ(text_of(f.ui.document()->QuerySelector(".date")), "1 gennaio 1444");
    const std::string before = sim::format_money(ven.treasury);
    EXPECT_NE(text_of(f.ui.document()->QuerySelector(".res .res-value")).find(before), std::string::npos);
    // Economy: a month closes, the treasury changes; the next view shows it.
    f.game.sim->advance(31);
    ASSERT_TRUE(f.ui.set_view(f.game.view())) << "the view changed";
    f.ui.update();
    EXPECT_EQ(text_of(f.ui.document()->QuerySelector(".date")), "1 febbraio 1444");
    const std::string after = sim::format_money(f.game.sim->state().countries.at("VEN").treasury);
    EXPECT_NE(after, before);
    EXPECT_NE(text_of(f.ui.document()->QuerySelector(".res .res-value")).find(after), std::string::npos);
    EXPECT_FALSE(f.ui.set_view(f.game.view())) << "same state, nothing to redraw";
}

TEST(RmlUi, TheViewComesFromTheModelAndSaysWhatIsMissing) {
    const Campaign game;
    const ui_rml::HudView v = game.view();
    EXPECT_EQ(v.tag, "VEN");
    EXPECT_TRUE(v.played);
    EXPECT_EQ(v.state_name, game.sim->state().campaign.nation("VEN")->name);
    EXPECT_EQ(v.capital, game.sim->state().campaign.nation("VEN")->capital_name);
    EXPECT_EQ(v.provinces, std::to_string(sim::provinces_held(game.sim->state(), "VEN")));
    const sim::Ledger l = sim::forecast(game.sim->state(), game.er, "VEN");
    EXPECT_EQ(v.income, sim::format_money(l.income()));
    EXPECT_EQ(v.regiments, "0 / " + std::to_string(sim::regiment_limit(game.sim->state(), game.er, "VEN")));
    ASSERT_NE(v.tip("manpower"), nullptr);
    EXPECT_NE(v.tip("manpower")->title.find("non implementato"), std::string::npos) << "no population data: said, not invented";
    ASSERT_NE(v.tip("diplomacy"), nullptr);
    EXPECT_NE(v.tip("diplomacy")->title.find("non implementata"), std::string::npos);
    EXPECT_EQ(v.speed_levels.size(), static_cast<std::size_t>(game.clock.speed_count()));
    // Selecting another state shows that state; the bar says it is not the one played.
    const ui_rml::HudView milan = game.view("MIL");
    EXPECT_EQ(milan.tag, "MIL");
    EXPECT_FALSE(milan.played);
    EXPECT_EQ(milan.state_name, game.sim->state().campaign.nation("MIL")->name);
}

TEST(RmlUi, ThePanelFollowsTheSelectedStateAndItsTabs) {
    Fixture f;
    f.ui.set_panel_open(false);
    f.ui.update();
    ASSERT_NE(f.id("panel"), nullptr);
    EXPECT_FALSE(f.id("panel")->IsVisible()) << "data-if hides the closed panel";
    f.ui.set_view(f.game.view("MIL"));
    f.ui.set_panel_open(true);
    f.ui.update();
    ASSERT_NE(f.id("panel"), nullptr);
    EXPECT_EQ(text_of(f.ui.document()->QuerySelector(".panel-name")), f.game.sim->state().campaign.nation("MIL")->name);
    EXPECT_EQ(f.ui.tab(), "economy");
    EXPECT_TRUE(click(f.ui, f.id("tab-army")));
    EXPECT_EQ(f.ui.tab(), "army");
    EXPECT_NE(text_of(f.ui.document()->QuerySelector(".tab-body .row span + span")), "") << "the army tab shows the regiments";
    // The close button asks the game to close the selection.
    EXPECT_TRUE(click(f.ui, f.id("close")));
    EXPECT_EQ(f.actions.back(), "close");
}

TEST(RmlUi, PauseAndSpeedButtonsGoThroughTheClockOfTheCampaign) {
    Fixture f;
    ASSERT_TRUE(f.game.clock.paused());
    EXPECT_TRUE(click(f.ui, f.id("pause"))) << "the press belongs to the UI, not to the map";
    EXPECT_FALSE(f.game.clock.paused());
    EXPECT_EQ(f.actions, std::vector<std::string>{"pause"});
    f.ui.set_view(f.game.view());
    f.ui.update();
    EXPECT_EQ(text_of(f.ui.document()->QuerySelector(".pause-label")), "Pausa");
    ASSERT_NE(f.id("speed3"), nullptr);
    EXPECT_TRUE(click(f.ui, f.id("speed3")));
    EXPECT_EQ(f.game.clock.speed(), 3);
    f.ui.set_view(f.game.view());
    f.ui.update();
    Rml::ElementList lit;
    f.ui.document()->QuerySelectorAll(lit, ".speed.active");
    EXPECT_EQ(lit.size(), 3u) << "three notches lit";
    EXPECT_TRUE(click(f.ui, f.id("pause")));
    EXPECT_TRUE(f.game.clock.paused());
}

TEST(RmlUi, OnlyThePanelsTakeTheMouseTheMapKeepsTheRest) {
    Fixture f;
    f.ui.set_panel_open(false);
    f.ui.update();
    // Middle of the window: the map. Nothing is used: press, wheel and release reach the map.
    f.ui.mouse_move(800, 500, 0);
    EXPECT_FALSE(f.ui.over_ui());
    EXPECT_FALSE(f.ui.mouse_down(0, 0));
    EXPECT_FALSE(f.ui.mouse_up(0, 0));
    EXPECT_FALSE(f.ui.mouse_wheel(1.0f, 0));
    EXPECT_TRUE(f.actions.empty());
    // Over the bar: the UI.
    f.ui.mouse_move(800, 20, 0);
    EXPECT_TRUE(f.ui.over_ui());
    EXPECT_TRUE(f.ui.mouse_down(0, 0));
    f.ui.mouse_up(0, 0);
    // Over the open panel the wheel is the panel's (it would scroll), not a zoom.
    f.ui.set_panel_open(true);
    f.ui.update();
    const Rml::Vector2f p = centre(f.id("panel"));
    f.ui.mouse_move(static_cast<int>(p.x), static_cast<int>(p.y), 0);
    EXPECT_TRUE(f.ui.over_ui());
    EXPECT_TRUE(f.ui.mouse_wheel(1.0f, 0));
    // Keys: no element of the prototype takes the focus, so they stay with the map.
    EXPECT_TRUE(f.ui.context()->ProcessKeyDown(Rml::Input::KI_SPACE, 0));
}

TEST(RmlUi, TooltipsExplainWithRealNumbersAndGoAway) {
    Fixture f;
    Rml::Element* treasury = f.ui.document()->QuerySelector(".res");
    ASSERT_NE(treasury, nullptr);
    const Rml::Vector2f p = centre(treasury);
    f.ui.mouse_move(static_cast<int>(p.x), static_cast<int>(p.y), 0);
    f.ui.update();
    const std::string money = sim::format_money(f.game.sim->state().countries.at("VEN").treasury);
    EXPECT_NE(f.ui.tooltip_text().find(money), std::string::npos) << f.ui.tooltip_text();
    ASSERT_NE(f.id("tooltip"), nullptr);
    EXPECT_TRUE(f.id("tooltip")->IsVisible());
    f.ui.mouse_move(800, 500, 0);  // over the map
    f.ui.update();
    EXPECT_EQ(f.ui.tooltip_text(), "");
    EXPECT_FALSE(f.id("tooltip")->IsVisible());
    // The pause button tells what a click does at the current speed.
    const Rml::Vector2f q = centre(f.id("pause"));
    f.ui.mouse_move(static_cast<int>(q.x), static_cast<int>(q.y), 0);
    EXPECT_NE(f.ui.tooltip_text().find("giorni al secondo"), std::string::npos) << f.ui.tooltip_text();
}

TEST(RmlUi, LayoutFollowsTheWindowSizeAndPixelScale) {
    for (const auto [w, h] : {std::pair{1366, 768}, std::pair{1600, 900}, std::pair{1920, 1080}}) {
        Fixture f(w, h);
        Rml::Element* bar = f.id("bar");
        EXPECT_FLOAT_EQ(bar->GetBox().GetSize(Rml::BoxArea::Border).x, static_cast<float>(w - 14)) << w;
        // Every element of the bar and of the panel stays inside the window.
        for (const char* selector : {"#bar .bar-time", "#bar .bar-resources", "#panel"}) {
            Rml::Element* e = f.ui.document()->QuerySelector(selector);
            ASSERT_NE(e, nullptr) << selector;
            const Rml::Vector2f at = e->GetAbsoluteOffset(Rml::BoxArea::Border), size = e->GetBox().GetSize(Rml::BoxArea::Border);
            EXPECT_GE(at.x, 0.0f) << selector << " at " << w;
            EXPECT_LE(at.x + size.x, static_cast<float>(w)) << selector << " at " << w;
            EXPECT_LE(at.y + size.y, static_cast<float>(h)) << selector << " at " << w;
        }
        EXPECT_FLOAT_EQ(f.id("panel")->GetBox().GetSize(Rml::BoxArea::Border).x, w < 1500 ? 382.0f : 422.0f) << "narrower panel at 1366";
        EXPECT_TRUE(f.system.problems.empty());
    }
    // A resize and a pixel scale of 1.5 (a high-density screen): sizes in dp scale.
    Fixture f;
    f.ui.resize(2400, 1350, 1.5f);
    f.ui.update();
    EXPECT_FLOAT_EQ(f.id("bar")->GetBox().GetSize(Rml::BoxArea::Border).y, 60.0f);
    EXPECT_FLOAT_EQ(f.id("bar")->GetBox().GetSize(Rml::BoxArea::Border).x, 2400.0f - 21.0f);
}

TEST(RmlUi, TheEmblemOfTheStateIsAnImageOfTheRepository) {
    Fixture f;
    ui_rml::HudView v = f.game.view();
    v.emblem = (test::source_dir() / "assets/heraldry/README.md").generic_string();  // any path: the counting renderer does not decode
    f.ui.set_view(v);
    f.ui.update();
    f.ui.render();
    EXPECT_TRUE(std::any_of(f.render.loaded.begin(), f.render.loaded.end(), [&](const std::string& s) { return s == v.emblem; }));
    v.emblem.clear();
    f.ui.set_view(v);
    f.ui.update();
    EXPECT_NE(f.ui.document()->QuerySelector(".bar-emblem.placeholder"), nullptr) << "no symbol: the placeholder, no invented emblem";
}
