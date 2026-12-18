#pragma once
// The game application: window, GL context, main loop, input and HUD.
// The province editor (editor_mode.cpp) is a mode of the same window.

#include <SDL3/SDL.h>

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "app/options.hpp"
#include "app/preferences.hpp"
#include "app/shell.hpp"
#include "editor/reference.hpp"
#include "editor/session.hpp"
#include "sim/clock.hpp"
#include "sim/engine.hpp"
#include "sim/currency.hpp"
#include "sim/goods.hpp"
#include "sim/merchants.hpp"
#include "sim/policy.hpp"
#include "sim/crises.hpp"
#include "sim/trade.hpp"
#include "game/diagnostics.hpp"
#include "game/economy_card.hpp"
#include "game/trade_policy_card.hpp"
#include "game/emblems.hpp"
#include "game/main_menu.hpp"
#include "app/audio_device.hpp"
#include "game/save_catalog.hpp"
#include "game/autosave.hpp"

#include <chrono>
#include <future>
#include "game/cartography.hpp"
#include "render/font.hpp"
#include "game/map_query.hpp"
#include "game/political_map.hpp"
#include "game/state_card.hpp"
#include "game/politics.hpp"
#include "game/state_labels.hpp"
#include "game/army_sprites.hpp"
#include "game/country_selection.hpp"
#include "game/campaign_identity.hpp"
#include "game/start_screen.hpp"
#include "game/hud.hpp"
#include "game/hud_chrome.hpp"
#include "game/messages.hpp"
#include "game/place_names.hpp"
#include "game/province_view.hpp"
#include "game/miniatures.hpp"
#include "game/war_scene.hpp"
#include "game/ruler_identity.hpp"
#include "game/thematic.hpp"
#include "geo/projection.hpp"
#include "heraldry/composition.hpp"
#include "heraldry/heraldry.hpp"
#include "sim/court_events.hpp"
#include "sim/diplomacy.hpp"
#include "sim/dynasty.hpp"
#include "sim/politics.hpp"
#include "sim/military.hpp"
#include "sim/save.hpp"
#include "sim/simulation.hpp"
#include "map/camera.hpp"
#include "render/map_renderer.hpp"
#include "render/gpu_timer.hpp"
#include "render/miniature_renderer.hpp"
#include "sources/model.hpp"
#include "world/campaign.hpp"
#include "world/environment.hpp"
#include "world/scenario.hpp"
#include "world/world_map.hpp"
#include "ui/context.hpp"
#include "ui/scale.hpp"
#include "ui/toast.hpp"

namespace aeternum::app {

struct RmlPrototype;  // rml_prototype.cpp
struct RmlPrototypeDeleter {
    void operator()(RmlPrototype* p) const;
};

class Application {
public:
    explicit Application(Options options);
    ~Application();
    Application(const Application&) = delete;
    Application& operator=(const Application&) = delete;

    // Returns the process exit code.
    int run();

private:
    bool init();
    bool load_data();
    // Natural Earth terrain images (docs/cartography.md); the map is drawn without them when missing.
    void load_terrain();
    void handle(const SDL_Event& event);
    void frame();
    void draw_hud();
    void select_at(geo::LonLat point);
    // Phase 2.6: a province chosen (on the map, or from the panel's neighbours): the province panel shows it; with
    // `centre` the view moves to it when it is not on screen.
    void select_province(std::uint32_t index, bool centre);
    // `keep_selection`: the panel gives way (to the journal, to the national panel below 1600 units) but the province stays
    // selected on the map, and a click on it opens the panel again.
    void close_province_panel(bool keep_selection = false);
    void apply_mode(render::MapMode mode);
    [[nodiscard]] geo::LonLat to_lonlat(float window_x, float window_y) const;
    [[nodiscard]] bool save_screenshot(const std::filesystem::path& path);
    void fail(const std::string& message);

    // --- province editor (editor_mode.cpp) ---------------------------------
    [[nodiscard]] bool editing() const { return editor_ != nullptr && !editor_->current_id().empty(); }
    bool start_editor(const std::string& province_id);
    void stop_editor(bool force);
    // Returns true when the event was used by the editor.
    bool editor_handle(const SDL_Event& event);
    void editor_draw_map();
    void editor_draw_hud(float scale, float pad, float top);
    void editor_save(const std::string& note);
    void editor_reload();
    bool reimport();
    void cycle_reference();
    void show_reference(const std::string& name);
    [[nodiscard]] const editor::ReferenceLayer* shown_reference() const;
    [[nodiscard]] const geo::MultiPolygon* land();
    [[nodiscard]] double pixel_tolerance(double pixels) const;  // degrees for N screen pixels
    [[nodiscard]] geo::LonLat snapped(geo::LonLat point) const;
    [[nodiscard]] geo::Vec2 to_screen(geo::LonLat point) const;
    void editor_message(editor::Severity severity, const std::string& text);
    void ask(const std::string& label, std::function<void(const std::string&)> done);
    [[nodiscard]] bool run_editor_script(const std::filesystem::path& path);

    // --- application shell (shell.hpp, menu_ui.cpp; docs/main-menu.md, phase 2.3) ---------------
    // Three scenes in the same loop: the main menu, the start screen (start_ui.cpp: scenario and nation, opened by
    // "Nuova partita") and the game; the pages over the menu and the pause over the game are the shell's. Menu, pages
    // and pause are drawn with the interface components (src/ui).
    Shell shell_;
    void open_menu();   // the main menu scene, with nothing open
    void open_pause();  // over the game: the calendar stops, the map stays visible
    void resume_game();
    void abandon_game();  // the abandon question answered yes: the main menu; saves are not touched
    bool quick_save(std::string& message);  // F5 (phase 2.13: the one quick save, quicksave.json; "Salva" opens the Save page)
    void step_simulation(double seconds);   // the calendar of one frame of the main loop (and of the script "tick")
    void load_menu_assets();
    void draw_menu();
    void draw_menu_background();  // the physical map of the game, slowly drifting (no external picture)
    void draw_menu_ui();
    void draw_pause();  // in draw_hud, over the map and the HUD
    bool menu_handle(const SDL_Event& event);   // what the components left, in the menu: Esc, the first arrow
    bool pause_handle(const SDL_Event& event);  // what the components left, in the pause
    void menu_action(game::MenuAction action);
    void open_menu_page(Page page);  // a page over the menu, in place of the one open
    // The pages, inside `area` (logical units); the options page is the same over the menu and over the pause.
    void draw_page(Page page, const ui::Rect& area, bool modal);
    void draw_options_page(const ui::Rect& area);
    void draw_load_page(const ui::Rect& area);
    void draw_encyclopedia_page(const ui::Rect& area);
    void draw_credits_page(const ui::Rect& area);
    void select_scenario(int index);
    // Nuova partita: loads the scenario and opens the map. Phase 4.7: with a selection, the confirmed state and the data
    // chosen are checked against the files read again (game::check_launch) before the candidate is built, and the
    // candidate carries the player (sim::Setup::player): nothing of the game in progress changes when a check fails.
    bool start_campaign(const game::CountrySelection* selection = nullptr);
    bool load_campaign_data(const std::string& id, std::string& error, const game::CountrySelection* selection = nullptr);
    // An option changed (the options page, the script "menu option"): applied now, then saved.
    void set_option(const std::string& id, int value);
    [[nodiscard]] int option_value(const std::string& id) const;
    [[nodiscard]] bool run_menu_command(const std::string& line, std::string& error);  // editor script: menu, pause, shell
    // Preferences (preferences.hpp): read before the window opens, written after every change from the options page.
    Preferences prefs_;
    std::filesystem::path prefs_path_;  // "" when this run neither reads nor writes them
    bool prefs_writable_ = false;       // false for a file of a newer version, or without a folder
    std::string prefs_status_;          // where they are saved, or why not (the options page says it)
    void load_preferences();            // before the window: size, fullscreen, vsync, scale, map layers, autosave
    void save_preferences_now();
    std::unique_ptr<map::Camera> menu_camera_;  // the map behind the menu, apart from the game's view
    std::string marked_date_;                   // script "mark-date", then "expect-date same|advanced"

