// GUI phase 2.13: what the interface shows of the saves and the scenarios (game/save_catalog, game/main_menu), the text
// field the Save page types into (ui::text_field) and the pages of the shell. No OpenGL: real fonts for the metrics.

#include <gtest/gtest.h>

#include <filesystem>
#include <functional>
#include <memory>

#include "app/shell.hpp"
#include "game/main_menu.hpp"
#include "game/save_catalog.hpp"
#include "test_support.hpp"
#include "ui/components.hpp"
#include "ui/shortcuts.hpp"

using namespace aeternum;
namespace fs = std::filesystem;

namespace {

sim::SaveInfo save(const std::string& file, const std::string& saved_at, const std::string& kind = "manual", bool loadable = true,
                   const std::string& player_name = "Repubblica di Venezia", const std::string& scenario = "world_1444") {
    sim::SaveInfo s;
    s.path = fs::path("saves") / fs::path(std::u8string(reinterpret_cast<const char8_t*>(file.data()), file.size()));  // UTF-8, as the game builds it
    s.loadable = loadable;
    s.meta.saved_at = saved_at;
    s.meta.kind = kind;
    s.meta.player_name = player_name;
    s.meta.scenario = scenario;
    if (!loadable) {
        s.kind = sim::SaveProblem::Damaged;
        s.problem = sim::describe_problem(s.kind);
    }
    return s;
}

}  // namespace

// --- names -------------------------------------------------------------------------------------------------------

TEST(SaveCatalog, NamesThatAreFilesEverywhere) {
    for (const char* ok : {"Venezia 1444", "Città d'Oro — seconda prova", "Ἀθῆναι", "日本 1444", "  spazi intorno  ", "a.b"}) {
        const game::NameCheck c = game::check_save_name(ok);
        EXPECT_TRUE(c.ok) << ok << ": " << c.reason;
    }
    EXPECT_EQ(game::check_save_name("  spazi intorno  ").name, "spazi intorno");
    struct Bad {
        const char* text;
        const char* why;
    };
    for (const Bad b : {Bad{"", "vuoto"}, Bad{"   ", "vuoto"}, Bad{"../fuori", "separano"}, Bad{"a/b", "separano"}, Bad{"a\\b", "separano"},
                        Bad{"due:punti", "«:»"}, Bad{"chi?", "«?»"}, Bad{"a*b", "«*»"}, Bad{"<x>", "«<»"}, Bad{"a|b", "«|»"}, Bad{"\"q\"", "«\"»"},
                        Bad{".nascosto", "cominciare"}, Bad{"fine.", "finire"}, Bad{"CON", "riservato dal sistema"}, Bad{"com1.txt", "riservato dal sistema"},
                        Bad{"Lpt9", "riservato dal sistema"}, Bad{"autosave-2", "riservato ai salvataggi"}, Bad{"QuickSave", "riservato ai salvataggi"},
                        Bad{"tab\there", "controllo"}, Bad{"\xC3\x28", "non validi"}}) {
        const game::NameCheck c = game::check_save_name(b.text);
        EXPECT_FALSE(c.ok) << b.text;
        EXPECT_NE(c.reason.find(b.why), std::string::npos) << b.text << ": " << c.reason;
    }
    // Characters, not bytes: 60 accented letters are allowed, 61 are not.
    std::string sixty;
    for (int i = 0; i < 60; ++i) sixty += "à";
    EXPECT_TRUE(game::check_save_name(sixty).ok);
    EXPECT_FALSE(game::check_save_name(sixty + "à").ok);
}

TEST(SaveCatalog, UnicodeNamesBecomeTheSameFileName) {
    const fs::path p = game::save_path("saves", "Città d'Oro");
    EXPECT_EQ(game::utf8_path(p.filename()), "Città d'Oro.json");
    const std::vector<sim::SaveInfo> saves = {save("Roma.json", "2026-01-01T10:00:00Z")};
    EXPECT_TRUE(game::find_save_named(saves, "roma").has_value()) << "the file systems of Windows do not tell Roma from roma";
    EXPECT_FALSE(game::find_save_named(saves, "Romagna").has_value());
    EXPECT_TRUE(game::check_save_name(game::suggest_save_name("Repubblica di Venezia", "1446-03-01")).ok);
    EXPECT_EQ(game::suggest_save_name("Repubblica di Venezia", "1446-03-01"), "Repubblica di Venezia 1446-03-01");
    EXPECT_TRUE(game::check_save_name(game::suggest_save_name("Regno di A/B: \"x\"", "1446-03-01")).ok) << "never a refused suggestion";
}

