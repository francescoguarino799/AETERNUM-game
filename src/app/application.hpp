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
#include "editor/reference.hpp"
#include "editor/session.hpp"
#include "sim/clock.hpp"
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
#include "game/cartography.hpp"
#include "render/font.hpp"
#include "game/map_query.hpp"
#include "game/political_map.hpp"
#include "game/state_card.hpp"
#include "game/politics.hpp"
#include "game/state_labels.hpp"
#include "game/army_sprites.hpp"
#include "game/start_screen.hpp"
#include "game/hud.hpp"
#include "game/miniatures.hpp"
#include "game/ruler_identity.hpp"
#include "game/thematic.hpp"
#include "geo/projection.hpp"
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
#include "render/miniature_renderer.hpp"
#include "sources/model.hpp"
#include "world/campaign.hpp"
#include "world/world_map.hpp"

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

    // --- main menu (menu_ui.cpp, docs/main-menu.md) ---------------------------
    // The game has three scenes in the same loop: the menu, the start screen
    // (start_ui.cpp: scenario and nation, opened by "Nuova Partita") and the map.
    enum class Scene { Menu, Start, Map };
    void open_menu();
    void load_menu_assets();
    void draw_menu();
    bool menu_handle(const SDL_Event& event);  // true when the menu used the event
    void menu_activate_page_row(int delta);   // Left/Right or Enter on the open page
    void draw_menu_icon(game::MenuIcon icon, float cx, float cy, float size, render::Rgba color);
    void draw_menu_logo(const game::MainMenuLayout& layout, float alpha);
    void draw_menu_page(const game::MainMenuLayout& layout, float alpha);
    void draw_page_options(const game::ScreenBox& box, float alpha);
    void draw_page_encyclopedia(const game::ScreenBox& box, float alpha);
    void draw_page_credits(const game::ScreenBox& box, float alpha);
    void draw_page_text(const game::ScreenBox& box, const std::vector<std::string>& paragraphs, float alpha);
    void draw_quit_dialog(float alpha);
    void draw_page_load(const game::ScreenBox& box, float alpha);
    void select_scenario(int index);
    bool start_campaign();  // Nuova partita: loads the scenario if needed and opens the map
    bool load_campaign_data(const std::string& id, std::string& error);
    void apply_option(int row, int delta);
    [[nodiscard]] std::vector<std::string> option_values(int row) const;
    [[nodiscard]] bool run_menu_command(const std::string& line, std::string& error);  // editor script: "menu ..."

    // --- atlas interface (atlas_ui.cpp) ------------------------------------
    void load_fonts();
    void update_borders();
    void draw_map_labels();
    void refresh_state_labels();  // after a change of holders: anchors of the state names
    void draw_frame();
    void draw_compass(float cx, float cy, float radius);
    void draw_debug_panel(float top);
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
    [[nodiscard]] std::vector<std::string> thematic_tooltip(std::uint32_t province) const;
    void draw_card_chart(const game::CardChart& chart, float x, float y, float w, float h);
    void draw_capitals();
    void draw_state_card(float top);
    // A state symbol in a box outside the card (menu, top bar); the placeholder when there is none.
    void draw_symbol_box(const game::CardSymbol& symbol, float x, float y, float w, float h, float alpha, render::Rgba line, bool labels);
    [[nodiscard]] bool on_state_card(float x, float y) const;  // window coordinates
    bool state_card_click(float x, float y);                    // true when the card used the click
    void close_state_card();
    void update_state_highlight();
    // Development tool: changes a holder in memory and refreshes only what it touches.
    bool change_owner(const std::string& province_id, const std::string& tag);
    [[nodiscard]] std::vector<std::string> selection_sources() const;  // F3: rule and sources of the selection
    [[nodiscard]] geo::Vec2 to_screen_near(geo::LonLat point, geo::LonLat near) const;
    void draw_help();
    // Text with the interface font (falls back to the debug font if missing).
    float ui_text(const std::string& text, float x, float baseline, float size, render::Rgba color, bool caps = false);
    [[nodiscard]] float ui_width(const std::string& text, float size, bool caps = false) const;

    Options options_;
    SDL_Window* window_ = nullptr;
    SDL_GLContext context_ = nullptr;
    std::unique_ptr<geo::Projection> projection_;
    std::optional<world::WorldMap> world_;
    // The campaign in play (docs/simulation.md): the simulation owns the state of
    // the world; campaign_ points at its political layer (null without a campaign).
    std::optional<sim::Simulation> sim_;
    world::Campaign* campaign_ = nullptr;
    void reset_campaign();
    // A game has been started by the player (Nuova partita, Carica partita, or the
    // map opened directly): the menu offers to go back to it. The campaign loaded
    // at start only for the map behind the menu is not a game.
    bool game_started_ = false;
    std::optional<sim::EconomyRules> economy_rules_;  // data/rules/economy.json
    std::optional<sim::CurrencyRules> currency_rules_;  // data/rules/currencies.json
    std::optional<sim::GoodsRules> goods_rules_;        // data/rules/goods.json
    std::optional<sim::TradeRules> trade_rules_;        // data/rules/trade.json
    std::optional<sim::MerchantRules> merchant_rules_;  // data/rules/merchants.json
    std::optional<sim::PolicyRules> policy_rules_;      // data/rules/trade_policy.json
    std::optional<sim::CrisisRules> crisis_rules_;      // data/rules/crises.json
    // Saved games (docs/simulation.md): F5, autosave, "Carica Partita".
    std::filesystem::path saves_dir_;
    std::vector<sim::SaveInfo> saves_;
    int autosave_index_ = 3;  // off, every month, every 6 months, every year
    std::uint64_t autosave_mark_ = 0;  // months_run at the last autosave
    bool save_game(const std::string& file_name, const std::string& label, std::string& error);
    bool load_game(const std::filesystem::path& file, std::string& error);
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
    float draw_journal(float top);  // returns the bottom of the journal
    // Armies (army_ui.cpp, docs/military.md). The land graph is built once from
    // world_ and shared with the simulation; a re-import rebuilds it in place.
    std::optional<sim::MilitaryRules> military_rules_;
    std::optional<sim::DiplomacyRules> diplomacy_rules_;  // data/rules/diplomacy.json
    std::shared_ptr<const sim::DynastyRules> dynasty_rules_;  // data/rules/dynasty.json + names.json
    std::optional<sim::PoliticsRules> politics_rules_;       // data/rules/politics.json + political_names.json
    std::string politics_focus_;                             // person or family selected in the "Politica" tab
    std::shared_ptr<sim::CourtEvents> court_events_;         // data/scripts/court.lua
    void install_systems();  // economy, armies, diplomacy and their AI, after the core rules
    std::shared_ptr<sim::MovementGraph> movement_graph_;
    std::uint64_t selected_army_ = 0;  // 0 = none
    std::string route_preview_to_;     // destination of the route shown, not yet ordered
    sim::PathResult route_preview_;
    std::vector<std::pair<game::ScreenBox, std::uint64_t>> army_boxes_;  // markers drawn this frame
    std::vector<std::pair<game::ScreenBox, std::string>> army_buttons_;  // panel buttons: action id, or "!" + why not
    bool army_panel_click(float window_x, float window_y);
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
    bool mini_gallery_ = false;  // F8, script "gallery on|off"
    game::ArmyAtlas army_atlas_;        // every figure of assets/armies/toen, drawing and mask
    gl::GLuint army_atlas_texture_ = 0;
    bool army_sprites_tried_ = false, army_sprites_ready_ = false;
    std::uint64_t army_hover_ = 0;
    std::map<std::uint64_t, std::size_t> army_group_size_;  // strategic standards: armies summed under the one a click picks
    float mouse_x_ = 0, mouse_y_ = 0;  // cursor, drawable pixels
    float draw_army_panel(float y);  // panel from height y (below the journal when open); returns its bottom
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
    game::ScreenBox card_box_{0, 0, 0, 0}, card_close_box_{0, 0, 0, 0};
    game::ScreenBox lens_box_{0, 0, 0, 0};  // the map-mode selector of the last frame (kept free of map labels)
    std::vector<game::ScreenBox> card_tab_boxes_;
    std::vector<std::pair<game::ScreenBox, std::string>> card_action_boxes_;  // buttons of the open tab, by action id
    bool card_drawn_ = false;
    game::ScreenBox legend_box_{0, 0, 0, 0};  // political legend, kept free of map labels
    std::vector<game::StateLabelAnchor> state_anchors_;  // cached, see refresh_state_labels
    std::vector<game::CapitalMarker> capital_markers_;   // cached with the anchors
    std::map<std::string, std::size_t> provinces_held_;  // provinces per holder tag, cached with the anchors
    std::vector<game::ScreenBox> label_boxes_;        // reused every frame
    std::vector<double> label_priority_;
    std::vector<game::ScreenBox> placed_label_boxes_;  // labels actually drawn this frame
    // Names of the rulers under the states' names (docs/rulers.md): where each was drawn this
    // frame, and the state whose ruler is under the cursor (its tooltip).
    std::vector<std::pair<game::ScreenBox, std::string>> ruler_label_boxes_;
    std::string ruler_hover_;
    std::map<std::string, float> label_width_cache_;    // width of a state name at size 100 (map font)

    // Main menu state (menu_ui.cpp).
    Scene scene_ = Scene::Menu;
    game::MainMenu menu_;
    game::MenuAnimation menu_anim_;
    Uint64 menu_last_ticks_ = 0;
    std::unique_ptr<render::FontAtlas> logo_font_;  // IM FELL English SC baked large for the title
    gl::GLuint menu_background_ = 0;
    int menu_background_w_ = 0, menu_background_h_ = 0;
    std::string menu_background_credit_;  // from assets/ui/main_menu/background.json
    std::vector<game::ProjectLink> links_;
    int link_hover_ = -1;
    // Clickable parts of the open page, rebuilt every frame (drawable pixels).
    struct MenuHit {
        game::ScreenBox box;
        std::function<void()> action;
    };
    std::vector<MenuHit> menu_hits_;

    // --- start screen (start_ui.cpp, docs/start-screen.md) ---------------------
    // The scenario shown is read from its file (start_preview_); campaign_ points
    // at it while the screen is open and back at the game when it closes.
    void open_start_screen();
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
    bool start_handle(const SDL_Event& event);
    void start_update_tooltip();
    std::optional<world::Campaign> start_preview_;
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

    int page_row_ = 0;     // keyboard row on the open page
    float page_scroll_ = 0;  // lists and credits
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
    int window_size_index_ = 1;  // 1366x768, 1600x900, 1920x1080

    // Heraldry (docs/heraldry.md): registry, symbol of each state by tag (cached
    // with the anchors) and textures, decoded on first use only.
    std::optional<heraldry::Registry> heraldry_;
    std::map<std::string, game::CardSymbol> state_symbols_;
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
    bool show_emblems_ = true;  // key C
    bool show_occupation_ = true;  // hatch of occupied provinces (script "occupation on|off")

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
    struct Tooltip {
        std::string title, text;
    };
    std::optional<Tooltip> tooltip_;  // shown last, over everything
    void layout_frame_hud();
    void draw_strategic_bar();
    void draw_rail();
    void draw_minimap();
    void draw_hud_tooltip();
    void draw_ornate_frame(const game::ScreenBox& box, render::Rgba fill, float scale);
    void draw_hud_icon(HudIcon icon, float cx, float cy, float size, render::Rgba color);
    void hud_hit(const game::ScreenBox& box, std::function<void()> action, std::string title, std::string tooltip = {});
    bool hud_click(float window_x, float window_y);  // true when a part of the interface used the click
    [[nodiscard]] bool over_hud(float x, float y) const;  // drawable pixels
    void refresh_offscreen_maps();  // minimap and the panel's map, before the frame's map
    void open_nation_panel(const std::string& tag, const std::string& tab);
    void open_player_panel(const std::string& tab);  // the left bar: the governed state's panel on a tab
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
    float card_scroll_ = 0;
    std::vector<std::pair<game::ScreenBox, std::string>> card_relation_boxes_;  // emblems of related states, by tag
    bool animations_ = true;  // Opzioni: "Animazioni dell'interfaccia"
    bool show_legend_ = false;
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
};

}  // namespace aeternum::app