    // --- atlas interface (atlas_ui.cpp) ------------------------------------
    void load_fonts();
    void update_borders();
    void draw_map_labels();
    void refresh_state_labels();  // after a change of holders: anchors of the state names
    void draw_frame();
    void draw_compass(float cx, float cy, float radius);
    void draw_debug_panel();  // F3 (--debug), on the components (phase 2.8)
    game::ScreenBox debug_box_{0, 0, 0, 0}, help_box_{0, 0, 0, 0};  // drawn this frame, pixels
    int debug_lines_ = 0, help_items_ = 0;                          // what they hold (script "ui panels")
    void draw_legend(float top);
    // Mode 5: findings of the last validation (read only).
    void load_diagnostics();
    void draw_diagnostic_markers();
    void draw_diagnostic_legend(float top);
    // Sea zones (sea_ui.cpp, docs/seas.md).
    void draw_sea_network();
    void draw_straits();
    void draw_sea_legend(float top);
    // Political map of a historical campaign (politics_ui.cpp, docs/history.md,
    // docs/political-map.md): legend, capitals, state card, dynamic borders.
    void draw_political_legend();
    // Map modes (thematic_ui.cpp, docs/cartography.md): the selector on the right
    // edge of the map, the thematic colours, legend and tooltip lines.
    void draw_map_lens();
    void refresh_thematic();
    void draw_thematic_legend();
    void draw_markets();  // economic map: regional markets and trade links of the simulation (phase 2.4)
    [[nodiscard]] std::vector<std::string> thematic_tooltip(std::uint32_t province) const;
    void draw_capitals();
    // A state symbol in a box outside the card (menu, top bar); the placeholder when there is none.
    void draw_symbol_box(const game::CardSymbol& symbol, float x, float y, float w, float h, float alpha, render::Rgba line, bool labels);
    [[nodiscard]] bool on_state_card(float x, float y) const;  // window coordinates
    void close_state_card();
    void update_state_highlight();
    // Development tool: changes a holder in memory and refreshes only what it touches.
    bool change_owner(const std::string& province_id, const std::string& tag);
    [[nodiscard]] std::vector<std::string> selection_sources() const;  // F3: rule and sources of the selection
    [[nodiscard]] geo::Vec2 to_screen_near(geo::LonLat point, geo::LonLat near) const;
    void draw_help();         // F1, on the components, from the command table (phase 2.8)
    void draw_editor_help();  // the editor's keys (the editor draws natively)
    // Text with the interface font (falls back to the debug font if missing).
    float ui_text(const std::string& text, float x, float baseline, float size, render::Rgba color, bool caps = false);
    [[nodiscard]] float ui_width(const std::string& text, float size, bool caps = false) const;