// --- the list ----------------------------------------------------------------------------------------------------

TEST(SaveCatalog, FilterSortAndSearchNeverHideAProblem) {
    std::vector<sim::SaveInfo> saves = {
        save("a.json", "2026-05-01T10:00:00Z", "manual", true, "Regno di Francia", "world_1444"),
        save("autosave-1.json", "2026-05-03T10:00:00Z", "auto", true, "Repubblica di Venezia", "world_1444"),
        save("broken.json", "2026-05-09T10:00:00Z", "manual", false),
        save("b.json", "2026-05-02T10:00:00Z", "quick", true, "Ducato di Milano", "demo_1444"),
    };
    saves[0].meta.name = "Prova Città";
    game::SaveQuery q;
    auto rows = game::arrange_saves(saves, q);
    ASSERT_EQ(rows.size(), 4u);
    EXPECT_EQ(rows[0], 1u) << "newest first";
    EXPECT_EQ(rows[1], 3u);
    EXPECT_EQ(rows[2], 0u);
    EXPECT_EQ(rows[3], 2u) << "the file that cannot be loaded after the others, never hidden";
    q.filter = game::SaveFilter::Automatic;
    rows = game::arrange_saves(saves, q);
    ASSERT_EQ(rows.size(), 2u);
    EXPECT_EQ(rows[0], 1u);
    EXPECT_EQ(rows[1], 2u) << "a problem is shown whatever the filter";
    q.filter = game::SaveFilter::Manual;
    rows = game::arrange_saves(saves, q);
    EXPECT_EQ(rows.size(), 3u) << "manual, quick and the problem";
    q = {};
    q.sort = game::SaveSort::Scenario;
    rows = game::arrange_saves(saves, q);
    EXPECT_EQ(rows[0], 3u) << "demo before world";
    q.sort = game::SaveSort::Nation;
    rows = game::arrange_saves(saves, q);
    EXPECT_EQ(rows[0], 3u) << "Ducato di Milano, then Regno di Francia";
    EXPECT_EQ(rows[1], 0u);
    q = {};
    q.text = "citta";
    rows = game::arrange_saves(saves, q);
    ASSERT_EQ(rows.size(), 1u) << "accents and case ignored";
    EXPECT_EQ(rows[0], 0u);
}

TEST(SaveCatalog, ContinueNeverPicksADamagedFile) {
    std::vector<sim::SaveInfo> saves = {save("old.json", "2026-01-01T10:00:00Z"), save("newest_but_broken.json", "2026-09-01T10:00:00Z", "manual", false),
                                        save("auto.json", "2026-03-01T10:00:00Z", "auto")};
    const auto i = game::continue_save(saves);
    ASSERT_TRUE(i.has_value());
    EXPECT_EQ(*i, 2u) << "the newest that loads";
    EXPECT_FALSE(game::continue_save({save("x.json", "2026-01-01T10:00:00Z", "manual", false)}).has_value()) << "no valid save: Continua is off";
    EXPECT_FALSE(game::continue_save({}).has_value());
}

TEST(SaveCatalog, AutosaveRotatesAndNeverOverwritesADamagedSlot) {
    EXPECT_EQ(game::autosave_file({}), "autosave-1.json");
    std::vector<sim::SaveInfo> saves = {save("autosave-1.json", "2026-01-03T10:00:00Z", "auto")};
    EXPECT_EQ(game::autosave_file(saves), "autosave-2.json") << "a free slot first";
    saves.push_back(save("autosave-2.json", "2026-01-01T10:00:00Z", "auto"));
    saves.push_back(save("autosave-3.json", "2026-01-02T10:00:00Z", "auto"));
    EXPECT_EQ(game::autosave_file(saves), "autosave-2.json") << "then the oldest";
    saves[1].loadable = false;
    EXPECT_EQ(game::autosave_file(saves), "autosave-3.json") << "a damaged slot is kept";
    saves[0].loadable = false;
    saves[2].loadable = false;
    EXPECT_EQ(game::autosave_file(saves), "") << "nothing to overwrite: the automatic save is skipped";
    saves.push_back(save("autosave.json", "2025-01-01T10:00:00Z", "auto"));  // the single file of the versions before 2.13
    EXPECT_EQ(game::autosave_file(saves), "") << "the old autosave.json is never a slot";
}