    Options options_;
    SDL_Window* window_ = nullptr;
    SDL_GLContext context_ = nullptr;
    std::unique_ptr<geo::Projection> projection_;
    std::optional<world::WorldMap> world_;
    game::PlaceNames place_names_;  // phase 2.10: province names for the ids in the texts the player reads
    void humanize_card(game::StateCard& card) const;
    // The campaign in play (docs/simulation.md): the simulation owns the state of
    // the world; campaign_ points at its political layer (null without a campaign).
    std::optional<sim::Simulation> sim_;
    world::Campaign* campaign_ = nullptr;
    void reset_campaign();
    // All the rules of the engine, read and installed as every tool does (sim/engine.hpp); the names below are its parts.
    sim::EngineRules engine_;
    std::optional<sim::EconomyRules>& economy_rules_ = engine_.economy;
    std::optional<sim::CurrencyRules>& currency_rules_ = engine_.currencies;
    std::optional<sim::GoodsRules>& goods_rules_ = engine_.goods;
    std::optional<sim::TradeRules>& trade_rules_ = engine_.trade;
    std::optional<sim::MerchantRules>& merchant_rules_ = engine_.merchants;
    std::optional<sim::PolicyRules>& policy_rules_ = engine_.policy;
    std::optional<sim::CrisisRules>& crisis_rules_ = engine_.crises;
    // Saved games (docs/simulation.md): F5, autosave, "Carica Partita".
    std::filesystem::path saves_dir_;
    std::vector<sim::SaveInfo> saves_;
    // Phase 4.4 (game/autosave.hpp): when, which stream, what the Save page says, and the session marker.
    game::AutosaveScheduler autosave_;
    std::string autosave_stream_;                      // "" until a game has one (new game, or loaded from its autosave)
    // Phase 4.8 (game/campaign_identity.hpp): the campaign in progress: made at a new game, read back at a load, written in
    // every save (manual, quick, automatic). Never in the simulation.
    sim::CampaignIdentity campaign_identity_;
    game::CampaignStart campaign_start_;  // the origin of the campaign made by the last new game (its player may be set after)
    std::string campaign_name_edit_;  // the Save page's rename field
    std::string campaign_rename_note_;
    bool campaign_rename_ok_ = false;
    std::uint32_t autosave_sequence_ = 0;              // the last one written in this stream
    std::string autosave_last_date_, autosave_error_;  // the status line
    game::SessionMarker session_;
    bool session_tracked_ = false;  // interactive sessions and editor scripts; never --screenshot or --frames runs
    std::optional<std::future<game::SessionCheck>> recovery_job_;  // the previous session, read on another thread at the start
    std::optional<game::SessionCheck> recovery_;                   // its answer while the question is open
    void start_session();     // after saves_dir_: the previous session checked, this one marked running
    void end_session();       // regular close: the save in progress ends, the marker says closed
    void write_marker();
    void continue_stream(const std::filesystem::path& loaded_from);  // after a load: its stream, or a new one
    void poll_recovery();
    void draw_recovery(ui::Context& c);
    [[nodiscard]] std::string autosave_status() const;
    // Phase 2.13: the kind (manual, auto, quick, script) and the name given go in the file, with the time played; a
    // picture of the map is written beside it (<file>.preview.bmp) once the save is in place.
    bool save_game(const std::string& file_name, game::SaveKind kind, const std::string& name, std::string& error);
    bool load_game(const std::filesystem::path& file, std::string& error);  // the whole load, here (editor scripts)
    // Phase 4.1: the systems are installed on the loaded game first (sim::complete_load); false with `error` leaves the
    // game in progress untouched.
    // `version`: the file before it was read (phase 4.9B: what this session knows of it, by its bytes).
    bool finish_load(sim::Simulation&& loaded, const sim::SaveMeta& meta, std::vector<std::string> warnings, const std::filesystem::path& file, std::string& error,
                     const game::FileVersion& version);
    // Phase 4.9: the saves this session loaded or wrote, by path, with the version they had then (4.9B: by their bytes).
    // An overwrite of a file that is no longer that one (another session wrote it) is refused or asked about, never done
    // unseen.
    std::map<std::filesystem::path, game::FileVersion> known_versions_;
    // Phase 4.9B: the game as the last save of it holds it (any kind, autosaves too), or as it was loaded or started: what
    // an exit compares with. The changes in words, "" when none (observer games and no game: never asked).
    std::uint64_t saved_checksum_ = 0;
    std::string saved_date_;  // the game date of that save, for the words ("" = never saved)
    [[nodiscard]] std::string unsaved_changes() const;
    // Phase 4.9B: every ordinary way out of a game with unsaved changes (the window's X, Alt+F4, "Esci" of the menu,
    // "Abbandona") asks: save, leave without saving, or stay. Save leaves only when its write succeeded.
    enum class ExitIntent { Quit, Abandon };
    struct ExitQuestion {
        ExitIntent intent = ExitIntent::Quit;
        std::string changes;
        bool saving = false;  // "Salva" chosen: the write in progress; leaves when it succeeds
        std::string save_name;
    };
    std::optional<ExitQuestion> exit_question_;
    bool exit_page_checked_ = false;  // the quit or abandon page open was checked for changes once
    bool ask_exit(ExitIntent intent);  // false (nothing opened) when there is nothing unsaved
    void draw_exit_question(ui::Context& c);
    void leave(ExitIntent intent);     // quits the program or abandons the game, now
    // Phase 4.9B: F5 on a quick save this session does not know (another session wrote it, or one before): the question.
    struct QuickConflict {
        game::FileVersion version;  // the file as it was when the question opened: "Sovrascrivi comunque" replaces only that
        bool known = false;         // this session had read or written it (it changed since) or never had
    };
    std::optional<QuickConflict> quick_conflict_;
    void draw_quick_conflict(ui::Context& c);
    std::string fresh_save_name() const;  // the Save page's suggestion, never the name of a file that exists
    // Phase 4.9B: the autosave stream this session writes, held against other sessions of the game (game::ProcessLock):
    // a stream is continued only by the session that holds it; another one starts its own.
    std::unique_ptr<game::ProcessLock> stream_lock_;
    // Phase 4.9B: the session marker belongs to the first session of the game open on a saves folder (held for its
    // whole life). A second one leaves the marker alone: it neither reads it as an interrupted session nor writes it.
    std::unique_ptr<game::ProcessLock> session_lock_;
    std::uint32_t window_close_events_ = 0;  // SDL_EVENT_QUIT received (scripts check that a close really arrived)
    [[nodiscard]] std::string unsaved_rename_warning() const;  // " Il nuovo nome … andrà perso." or ""
    bool campaign_name_unsaved_ = false;     // phase 4.9: a rename not yet in any file (the next save writes it)
    bool campaign_name_provisional_ = false; // phase 4.9: a legacy campaign's name made from its state, not stored in the file
    // Phase 2.14: a load in two steps. 1, on another thread: reading, checking and rebuilding the world in a new simulation
    // (sim::load_save touches nothing of the game in progress); it can be cancelled, its result is then thrown away. 2,
    // here: the new game takes the place of the old one (finish_load), which cannot be interrupted.
    struct LoadJob {
        // The last element: the file's version, read just before the load read it (phase 4.9B).
        std::future<std::tuple<std::optional<sim::Simulation>, sim::SaveMeta, std::vector<std::string>, std::string, game::FileVersion>> result;
        std::filesystem::path file;
        std::string title;
        std::chrono::steady_clock::time_point started;
    };
    std::optional<LoadJob> load_job_;
    std::vector<LoadJob> cancelled_loads_;  // their threads end on their own; waited for at exit
    void poll_load_job();
    bool hold_load_ = false;  // editor script "hold-load on": a load is not waited for (its progress can be shown)
    void maybe_autosave();
    // Short message under the top bar of the map (saves, loads, errors).
    std::string map_notice_;
    Uint64 map_notice_until_ = 0;
    void notify(const std::string& text);
    void draw_notice(float top);
    // What the simulation tells the player (sim/journal.hpp): the warnings of an
    // advance are queued and shown one after the other; J opens the journal.
    std::vector<std::string> notice_queue_;
    bool journal_open_ = false;
    void queue_notices(std::size_t log_from);  // entries the last advance added
    // ED-3.7: the world chronicle (chronicle_ui.cpp): filters, period, page and the event read; the map at a past date.
    struct ChronicleView {
        int category = 0;    // 0 = all, else 1 + index in sim::chronicle_categories()
        int importance = 0;  // index in the importance choice (0 = any)
        int provenance = 0;  // index in the provenance choice (0 = any)
        int span = 0;        // index in the period choice (0 = the whole history)
        int period_year = 0; // first year of the period shown (span > 0)
        bool newest_first = true;
        std::string text, state, province;
        std::uint64_t war = 0, treaty = 0, episode = 0;
        std::size_t page = 0;
        std::uint64_t selected = 0;
        // The page in view: the ids of its events, for the filters and the size of the chronicle it was made for.
        std::string key;
        std::vector<std::uint64_t> ids;
        std::size_t total = 0;
    };
    bool chronicle_open_ = false;
    ChronicleView chronicle_;
    std::optional<world::Campaign> past_campaign_;  // the political layer at past_day_, while the historical map is shown
    int past_day_ = 0;
    std::string past_note_;
    game::ScreenBox chronicle_box_{0, 0, 0, 0};
    void draw_chronicle_panel(const ui::Rect& r);
    void draw_past_map_banner(float top);
    // Opens the chronicle on a scope ("" and 0 = none): a state, a province, a war, a treaty.
    void open_chronicle(const std::string& state, const std::string& province = {}, std::uint64_t war = 0, std::uint64_t treaty = 0);
    void show_past_map(int day);
    void close_past_map();
    // Phase 2.8: the left column on the components (left_panels.cpp): journal, army, battle or siege with the wars.
    struct PanelRow {
        PanelRow(std::string t, const char* tn) : text(std::move(t)), tone(tn) {}
        std::string text;
        const char* tone;          // a colour token
        bool heading = false;      // a heading with a rule under it (an emblem before it when `emblem_tag` is set)
        std::string emblem_tag;
        float bar = -1;            // 0..1: a bar under the text
        ui::Rgba bar_color{};
        std::string link_id, link_label, link_description, link_tag;  // a button under the text
    };
    struct ArmyButton {
        std::string id, label, why, description, command;  // why: "" when it can be done now
    };
    struct ArmyPanelModel {
        std::string title, subtitle, owner;
        std::vector<PanelRow> rows;
        std::vector<ArmyButton> buttons;
    };
    struct WarPanelModel {
        std::string title, subtitle;
        std::vector<PanelRow> rows;
    };
    struct JournalRow {
        std::string key, link;  // link: the state the message is about, when it has a panel
        std::vector<std::string> lines;
        float height = 0;
    };
    struct JournalCache {
        float width = 0, scale = 0;
        game::MessageFilter filter = game::MessageFilter::All;
        std::vector<JournalRow> rows;
        std::vector<const game::Message*> items;  // this frame's, in the order of `rows`
        float total = 0;
    };
    game::MessageFilter journal_filter_ = game::MessageFilter::All;
    JournalCache journal_cache_;
    game::ScreenBox journal_box_{0, 0, 0, 0}, army_box_{0, 0, 0, 0}, war_box_{0, 0, 0, 0};  // drawn this frame, pixels
    double left_column_ms_ = 0;
    void draw_left_column();
    [[nodiscard]] std::optional<ArmyPanelModel> army_panel_model() const;
    [[nodiscard]] std::optional<WarPanelModel> war_panel_model();
    float layout_rows(const std::vector<PanelRow>& rows, const ui::Rect& area, float offset, bool draw, std::string& clicked);
    void draw_column_emblem(const std::string& tag, const ui::Rect& r);
    float army_buttons_height(const ArmyPanelModel& m, float width);
    void draw_army_surface(const ArmyPanelModel& m, const ui::Rect& r);
    void draw_war_surface(const WarPanelModel& m, const ui::Rect& r);
    const std::vector<JournalRow>& journal_rows(float width);
    float journal_content_height(float width);
    void draw_journal_panel(const ui::Rect& r);
    // The legends of the political and thematic maps on the components (phase 2.8): above the minimap (beside the left
    // column when it is open), a scroll area when they do not fit; the same data and colour functions as the map.
    struct LegendItem {
        std::string label;
        std::function<void(ui::Context&, const ui::Rect&)> swatch;  // draws the sample in its box; empty: none
    };
    void draw_legend_surface(const std::string& id, const std::string& title, const std::vector<std::string>& head, const std::vector<LegendItem>& items,
                             const std::vector<std::string>& notes, const std::function<void()>& close);
    int legend_rows_ = 0;  // rows of the legend drawn this frame (script "ui panels")
    // Armies (army_ui.cpp, docs/military.md). The land graph is built once from
    // world_ and shared with the simulation; a re-import rebuilds it in place.
    std::optional<sim::MilitaryRules>& military_rules_ = engine_.military;
    std::optional<sim::DiplomacyRules>& diplomacy_rules_ = engine_.diplomacy;
    std::shared_ptr<const sim::DynastyRules>& dynasty_rules_ = engine_.dynasty;
    std::optional<sim::PoliticsRules>& politics_rules_ = engine_.politics;
    std::string politics_focus_;                             // person or family selected in the "Politica" tab
    std::shared_ptr<sim::CourtEvents>& court_events_ = engine_.court_events;
    void install_systems();  // economy, armies, diplomacy and their AI, after the core rules
    std::shared_ptr<sim::MovementGraph> movement_graph_;
    std::uint64_t selected_army_ = 0;  // 0 = none
    std::string route_preview_to_;     // destination of the route shown, not yet ordered
    sim::PathResult route_preview_;
    std::vector<std::pair<game::ScreenBox, std::uint64_t>> army_boxes_;  // markers drawn this frame
    bool run_army_action(const std::string& action);  // split | merge | commander | stop | disband (also the script)
    void draw_armies();
    void draw_map_tooltip();   // the army or the occupied province under the cursor
    void load_army_sprites();  // assets/armies/toen, once (the 2D figures: fallback of the miniatures)
    // 3D miniatures (miniature_ui.cpp, docs/miniatures.md): models read once, one
    // pass for all the armies; the 2D figures when they cannot be loaded.
    void load_miniatures();
    void draw_armies_3d();
    void draw_mini_gallery();  // F8: the models side by side
    std::unique_ptr<render::MiniatureRenderer> minis_;
    std::optional<game::ModelManifest> mini_manifest_;
    std::map<std::string, game::MiniModel> mini_models_;       // by category
    std::map<std::string, std::vector<int>> mini_meshes_;      // GPU handles by category, finest level first
    bool minis_tried_ = false, minis_ready_ = false;
    bool armies_3d_ = true;     // script "armies 3d|2d"
    bool mini_gallery_ = false;  // F8, script "gallery on|off|scenery"
    int mini_gallery_page_ = 0;  // 0 the figures, 1 the scenery of the sieges
    game::ArmyAtlas army_atlas_;        // every figure of assets/armies/toen, drawing and mask
    gl::GLuint army_atlas_texture_ = 0;
    bool army_sprites_tried_ = false, army_sprites_ready_ = false;
    std::uint64_t army_hover_ = 0;
    std::map<std::uint64_t, std::size_t> army_group_size_;  // strategic standards: armies summed under the one a click picks
    // P1 (PHASE_P1_REPORT.md): armies drawn as one on the map, by the army whose box a click picks (the strongest first);
    // the group a click picked, listed in the army panel so that each of them can be selected.
    std::map<std::uint64_t, std::vector<std::uint64_t>> army_group_ids_;
    std::vector<std::uint64_t> selected_group_;
    double armies_cpu_ms_ = 0;  // P1: draw_armies in the last frame (bench)
    bool legibility_ = true;  // script "army layout off": the layout before P1, for comparisons only
    struct LegibilityStats {  // the last frame's layout, for "army layout" (scripts and reports)
        int armies = 0, drawn = 0, groups = 0, grouped = 0;          // in view; formations drawn; groups of 2+; armies in them
        int label_hits_before = 0, label_hits_after = 0;             // drawings touching a state name: in place, as drawn
        int scaled = 0, moved = 0, compact = 0, unresolved = 0;  // compact: a formation drawn as its standard
        int camps = 0, camps_full = 0, camps_moved = 0, camps_scaled = 0, camps_fallback = 0, camp_hits_before = 0, camp_hits_after = 0;
        double ms = 0;               // the layout's own time
        std::uint64_t hash = 0;      // of the positions drawn: the same screen, the same hash
        std::vector<std::string> camp_lines;
    } legibility_stats_;
    float mouse_x_ = 0, mouse_y_ = 0;  // cursor, drawable pixels
    // Battles and sieges on the map (war_ui.cpp, docs/military.md "Battaglie e assedi sulla mappa"):
    // a marker for each in view (a click opens its panel); the full scenes of the nearest ones
    // (figures facing each other, the camp, the engines) are drawn with the armies (miniature_ui.cpp).
    std::uint64_t selected_battle_ = 0;  // battle whose panel is open, 0 = none
    std::string selected_siege_;         // province whose siege panel is open, "" = none
    std::vector<std::pair<game::ScreenBox, std::string>> war_boxes_;  // markers drawn this frame: "battle:<id>", "siege:<province>"
    std::map<std::string, geo::Vec2> war_anchor_;  // where the 3D pass put a full scene's marker this frame (by key)
    struct Aftermath {  // a battle just ended: its field fades for a few seconds
        std::string winner;  // from the journal of the simulation ("" when not found)
        game::BattleView last;
        std::uint64_t ended_ms = 0;
    };
    std::map<std::uint64_t, game::BattleView> battles_seen_;  // last frame's battles (to notice those ended)
    std::map<std::uint64_t, Aftermath> aftermath_;
    [[nodiscard]] std::optional<geo::Vec2> province_on_screen(const std::string& province, float near_x) const;
    void track_battles();      // battles ended since the last frame become an aftermath
    void draw_war_markers();   // every battle and siege in view (with 3D figures or 2D)
    bool war_click(float window_x, float window_y);
    bool army_click(float window_x, float window_y);  // left click on a marker: select
    void army_order_at(geo::LonLat point);             // right click: show the route, again to confirm
    bool confirm_route();
    void clear_route_preview();
    [[nodiscard]] std::string province_name(const std::string& id) const;
    std::unique_ptr<game::MapQuery> query_;
    std::unique_ptr<render::MapRenderer> renderer_;
    std::unique_ptr<map::Camera> camera_;

    render::MapMode mode_ = render::MapMode::Political;
    std::optional<game::ThemeRules> theme_rules_;
    std::optional<game::ThematicMap> thematic_;     // colours, legend and notes of the thematic mode shown
    game::HistoryRange history_range_ = game::HistoryRange::Game;  // span of the evolution chart
    std::uint64_t thematic_month_ = 0;             // months_run when the thematic colours were made
    std::optional<game::Diagnostics> diagnostics_;
    std::vector<provinces::Dataset> editor_others_;  // the other sets, for the incremental validation (V)
    void editor_validate();
    std::string diagnostics_status_;  // where they come from, or why they are missing
    bool show_rivers_ = true;
    bool show_modern_borders_ = false;
    bool show_straits_ = false;  // key K (always shown in map mode 6)
    bool running_ = true;

    game::PickResult selection_;
    bool has_selection_ = false;
    // --- provinces (phase 2.6, province_ui.cpp) ---------------------------------------------------------------------
    std::optional<std::uint32_t> province_selected_;  // index in WorldMap::provinces
    bool province_panel_open_ = false;
    bool province_was_open_ = false;  // the last frame's, for the one-panel rule
    game::ScreenBox province_box_{0, 0, 0, 0};  // drawable pixels, this frame; empty when not drawn
    bool province_on_right_ = false;            // below 1600 units the panel stands at the right edge, full height
    bool show_province_borders_ = true;  // key P, menu «Livelli»
    std::optional<world::EnvironmentDb> environment_;  // terrain, heights, climate of the provinces: read once, on demand
    bool environment_tried_ = false;
    struct ProvinceCache {  // a province's model, rebuilt when the province, the day, the log or the player change
        game::ProvinceView view;
        std::uint32_t index = 0;
        std::size_t log = 0;
        int day = 0;
        std::string player;
        bool built = false;
    };
    ProvinceCache panel_province_, tooltip_province_;  // the panel's and the map tooltip's
    std::vector<std::uint32_t> neighbour_features_;  // the selected province's neighbours, for the renderer
    double province_panel_ms_ = 0, province_view_ms_ = 0;  // script "bench"
    const game::ProvinceView& province_model(std::uint32_t index, ProvinceCache& cache);
    void draw_province_panel();
    geo::LonLat selection_point_;
    game::PickResult hover_;
    geo::LonLat cursor_;
    bool cursor_on_map_ = false;