TEST(SaveCatalog, WordsOfTheRows) {
    EXPECT_EQ(game::format_play_time(-1), "");
    EXPECT_EQ(game::format_play_time(30), "meno di un minuto");
    EXPECT_EQ(game::format_play_time(45 * 60), "45 min");
    EXPECT_EQ(game::format_play_time(3 * 3600 + 5 * 60), "3 h 05 min");
    const std::string local = game::local_time_label("2026-11-30T14:13:34Z");
    EXPECT_EQ(local.size(), 16u) << local;
    EXPECT_EQ(local.substr(2, 1), "/");
    EXPECT_EQ(game::local_time_label("non una data"), "non una data");
    sim::SaveInfo s = save("autosave-1.json", "2026-01-01T10:00:00Z", "auto");
    EXPECT_EQ(game::save_title(s), "Salvataggio automatico");
    s.meta.name = "Prima di Varna";
    EXPECT_EQ(game::save_title(s), "Prima di Varna");
    EXPECT_EQ(game::save_title(save("Città.json", "x", "manual", false)), "Città");
    EXPECT_STREQ(game::save_kind_label(game::SaveKind::Auto), "automatico");
}

// --- scenarios ---------------------------------------------------------------------------------------------------

TEST(SaveCatalog, ScenariosCarryOnlyWhatTheirFilesSay) {
    geo::IssueLog log;
    const auto list = game::list_scenarios(test::source_dir(), log);
    ASSERT_GE(list.size(), 2u);
    const game::ScenarioInfo* world = nullptr;
    const game::ScenarioInfo* demo = nullptr;
    for (const auto& s : list) {
        if (s.id == "world_1444") world = &s;
        if (s.id == "demo_1444") demo = &s;
    }
    ASSERT_TRUE(world && demo);
    EXPECT_EQ(list.front().id, "world_1444") << "the whole world first";
    for (const auto* s : {world, demo}) {
        EXPECT_TRUE(s->available) << s->id;
        EXPECT_EQ(s->start_date, "1444-01-01");
        EXPECT_EQ(s->end_date, "1821-12-31") << "the rule of the calendar (data/rules/time.json)";
        EXPECT_EQ(s->data_version.size(), 12u);
        EXPECT_GT(s->provinces, 0u);
        EXPECT_LE(s->playable, s->nations);
    }
    EXPECT_EQ(world->nations, 300u);
    EXPECT_EQ(world->source_dataset, "data/history/1444");
    EXPECT_EQ(world->regions.size(), 7u) << "seven macro-regions in the census";
    EXPECT_EQ(demo->regions.size(), 0u) << "the demo's nations have no region: none is invented";
    EXPECT_EQ(game::scenario_region_label(*demo), "non indicata nei dati");
    EXPECT_EQ(game::scenario_status_label("draft"), "bozza");
    EXPECT_EQ(game::scenario_status_label("demo"), "dimostrativo");
}

// --- the shell's pages -------------------------------------------------------------------------------------------

TEST(SaveCatalog, ShellPagesOfPhase213) {
    app::Shell s;
    EXPECT_TRUE(s.open(app::Page::Scenarios)) << "a page of the menu";
    EXPECT_EQ(s.describe(), "menu > scenari");
    EXPECT_FALSE(s.open(app::Page::Save)) << "no saving from the menu";
    s.back();
    s.start_game();
    EXPECT_FALSE(s.open(app::Page::Save)) << "only from the pause";
    EXPECT_TRUE(s.open(app::Page::QuickLoadConfirm)) << "F9 over the map";
    EXPECT_FALSE(s.simulation_runs()) << "the calendar stops while the question is open";
    s.back();
    EXPECT_TRUE(s.open(app::Page::Pause));
    EXPECT_FALSE(s.open(app::Page::QuickLoadConfirm)) << "not over the pause";
    EXPECT_TRUE(s.open(app::Page::Save));
    EXPECT_EQ(s.describe(), "partita > pausa > salva");
    s.back();
    EXPECT_TRUE(s.open(app::Page::Load)) << "loading from the pause";
    s.back();
    s.back();
    EXPECT_TRUE(s.simulation_runs());
}