    bool dragging_ = false;
    bool drag_moved_ = false;
    float drag_start_x_ = 0, drag_start_y_ = 0;
    float pixel_scale_ = 1.0f;  // drawable pixels per window coordinate
    double fps_ = 0.0;
    std::string campaign_warning_;

    // Editor state.
    std::unique_ptr<editor::EditSession> editor_;
    std::optional<sources::Registry> registry_;
    std::vector<editor::ReferenceLayer> references_;
    bool references_loaded_ = false;
    int reference_index_ = -1;  // shown layer, -1 = none
    std::optional<geo::MultiPolygon> land_;
    bool snap_ = true;
    bool vertex_drag_ = false;
    std::vector<geo::LonLat> drawing_;  // ring being drawn (new province or part)
    bool drawing_active_ = false;
    bool drawing_part_ = false;
    bool confirm_discard_ = false;
    std::string prompt_label_, prompt_text_;
    std::function<void(const std::string&)> prompt_done_;
    std::vector<editor::Message> editor_log_;  // newest last

    // Atlas interface state.
    std::unique_ptr<render::FontAtlas> map_font_;  // IM FELL English SC (labels, titles)
    std::unique_ptr<render::FontAtlas> ui_font_;   // IM FELL English (panels)
    game::ProvinceEdges edges_;
    sim::SimulationClock clock_;  // pause and speed; turns real time into days for sim_
    void apply_report(const sim::AdvanceReport& report);  // refresh what the changes touch
    bool show_debug_ = false;
    std::unique_ptr<game::PoliticalMap> political_;
    game::StateSelection state_;
    // Hit boxes of the last drawn state card (drawable pixels); empty when hidden.
    game::ScreenBox card_box_{0, 0, 0, 0};
    game::ScreenBox lens_box_{0, 0, 0, 0};  // the map-mode selector of the last frame (kept free of map labels)
    bool card_drawn_ = false;
    game::ScreenBox legend_box_{0, 0, 0, 0};  // political legend, kept free of map labels
    std::vector<game::StateLabelAnchor> state_anchors_;  // cached, see refresh_state_labels
    std::vector<game::CapitalMarker> capital_markers_;   // cached with the anchors
    std::map<std::string, std::size_t> provinces_held_;  // provinces per holder tag, cached with the anchors
    std::vector<game::ScreenBox> label_boxes_;        // reused every frame
    std::vector<double> label_priority_;
    std::vector<game::ScreenBox> placed_label_boxes_;  // labels actually drawn this frame
    std::vector<game::ScreenBox> state_label_boxes_;   // P1: the states' names drawn this frame (armies and cities keep clear)
    std::map<std::string, game::ScreenBox> province_label_box_;  // P1: each province's name at this zoom, drawn or not
    // Names of the rulers under the states' names (docs/rulers.md): where each was drawn this
    // frame, and the state whose ruler is under the cursor (its tooltip).
    std::vector<std::pair<game::ScreenBox, std::string>> ruler_label_boxes_;
    std::string ruler_hover_;
    std::map<std::string, float> label_width_cache_;    // width of a state name at size 100 (map font)

    // Main menu state (menu_ui.cpp).
    game::MenuAnimation menu_anim_;
    Uint64 menu_last_ticks_ = 0;
    double menu_drift_ = 0;  // seconds of the background's drift
    std::vector<game::ProjectLink> links_;
    std::string pause_notice_;  // the outcome of "Salva" in the pause
    bool pause_notice_ok_ = true;
    // Clickable parts of the start screen, rebuilt every frame (drawable pixels).
    struct MenuHit {
        game::ScreenBox box;
        std::function<void()> action;
    };
    std::vector<MenuHit> menu_hits_;

    // --- start screen (start_ui.cpp, docs/start-screen.md) ---------------------
    // The scenario shown is read from its file (start_preview_); campaign_ points
    // at it while the screen is open and back at the game when it closes.
    void open_start_screen(int scenario = -1);  // phase 2.13: the scenario chosen on the Scenarios page
    void close_start_screen();  // "Indietro": the menu, the game in progress untouched
    void start_select_scenario(int index);
    void start_select_nation(const std::string& tag, bool centre);
    void start_refilter();
    bool start_play();  // "Gioca" through start_campaign(), or "Carica" through load_game()
    struct StartLayout {
        float s = 1;
        game::ScreenBox top{0, 0, 0, 0}, left{0, 0, 0, 0}, right{0, 0, 0, 0}, bottom{0, 0, 0, 0};
    };
    [[nodiscard]] StartLayout start_layout() const;
    void draw_start();
    void draw_start_ui();  // phase 2.14: the panels on the interface components
    std::function<void()> start_deferred_;  // an action of this frame that changes the scene or the scenario, run after it
    bool start_handle(const SDL_Event& event);
    void start_update_tooltip();
    std::optional<world::Scenario> start_preview_;  // phase 4.7: the whole scenario (armies, treasuries for the card)
    game::TerritoryIndex start_territory_;           // phase 4.7: built once per scenario shown
    game::CountrySelection country_selection_;       // phase 4.7: the scenario chosen, the state highlighted and confirmed
    game::ClickGesture start_click_;                 // a press on the map: a click or a drag
    std::chrono::steady_clock::time_point start_pulse_at_{};  // when a state was last chosen (the boundary's pulse)
    void start_fit_view();  // the scenario's provinces framed in the free part of the map (a regional scenario), else the world
    game::NationCatalog start_catalog_;
    game::StartFilter start_filter_;
    std::vector<std::size_t> start_rows_;  // filtered catalogue, rebuilt only when the filter changes
    float start_scroll_ = 0;
    int start_tab_ = 1;     // 0 scenarios, 1 nations, 2 saves
    int start_save_ = -1;   // selected save, -1 = a new game
    std::vector<std::string> start_recommended_;
    std::optional<game::StartScreenRules> start_rules_;
    std::string start_notice_;
    bool start_search_focus_ = false;
    std::uint64_t start_random_seed_ = 1444;  // "Nazione casuale": reproducible sequence
    game::PickResult start_hover_;
    std::vector<std::string> start_tooltip_;
    float start_mouse_x_ = 0, start_mouse_y_ = 0;
    game::ScreenBox start_list_box_{0, 0, 0, 0};
    std::vector<game::ScreenBox> label_blockers_;  // panels the map labels keep clear of (start screen)
    // Every surface of the HUD drawn in the last frame (bars, panels, legends): map labels keep clear of them (phase 2.4).
    std::vector<game::ScreenBox> frame_blockers_;
    double label_build_ms_ = 0, label_place_ms_ = 0, label_draw_ms_ = 0;  // last frame (script "bench")
    double map_cpu_ms_ = 0, map_tooltip_ms_ = 0;                         // last frame: map pass submission, map tooltip
    std::size_t label_count_ = 0;

    // --- saves, loading and scenarios, GUI phase 2.13 (save_ui.cpp; docs/reports/gui/PHASE_2_13_*.md) -----------
    // An operation that takes time (loading, saving) is shown first ("in corso", the buttons off), then done at the start
    // of the next frame: never two at once, never during the drawing of a frame.
    enum class PendingKind { None, Load, Save };
    struct Pending {
        PendingKind kind = PendingKind::None;
        std::filesystem::path file;
        std::string name;  // the save's name (Save) or its title (Load), for the words on screen
        bool replace = false;  // Save: replacing an existing file was confirmed
        bool shown = false;    // the "in corso" state has been drawn once
        bool writing = false;  // Save: the snapshot is taken, its file is being written on another thread
        game::FileVersion expect;  // Save (phase 4.9): the version the file must have when written (exists false = no file there)
    };
    Pending pending_;
    void perform_pending();          // at the start of frame()
    void draw_pending(ui::Context& c);  // the "in corso" window
    void request_load(std::filesystem::path file, std::string title);  // by value: the caller may pass the fields it clears
    // expect: with replace, the version of the file when the question was asked (phase 4.9).
    void request_save(const std::string& name, bool replace, const game::FileVersion& expect = {});
    void refresh_saves();            // saves_ from the folder (cached by file time and size), the load list re-sorted
    game::SaveScan save_scan_;  // phase 4.4: the files read, by path, with the stamp they were read at
    // Phase 4.4: files not in save_scan_ (new or changed) are read on another thread; until then they are listed as
    // being checked. One scan at a time; a file changed during it has another stamp and is read again.
    std::optional<std::future<std::vector<std::pair<std::string, game::SaveScan::Entry>>>> scan_job_;
    bool poll_scan_job(bool wait = false);  // true when results came in (the list is then rebuilt)
    std::vector<std::size_t> load_rows_;
    game::SaveQuery load_query_;
    std::filesystem::path load_confirm_;  // chosen while a game is in progress: the question first
    std::string load_confirm_title_;
    // Phase 4.3: a click on the Load page chooses a save (its card beside the list); "Carica" and "Elimina" act on it.
    std::filesystem::path load_selected_;
    std::filesystem::path delete_confirm_;  // the save to delete, after the question
    std::string delete_confirm_title_;
    std::string load_notice_;               // the outcome of a deletion, under the count
    void ask_load(const sim::SaveInfo& info);  // the question first when a game is in progress, otherwise the load
    std::string op_error_title_, op_error_;  // a failed load or save: a window says the cause
    void draw_op_error(ui::Context& c);
    void draw_load_confirm(ui::Context& c);
    void draw_save_page(const ui::Rect& area);
    void draw_scenarios_page(const ui::Rect& area);
    std::string save_name_;               // the field of the Save page
    std::string save_replace_;            // a save chosen to be replaced: its name (the question first)
    bool save_replace_confirm_ = false;
    game::FileVersion save_replace_version_;  // phase 4.9: the file as it was when the question opened
    std::string save_result_;             // the outcome, said under the field
    bool save_result_ok_ = false;
    bool continue_game();                 // "Continua": the newest save that loads
    bool quick_load();                    // F9: quicksave.json, after the question when a game is in progress
    double play_seconds_ = 0;             // real time in the game scene, carried by the saves
    bool text_input_on_ = false;          // SDL text input started for a text field
    void sync_text_input();
    bool scenarios_for_new_game_ = false;  // the Scenarios page opened by "Nuova partita" (its title, its first step)
    bool start_from_scenarios_ = false;    // the start screen opened from it: "Indietro" goes back there
    void open_scenarios(bool new_game);
    // Phase 4.6: the catalog of the Scenarios page, from the manifests only; a card reads and checks its scenario when it
    // is opened (world::validate_entry), the result kept in the entry, i.e. only as long as this catalog.
    world::ScenarioCatalog catalog_;
    world::CatalogQuery catalog_query_;
    int catalog_period_ = 0, catalog_filter_ = 0, catalog_sort_ = 0;  // indexes of the page's choices
    std::vector<const world::CatalogEntry*> catalog_rows_;             // the list as shown (search, filters, order)
    std::string catalog_selected_;                                     // id of the scenario whose card is open
    // What the choice of a scenario hands to the next step: the start screen today, the nation's choice of phase 4.7.
    // A new game checks it against the data it loads (load_campaign_data): changed data are not started silently.
    world::ScenarioSelection scenario_selection_;
    void refresh_catalog_rows();
    void catalog_select(const std::string& id);
    void draw_scenario_card(const world::CatalogEntry& entry, const ui::Rect& body);
    void prepare_scenario_preview();       // before the menu's frame: the map of the scenario shown, rendered once
    std::map<std::string, gl::GLuint> scenario_previews_;  // by scenario id
    gl::GLuint save_preview(const std::filesystem::path& save_file);  // the picture beside a save, if any (cached)
    std::map<std::string, std::pair<std::uint64_t, gl::GLuint>> save_previews_;
    bool write_save_preview(const std::filesystem::path& save_file);
    // The map as it is now (the player's territory), RGBA rows: taken with the snapshot, written once the save is in place.
    bool render_save_preview(std::vector<std::uint8_t>& pixels, int& width, int& height);
    bool write_preview_file(const std::filesystem::path& save_file, std::vector<std::uint8_t> pixels, int width, int height);
    // A save written without stopping the game: the text (an immutable snapshot) is built here, the verified write runs on
    // another thread that touches no simulation; poll_write_job, at the start of each frame, reports it when it ends.
    struct WriteJob {
        std::future<game::SaveWriteResult> result;
        std::filesystem::path file;
        std::string stream;  // phase 4.4: an autosave of this stream (verified by loading it back, then the rotation)
        game::SaveKind kind = game::SaveKind::Manual;
        std::string name, date;
        std::vector<std::uint8_t> preview;
        int preview_w = 0, preview_h = 0;
        double snapshot_ms = 0;
        std::chrono::steady_clock::time_point started;
        std::string campaign_id, campaign_name;  // phase 4.9: the campaign's name this file carries
    };
    std::optional<WriteJob> write_job_;
    // --- sound, phase 2.14 (app/audio_device.*, src/audio; docs/reports/gui/PHASE_2_14_AUDIO.md) ---------------
    AudioDevice audio_;
    void start_audio();         // after the window: the device (or the reason there is none) and the clips
    void apply_audio_prefs();   // the volumes and switches of the preferences into the mixer
    void play_cue(const std::string& id);
    void cues_for_notices(std::size_t log_from);  // the game's sounds, from the notices of the state played
    // `expect` (phase 4.9): the version the file must still have when written, checked under the folder's lock
    // (game::write_save_guarded); none = autosaves (their stream is this session's own).
    bool start_save_job(const std::filesystem::path& file, game::SaveKind kind, const std::string& name, std::string& error,
                        std::optional<game::FileVersion> expect = std::nullopt);
    void poll_write_job(bool wait = false);
    [[nodiscard]] bool busy_saving() const { return write_job_.has_value() || pending_.kind != PendingKind::None; }
    sim::SaveMeta save_meta(game::SaveKind kind, const std::string& name);

    std::vector<game::ScenarioInfo> scenarios_;
    int scenario_index_ = 0;
    std::optional<world::Campaign> scenario_preview_;  // nations of the chosen scenario when it is not the loaded one
    std::string chosen_tag_;  // "" = observe the world
    std::string menu_notice_;
    std::vector<game::CreditRow> credits_;
    int encyclopedia_tab_ = 0;
    std::string encyclopedia_tag_;
    bool fullscreen_ = false;
    bool vsync_ = true;