// --- the text field ------------------------------------------------------------------------------------------------

namespace {
struct FieldBench {
    ui::Theme theme;
    ui::Fonts fonts;
    std::unique_ptr<ui::Context> ctx;
    ui::RecordingCanvas canvas;
    double t = 10.0;
    std::string value;
    ui::TextFieldResult last;
    bool enabled = true;
    FieldBench() {
        EXPECT_EQ(theme.load(test::source_dir() / "assets/ui/theme/tokens.json"), "");
        EXPECT_EQ(fonts.load(theme, test::source_dir()), "");
        ctx = std::make_unique<ui::Context>(theme, fonts, nullptr);
    }
    void frame() {
        ctx->begin_frame(1280, 720, 1.0f, t);
        ui::TextFieldOptions o;
        o.max_chars = 8;
        o.enabled = enabled;
        last = ui::text_field(*ctx, "f", ui::Rect{100, 100, 300, 38}, value, o);
        (void)ui::button(*ctx, "other", "Altro", ui::Rect{100, 200, 120, 38});
        canvas = ui::RecordingCanvas{};
        ctx->end_frame(canvas);
        t += 1.0 / 60.0;
    }
    bool click(float x, float y) {
        const bool a = ctx->handle(ui::Event{ui::Event::Type::MouseDown, x, y});
        const bool b = ctx->handle(ui::Event{ui::Event::Type::MouseUp, x, y});
        return a || b;
    }
    bool type(const std::string& s) {
        ui::Event e{ui::Event::Type::TextInput};
        e.text = s;
        return ctx->handle(e);
    }
    bool key(ui::Key k) {
        ui::Event e{ui::Event::Type::KeyDown};
        e.key = k;
        return ctx->handle(e);
    }
};
}  // namespace

TEST(SaveCatalog, TextFieldTypesDeletesSubmitsAndKeepsTheGamesKeys) {
    FieldBench b;
    b.frame();
    EXPECT_FALSE(b.ctx->text_input_active());
    EXPECT_FALSE(b.type("x")) << "no field has the focus: the text is not taken";
    EXPECT_TRUE(b.click(150, 119));
    b.frame();
    EXPECT_TRUE(b.ctx->text_input_active()) << "a click gives the field the focus";
    EXPECT_TRUE(b.type("Città"));
    b.frame();
    EXPECT_EQ(b.value, "Città");
    EXPECT_TRUE(b.last.changed);
    EXPECT_TRUE(b.key(ui::Key::None)) << "a letter's key is the field's, not a shortcut of the game";
    EXPECT_TRUE(b.key(ui::Key::Backspace));
    b.frame();
    EXPECT_EQ(b.value, "Citt") << "Backspace removes a whole character (à is two bytes)";
    EXPECT_TRUE(b.type("à d'Or\x01o"));
    b.frame();
    EXPECT_EQ(b.value, "Città d'") << "8 characters at most; control characters dropped";
    EXPECT_TRUE(b.key(ui::Key::Enter));
    b.frame();
    EXPECT_TRUE(b.last.submitted);
    // A click elsewhere: the field lets go of the keys.
    b.click(150, 219);
    b.frame();
    EXPECT_FALSE(b.ctx->text_input_active());
    EXPECT_FALSE(b.key(ui::Key::None));
    // Disabled: no focus from a click, no typing.
    b.enabled = false;
    b.frame();
    b.click(150, 119);
    b.frame();
    EXPECT_FALSE(b.ctx->text_input_active());
    EXPECT_FALSE(b.type("z"));
    b.frame();
    EXPECT_EQ(b.value, "Città d'");
}