    // Heraldry (docs/heraldry.md): registry, symbol of each state by tag (cached
    // with the anchors) and textures, decoded on first use only.
    std::optional<heraldry::Registry> heraldry_;
    std::map<std::string, game::CardSymbol> state_symbols_;
    // ED-3.4: the catalogue original compositions are drawn from, and the heraldic record's revision last shown (a change
    // of any state's identity refreshes the symbols, the map's emblems and the national panel).
    std::optional<heraldry::Catalog> heraldry_catalog_;
    std::uint64_t heraldry_revision_ = 0;
    void refresh_state_symbols();
    void sync_heraldry();
    struct EmblemTexture {
        gl::GLuint texture = 0;
        int width = 0, height = 0;
        bool failed = false;  // missing or unreadable: never retried, the placeholder is shown
    };
    std::map<std::string, EmblemTexture> emblem_textures_;  // by file
    int emblem_loads_left_ = 0;  // decodes allowed in this frame (no hitch when many appear at once)
    bool emblems_pending_ = false;  // some emblem waited for a later frame (screenshots settle first)
    // Texture of an image, decoded now if the frame budget allows (always when `urgent`); null if not available.
    const EmblemTexture* emblem_texture(const std::string& file, bool urgent);
    // Phase 2.12.1: what stands for a state wherever its symbol is shown: the texture of its documented symbol, or its
    // provisional mark (game::provisional_mark, in its map colour) when it has none or its image cannot be loaded.
    // Null only while a documented symbol waits for its decode (the caller shows the state's colour for that frame).
    // `provisional` says which of the two it is.
    const EmblemTexture* state_mark(const std::string& tag, bool urgent, bool* provisional = nullptr);
    const EmblemTexture* provisional_texture(const std::string& tag);
    // Phase 2.12.2: the light plate an emblem or a seal of dark lines is drawn on (alpha 0 for arms, flags, the provisional mark).
    [[nodiscard]] ui::Rgba symbol_plate(const std::string& tag) const;
    std::map<std::string, EmblemTexture> provisional_textures_;  // by nation tag; drawn by the code, never on disk
    bool show_emblems_ = true;  // key C
    bool show_occupation_ = true;  // hatch of occupied provinces (script "occupation on|off")
    bool wide_lines_ = true;  // the wide lines of the map (script "widelines", measurements only)

    // --- strategic interface (hud_ui.cpp, docs/interface.md) ---------------------
    // The map fills the window; around it the top bar (the governed state's
    // indicators, date, time), the left bar (the state's panels, the journal) and
    // the minimap. The national panel slides in from the right only when
    // something is selected. Every clickable part is a HudHit of this frame.
    enum class HudIcon { Coin, Scales, Debt, Banner, Swords, War, Crown, People, Seal, Book, Gear, Flag, Mountain, Shield, Legend, Home, Help, Temple, Chart };
    struct HudHit {
        game::ScreenBox box;  // drawable pixels
        std::function<void()> action;
        std::string title, tooltip;
    };
    game::HudLayout hud_;
    std::vector<HudHit> hud_hits_;
    std::vector<game::ScreenBox> hud_blockers_;  // fixed parts drawn this frame: no map click or hover under them
    // Panels drawn this frame (journal, army, war, help, debug, legends): their own clicks first, and the
    // empty areas never reach the map (U14, phase 2.2b).
    std::vector<game::ScreenBox> panel_blockers_;
    struct Tooltip {
        std::string title, text;
    };
    std::optional<Tooltip> tooltip_;  // shown last, over everything
    void layout_frame_hud();
    void draw_hud_tooltip();
    void draw_ornate_frame(const game::ScreenBox& box, render::Rgba fill, float scale);
    void draw_hud_icon(HudIcon icon, float cx, float cy, float size, render::Rgba color);
    void hud_hit(const game::ScreenBox& box, std::function<void()> action, std::string title, std::string tooltip = {});
    bool hud_click(float window_x, float window_y);  // true when a part of the interface used the click
    [[nodiscard]] bool over_hud(float x, float y) const;  // drawable pixels
    [[nodiscard]] bool over_panel(float x, float y) const;  // drawable pixels
    void refresh_offscreen_maps();  // minimap and the panel's map, before the frame's map
    void open_nation_panel(const std::string& tag, const std::string& tab);
    void open_player_panel(const std::string& tab);  // the left bar: the governed state's panel on a tab
    [[nodiscard]] std::optional<std::uint32_t> nation_province(const std::string& tag) const;  // its capital, or a province it holds
    bool build_card(game::StateCard& card, const game::StateSelection& sel);

    // --- the HUD's chrome with the interface components (phase 2.5, hud_ui.cpp) ---------------------------------
    // Top bar, navigation column, minimap and its controls, messages and toasts are ui::Context elements: one scale
    // (the player's), one router, one focus order. The minimap's image is still the offscreen texture.
    void draw_chrome();          // bar, column, minimap: the Hud layer, drawn at once under the native panels
    void draw_top_bar();
    void draw_bar_state(float right_limit);  // the left and the middle of the bar
    void draw_navigation();
    void draw_minimap_chrome();
    void draw_messages();        // the preview under the bar's envelope (Overlay layer)
    void draw_toast_area();      // Overlay layer
    void toggle_messages();
    void toast(const std::string& text, ui::ToastSeverity severity, const std::string& action = {}, const std::string& action_label = {});
    void run_hud_action(const std::string& action);  // a toast's or a menu entry's action
    struct PlayerView {  // what the bar and the column show of the state played; rebuilt at most every 2 s
        std::string player;
        std::vector<std::string> tabs;  // the tabs its panel has
        std::string ruler;              // "Doge Francesco Foscari"; "" when unknown
        Uint64 built_at = 0;
        std::size_t log_size = 0;
    };
    PlayerView player_view_;
    const PlayerView& player_view(bool fresh = false);
    game::ChromeLayout chrome_{};    // logical units, this frame
    struct StateNameDraw {  // a line of a state's name, written after the armies (atlas_ui.cpp)
        const render::FontAtlas* font;
        std::string text;
        float x, baseline, size, tracking;
        render::Rgba color, halo;
    };
    std::vector<StateNameDraw> state_name_draws_;
    struct HudReport {  // what the chrome showed in the last frame (script "hud status")
        std::string identity;
        std::vector<std::string> inline_indicators, overflow_indicators;
        std::vector<std::string> rail;  // "Governo: on", "Società: off (reason)"
    };
    HudReport hud_report_;
    void draw_state_names();
    game::ScreenBox identity_emblem_{0, 0, 0, 0};  // logical units: the emblem in the bar, drawn after the chrome
    game::MessageInbox inbox_;
    ui::ToastQueue toasts_;
    bool messages_open_ = false;
    bool journal_was_open_ = false;  // the last frame's, for the one-panel rule below 1600 units
    std::uint64_t game_session_ = 0;  // another game, another inbox (new_game_session)
    void new_game_session();
    double chrome_cpu_ms_ = 0, messages_cpu_ms_ = 0, toasts_cpu_ms_ = 0, player_view_ms_ = 0;  // script "bench"
    gl::GLuint minimap_texture_ = 0;
    bool minimap_dirty_ = true;
    Uint64 minimap_rendered_at_ = 0;
    bool minimap_drag_ = false;
    void minimap_jump(float x, float y);  // drawable pixels inside the minimap
    gl::GLuint card_map_texture_ = 0;  // header of the national panel: the state's territory
    std::string card_map_key_;         // state and map mode it was drawn for
    game::PanelSlide panel_slide_;
    game::StateSelection card_shown_;  // what the panel shows (kept while it slides out)
    std::string card_tab_request_;     // a tab asked for by title, applied when the panel is next built
    std::string card_tab_title_;       // the tab shown in the last frame
    void reset_card_scroll();  // the national panel's page back to its top
    std::string card_confirm_action_, card_confirm_label_;  // an irreversible action waiting for its confirmation (phase 2.7)
    bool animations_ = true;  // Opzioni: "Animazioni dell'interfaccia"
    bool show_legend_ = false;       // the political legend (minimap button)
    bool show_mode_legend_ = true;   // the legend of the thematic and development maps (minimap button, phase 2.4)
    bool show_help_ = false;  // F1
    Uint64 hud_last_ticks_ = 0;

    // RmlUi prototype (rml_prototype.cpp, docs/rmlui-evaluation.md): off unless
    // asked for; while on, its top bar and national panel replace the native
    // top bar and state card. Everything else is unchanged.
    std::unique_ptr<RmlPrototype, RmlPrototypeDeleter> rml_;
    game::ScreenBox rml_panel_box_{0, 0, 0, 0};  // its national panel in the last frame (drawable pixels): map labels avoid it
    bool rml_start(std::string& error);
    void rml_stop();
    [[nodiscard]] bool rml_active() const;  // on, on the map, not editing
    [[nodiscard]] float rml_bar_height() const;
    void rml_action(const std::string& action);  // pause, speed:N, close
    bool rml_handle(const SDL_Event& event);     // true when the UI used the event
    [[nodiscard]] bool rml_over_ui() const;
    void rml_resize();
    void rml_frame();  // after the native HUD: the UI is drawn last
    [[nodiscard]] std::string rml_status() const;
    std::string rml_reload();
    bool rml_element_centre(const std::string& selector, float& x, float& y);  // window coordinates (scripts)

    // Interface components of phase 2.2b (src/ui, ui_components.cpp). The context lives with the map scene; what
    // it draws is replayed over the native HUD at the end of draw_hud. The national panel uses it with
    // --ui-components (or the script command "ui components on"); otherwise it draws nothing and takes nothing.
    ui::Theme ui_theme_;
    ui::Fonts ui_fonts_;
    ui::Icons ui_icons_;
    std::unique_ptr<ui::Context> ui_;
    // Keyboard commands (app/commands.cpp): what a key means, and the keys shown in tooltips.
    ui::Shortcuts shortcuts_;
    void run_command(const std::string& id);
    [[nodiscard]] std::string keys_hint(const std::string& command) const;  // "Tasto: Spazio."
    // display content scale × the player's interface scale (ui/scale.hpp); the components are laid out with it.
    ui::UiScale ui_scale_;
    ui::Ornament ornament_{};  // the frame of panels and modals (generated, ui/frame.hpp)
    double panel_cpu_ms_ = 0, ui_end_cpu_ms_ = 0;  // last frame: building and queueing the panel; replaying the components
    // Phase 2.9: the national panel's CPU time by part, last frame (script "bench" prints the means): the model
    // (build_state_card and each tab, from the simulation), the header (side panel, territory, tabs), the measuring
    // pass and the drawing pass of the page.
    struct PanelProfile {
        double base = 0, economy = 0, war = 0, diplomacy = 0, trade = 0, court = 0, politics = 0, symbol = 0, order = 0;
        double header = 0, measure = 0, draw = 0;
        [[nodiscard]] double model() const { return base + economy + war + diplomacy + trade + court + politics + symbol + order; }
    };
    PanelProfile panel_profile_;
    // Phase 2.9: the panel's model reused while the game has not changed (game::CardModelCache, key and age in
    // state_card.hpp); card_revision_ moves on every action the interface takes on the game. Script "card cache".
    game::StateCard card_model_;
    game::CardModelCache card_cache_;
    std::uint64_t card_revision_ = 0;
    bool card_cache_on_ = true;
    [[nodiscard]] game::CardModelKey card_model_key(const game::StateSelection& sel) const;
    // Phase 2.11: the model in parts (game::CardParts): the panel's, and the bar's view of the state played (which
    // needs only the tabs' titles: since 2.12 its base and the other parts' titles, card_part_titles). build_card stays
    // the whole model at once: "card check" compares the two.
    game::CardParts card_parts_, player_parts_;
    bool card_parts_on_ = true;
    std::uint64_t player_view_model_builds_ = 0;  // the panel's model the bar took its titles from  // false: script "card cache whole", the whole model as in 2.9–2.10 (measuring only)
    static constexpr std::uint64_t kPlayerViewMaxAgeNs = 2'000'000'000;
    bool build_card_part(game::CardParts& parts, game::CardPart part, const game::StateSelection& sel);
    // Phase 2.12: whether the rules a part (not the base) is built from are loaded; and the titles of the tabs the part
    // would add to the base in `parts`, without building them (the builders' own conditions, game::has_*_tab).
    [[nodiscard]] bool card_part_rules(game::CardPart part) const;
    [[nodiscard]] std::vector<std::string> card_part_titles(const game::CardParts& parts, game::CardPart part) const;
    // Rebuilds what is due (game::card_parts_due): the parts built, or -1 when the base cannot be built (no card).
    int refresh_card_parts(game::CardParts& parts, const game::StateSelection& sel, int visible, std::uint64_t max_age_ns, std::uint64_t hidden_max_age_ns);
    [[nodiscard]] game::StateCard compose_card(const game::CardParts& parts) const;
    void humanize_tabs(std::vector<game::CardTab>& tabs) const;
    // Phase 2.11: the trade routes the economy tab's supply-contract checks need (sim::can_sign_contract). Without them
    // each check rebuilt every route of the world (~1.5 ms each); here they are rebuilt only when the markets or the
    // links (ends, cost, open or closed) change: TradeRoutes::rebuild reads nothing else, so the result is the same.
    sim::TradeRoutes card_routes_;
    std::string card_routes_signature_;
    std::uint64_t card_routes_rebuilds_ = 0;
    [[nodiscard]] const sim::TradeRoutes* card_trade_routes();
    // Phase 2.11: the parts built in the last frame and their time (bench: how often, how long).
    int card_parts_built_frame_ = 0;
    double card_parts_ms_frame_ = 0;
    // Phase 2.8: the GPU's time of the frame (render/gpu_timer.hpp), and the parts of the national panel the benchmark
    // can leave undrawn to measure each one (script "bench skip"); never set in play.
    std::unique_ptr<render::GpuTimer> gpu_timer_;
    static constexpr int kSkipTerritory = 1, kSkipEmblem = 2, kSkipRelations = 4, kSkipCharts = 8, kSkipHud = 16, kSkipPage = 32;
    int bench_skip_ = 0;
    bool bench_clock_ = false;  // phase 2.11: "bench clock on": the calendar runs during the benches
    void load_ui();
    bool ui_handle(const SDL_Event& event);  // true when the interface takes the event
    // Phase 2.4: one input routing for the whole map scene. The native surfaces drawn this frame (bars, legends,
    // journal, panels) become areas of the router, under the components; an event over them goes to their handlers
    // and never to the map.
    void register_native_surfaces();
    void native_surface_event(const SDL_Event& event);
    std::uint64_t map_selections_ = 0;  // clicks that selected something on the map (script "ui probe-native")
    void ui_begin_frame();
    void ui_end_frame();
    // The national panel with the components: the same view model and actions as draw_state_card.
    void draw_state_card_ui();
    // Builds the card shown in the panel and its tab titles; false when there is nothing to show.
    bool prepare_state_card(game::StateCard& card, std::vector<std::string>& titles, int& tab);
    // A button of the national panel, by action id: the path of a click on the old panel.
    void run_card_button(const std::string& id);
    // Script support: the window coordinates of the centre of an element of the context, by id.
    bool ui_element_centre(const std::string& id, float& x, float& y) const;
};

}  // namespace aeternum::app
