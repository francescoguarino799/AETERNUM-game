// The application shell on screen (phase 2.3, docs/main-menu.md): the main menu, its pages, the pause over the game
// and the options shared by both. Everything is drawn with the interface components (src/ui: ui::Context, panels,
// buttons, modals, confirm, icons, the tokens and the one interface scale); which scene and which page is open is the
// shell's (shell.hpp). The background of the menu is the physical map of the game itself, drawn by the map renderer:
// no external picture.

#include <algorithm>
#include <cmath>
#include <ctime>
#include <fstream>
#include <iostream>
#include <numbers>
#include <sstream>

#include "app/application.hpp"
#include "app/version.hpp"
#include "game/politics.hpp"
#include "map/lod.hpp"
#include "sources/parse.hpp"
#include "ui/components.hpp"
#include "ui/layout.hpp"

namespace aeternum::app {

namespace {

std::string read_text(const std::filesystem::path& p) {
    std::ifstream in(p, std::ios::binary);
    std::ostringstream b;
    b << in.rdbuf();
    return b.str();
}

ui::Rect rect_of(const game::ScreenBox& b) { return ui::Rect{b.x0, b.y0, b.x1 - b.x0, b.y1 - b.y0}; }

// The options, by id: the rows of the page and of the script "menu option ROW DELTA" (the rows of the menu before
// phase 2.3 keep their numbers; 8, once the volume placeholder, is the interface scale).
// Phase 2.14: 9-16 the audio, 17 «Riduci animazioni» (the inverse of 7, which scripts of earlier phases use).
const char* const kOptionIds[] = {"display.mode",  "display.size", "display.vsync", "map.names",     "map.emblems",      "map.rivers",
                                  "game.autosave", "ui.animations", "ui.scale",     "audio.master",  "audio.music",      "audio.ui",
                                  "audio.game",    "audio.ambient", "audio.mute",   "audio.mute_music", "audio.mute_effects", "ui.reduce_motion",
                                  "game.autosave_every", "game.autosave_copies"};  // phase 4.4: 18-19

// Volumes: 0 to 100% in steps of 10, as a choice (arrows, Left and Right with the focus).
std::vector<std::string> volume_labels() {
    std::vector<std::string> out;
    for (int v = 0; v <= 100; v += 10) out.push_back(v == 0 ? "Muto (0%)" : std::to_string(v) + "%");
    return out;
}

std::vector<std::string> autosave_labels() {
    std::vector<std::string> out;
    for (const int m : autosave_choices()) out.push_back(m == 1 ? "Ogni mese" : m == 12 ? "Ogni anno" : m % 12 == 0 ? "Ogni " + std::to_string(m / 12) + " anni" : "Ogni " + std::to_string(m) + " mesi");
    return out;
}

std::vector<std::string> autosave_copy_labels() {
    std::vector<std::string> out;
    for (const int n : autosave_copy_choices()) out.push_back(std::to_string(n) + " copie");
    return out;
}

int index_of(const std::vector<int>& values, int v) {
    const auto it = std::find(values.begin(), values.end(), v);
    return it == values.end() ? -1 : static_cast<int>(it - values.begin());
}

// One entry of a menu column: icon and label, a gold mark and a raised surface on hover, focus and for the page
// that is open. True when activated.
bool column_entry(ui::Context& c, const std::string& id, std::string_view label, std::string_view icon, std::string_view description,
                  const ui::Rect& r, float alpha, bool selected, bool enabled = true, const std::string& reason = {}) {
    const ui::Theme& t = c.theme();
    const ui::Interaction in = c.interact(id, r, enabled);
    if (!enabled) alpha *= 0.55f;  // phase 2.13: an entry that cannot act now ("Continua" without a save): muted, still in the Tab order
    const bool lit = in.hovered || selected || (c.focus().visible() && c.focus().focused() == id);
    if (lit) {
        c.fill(r, t.color(selected ? "surface.secondary" : "button.secondary.hover", (selected ? 1.0f : 0.85f) * alpha), t.size("radius.control"));
        c.fill(ui::Rect{r.x, r.y + 8.0f, 3.0f, r.h - 16.0f}, t.color("accent.gold", alpha));
    }
    const float icon_size = t.size("icon.md"), pad = t.size("space.4");
    c.icon(icon, ui::Rect{r.x + pad, r.y + (r.h - icon_size) * 0.5f, icon_size, icon_size}, t.color(lit ? "text.gold" : "accent.gold", alpha));
    const float size = r.h >= 38.0f ? t.size("font.lg") : t.size("font.md");
    const float x = r.x + pad + icon_size + t.size("space.3");
    c.text(ui::Face::UiBold, size, c.ellipsize(ui::Face::UiBold, size, std::string(label), r.x + r.w - x - pad), x,
           c.centred_baseline(ui::Face::UiBold, size, r.y, r.h), t.color("text.primary", alpha));
    ui::focus_ring(c, id, r);
    ui::TooltipContent tip;
    tip.title = std::string(label);
    tip.text = std::string(description);
    if (!enabled) tip.reason = reason;
    c.tooltip(id, std::move(tip));
    return in.triggered();
}

// Up and Down move the shown focus one entry along the column (once per key, after the column is drawn).
template <class Entries>
void column_keys(ui::Context& c, const Entries& entries) {
    if (!c.focus().visible()) return;
    const int n = static_cast<int>(entries.size());
    for (int i = 0; i < n; ++i) {
        if (c.focus().focused() != entries[static_cast<std::size_t>(i)].id) continue;
        const int to = c.key(ui::Key::Down) ? std::min(i + 1, n - 1) : c.key(ui::Key::Up) ? std::max(i - 1, 0) : i;
        if (to != i) c.focus().set(std::string(entries[static_cast<std::size_t>(to)].id), true);
        return;
    }
}

}  // namespace

// --- assets, scenes, transitions ---------------------------------------------------------------

void Application::load_menu_assets() {
    geo::IssueLog log;
    links_ = game::load_project_links(options_.root / "data/config/links.json", log);
    for (const geo::Issue& issue : log.items()) std::cerr << "menu: " << issue.message << "\n";
    credits_ = game::parse_markdown_tables(read_text(options_.root / "THIRD_PARTY.md"));
    menu_camera_ = std::make_unique<map::Camera>(projection_->world_width(), projection_->min_y(), projection_->max_y());
    menu_camera_->set_viewport(camera_->viewport_width(), camera_->viewport_height());
}

void Application::open_menu() {
    std::cout << "menu opened" << (shell_.game_in_progress() ? " (game in progress)" : "") << std::endl;
    shell_.enter(Scene::Menu);
    menu_anim_.restart();
    menu_last_ticks_ = 0;
    dragging_ = false;
    menu_notice_.clear();
    if (ui_) ui_->focus().clear();
    refresh_saves();  // phase 2.13: "Continua" is on only with a save that loads
}

void Application::open_pause() {
    if (!shell_.open(Page::Pause)) return;
    std::cout << "pause: " << (sim_ ? sim::format_iso(sim_->state().date()) : std::string("-")) << ", calendar stopped" << std::endl;
    pause_notice_.clear();
    dragging_ = false;
    minimap_drag_ = false;
    cursor_on_map_ = false;
    tooltip_.reset();
}

void Application::resume_game() {
    shell_.resume();
    std::cout << "resumed: " << (sim_ ? sim::format_iso(sim_->state().date()) : std::string("-")) << std::endl;
}

void Application::abandon_game() {
    shell_.abandon();
    if (shell_.scene() != Scene::Menu) return;
    // The map of the game is left as it was; what was open on it closes. Nothing is saved and nothing is deleted.
    has_selection_ = false;
    close_state_card();
    journal_open_ = false;
    selected_army_ = 0;
    selected_battle_ = 0;
    selected_siege_.clear();
    clear_route_preview();
    notice_queue_.clear();
    clock_.set_paused(true);
    std::cout << "game abandoned: back to the main menu (saves untouched)" << std::endl;
    open_menu();
}

// Phase 4.9: a rename that no file holds yet is said before the game is left (it would be lost with it).
std::string Application::unsaved_rename_warning() const {
    return sim_ && campaign_name_unsaved_ ? " Il nuovo nome della campagna, «" + campaign_identity_.name + "», non è ancora in nessun salvataggio e andrà perso." : std::string();
}

// Phase 2.13: F5 updates the one quick save (quicksave.json; the previous one stays as quicksave.json.bak), F9 loads it.
bool Application::quick_save(std::string& message) {
    if (busy_saving()) {
        message = "Salvataggio rapido non riuscito: un altro salvataggio è in corso";
        return false;
    }
    std::string error;
    // Written on another thread: poll_write_job says when it is in place (a toast), the game goes on meanwhile.
    // Phase 4.9B: F5 replaces only the quick save this session knows (it loaded or wrote it, and its bytes are still
    // those). Any other one, another session's or one left by an earlier game, is asked about first; the write checks
    // the file again under the folder's lock, so a change in between is refused too.
    const std::filesystem::path quick = saves_dir_ / game::kQuickSaveFile;
    const game::FileVersion now = game::file_version(quick);
    const auto known = known_versions_.find(quick);
    if (now.exists && (known == known_versions_.end() || known->second != now || !now.readable)) {
        if (shell_.top() == Page::QuickLoadConfirm) shell_.back();
        if (shell_.scene() == Scene::Map && !shell_.is_open(Page::Pause)) open_pause();  // the question over the stopped game
        refresh_saves();
        quick_conflict_ = QuickConflict{now, known != known_versions_.end()};
        std::cout << "quick save: quicksave.json " << (known != known_versions_.end() ? "was changed by another session" : "is not known to this session")
                  << ": asked first, nothing written" << std::endl;
        message = "Salvataggio rapido in attesa di una scelta: il file esistente non è quello che questa sessione conosce";
        return false;
    }
    if (start_save_job(quick, game::SaveKind::Quick, "", error, now)) {
        message = "Salvataggio rapido in corso…";
        return true;
    }
    message = "Salvataggio rapido non riuscito: " + error;
    return false;
}

// --- phase 4.9B: leaving a game with unsaved changes, and the quick save of another session -------------------------

std::string Application::fresh_save_name() const {
    if (!sim_) return {};
    const world::Nation* n = campaign_ ? campaign_->nation(sim_->state().player) : nullptr;
    const std::string base = game::suggest_save_name(n ? n->name : std::string(), sim::format_iso(sim_->state().date()));
    // Phase 4.3: a suggestion never names a file that exists (a new save stays new); 4.4: only the player's own folder.
    std::vector<sim::SaveInfo> own;
    for (const sim::SaveInfo& s : saves_)
        if (s.path.parent_path() == saves_dir_) own.push_back(s);
    std::string name = base;
    std::error_code ec;
    for (int k = 2; k < 100 && (game::find_save_named(own, name) || std::filesystem::exists(game::save_path(saves_dir_, name), ec)); ++k)
        name = base + " (" + std::to_string(k) + ")";
    return name;
}

std::string Application::unsaved_changes() const {
    if (!sim_ || !shell_.game_in_progress() || sim_->state().player.empty()) return {};
    std::string out;
    if (sim_->checksum() != saved_checksum_)
        out = saved_date_.empty() ? "La partita è andata avanti e non è ancora in nessun salvataggio."
                                  : "La partita è andata avanti dall'ultimo salvataggio o caricamento (data di gioco " + saved_date_ + ").";
    if (campaign_name_unsaved_) out += (out.empty() ? "" : " ") + std::string("Il nuovo nome della campagna, «") + campaign_identity_.name + "», non è stato salvato.";
    return out;
}

bool Application::ask_exit(ExitIntent intent) {
    std::string changes = unsaved_changes();
    if (changes.empty()) return false;
    if (shell_.scene() == Scene::Start) open_menu();  // the question is drawn over the menu or over the pause
    if (shell_.scene() == Scene::Map) {
        if (shell_.top() == Page::QuickLoadConfirm) shell_.back();
        if (!shell_.is_open(Page::Pause)) open_pause();  // the calendar stops while the question is open
    }
    refresh_saves();
    exit_question_ = ExitQuestion{intent, std::move(changes), false, fresh_save_name()};
    std::cout << "exit: " << (intent == ExitIntent::Quit ? "quit" : "abandon") << " asked with unsaved changes: " << exit_question_->changes << std::endl;
    return true;
}

void Application::leave(ExitIntent intent) {
    exit_question_.reset();
    if (intent == ExitIntent::Quit) {
        std::cout << "exit: the program closes" << std::endl;
        running_ = false;
        return;
    }
    while (shell_.top() && shell_.top() != Page::Pause) shell_.back();  // the abandon question belongs over the pause
    if (shell_.open(Page::AbandonConfirm)) abandon_game();
}

void Application::draw_exit_question(ui::Context& c) {
    if (!exit_question_) return;
    ExitQuestion& q = *exit_question_;
    if (q.saving) {
        // The save ended without the program leaving and without poll_write_job's answer (refused before its write began,
        // e.g. the name taken meanwhile): the question is over and the reason said.
        if (pending_.kind == PendingKind::None && !write_job_) {
            exit_question_.reset();
            if (op_error_.empty()) {
                op_error_title_ = "Salvataggio non riuscito";
                op_error_ = (save_result_.empty() ? std::string("il salvataggio non è stato scritto.") : save_result_) +
                            " Il gioco non è stato chiuso: la partita è aperta com'era, niente è andato perso.";
            }
        }
        return;
    }
    if (pending_.kind != PendingKind::None || !op_error_.empty()) return;
    const bool quit = q.intent == ExitIntent::Quit;
    const std::string leave_label = quit ? "Esci senza salvare" : "Abbandona senza salvare";
    const std::string body = q.changes + " «Salva» scrive un nuovo salvataggio, «" + q.save_name + "», e " + (quit ? "chiude il gioco" : "torna al menu principale") +
                             " solo se la scrittura riesce; se non riesce resti nella partita e ti viene detto perché. «" + leave_label +
                             "» perde queste modifiche. «Annulla» torna alla partita com'è.";
    const ui::ConfirmResult r = ui::confirm(c, "exit.unsaved", "Ci sono modifiche non salvate", body, "Salva", "Annulla", false, leave_label);
    if (r == ui::ConfirmResult::Confirm) {
        std::cout << "exit: save first, as «" << q.save_name << "»" << std::endl;
        q.saving = true;
        request_save(q.save_name, false);
    } else if (r == ui::ConfirmResult::Extra) {
        std::cout << "exit: leaving without saving (chosen)" << std::endl;
        leave(q.intent);
    } else if (r == ui::ConfirmResult::Cancel) {
        std::cout << "exit: cancelled, the game stays as it is" << std::endl;
        exit_question_.reset();
    }
}

void Application::draw_quick_conflict(ui::Context& c) {
    if (!quick_conflict_ || exit_question_ || pending_.kind != PendingKind::None || !op_error_.empty()) return;
    const QuickConflict q = *quick_conflict_;
    std::string detail;
    for (const sim::SaveInfo& s : saves_) {
        if (s.path.parent_path() != saves_dir_ || game::utf8_path(s.path.filename()) != game::kQuickSaveFile || !s.loadable) continue;
        const sim::SaveMeta& m = s.meta;
        const auto d = sim::parse_date(m.game_date);
        detail = " Contiene: " + (m.campaign.name.empty() ? std::string() : m.campaign.name + ", ") + (m.player_name.empty() ? std::string("Osservatore") : m.player_name) +
                 ", data di gioco " + (m.game_date.empty() ? std::string("non disponibile") : d ? sim::format_it(*d) : m.game_date) + ", salvato il " +
                 game::local_time_label(m.saved_at) + (m.campaign.id == campaign_identity_.id ? " (questa campagna)." : " (un'altra campagna).");
    }
    const std::string body = std::string(q.known ? "Il salvataggio rapido («quicksave.json») è stato cambiato da un'altra sessione del gioco dopo che questa partita "
                                                   "l'aveva caricato o salvato."
                                                 : "Il salvataggio rapido («quicksave.json») non è stato scritto né caricato da questa sessione: può essere di "
                                                   "un'altra sessione del gioco aperta ora, o di una partita precedente.") +
                             detail +
                             " «Sovrascrivi comunque» lo sostituisce solo se nel frattempo non cambia ancora; il file di adesso resta come copia "
                             "«quicksave.json.bak». «Salva con un nuovo nome» apre la pagina Salva e non lo tocca. «Annulla» lo lascia com'è.";
    const ui::ConfirmResult r = ui::confirm(c, "quick.conflict", "Sostituire il salvataggio rapido?", body, "Sovrascrivi comunque", "Annulla", true, "Salva con un nuovo nome");
    if (r == ui::ConfirmResult::None) return;
    quick_conflict_.reset();
    pause_notice_.clear();  // "waiting for a choice" is over, whatever the choice

    if (r == ui::ConfirmResult::Confirm) {
        std::cout << "quick save: overwrite confirmed, checked again when written" << std::endl;
        if (std::string error; !start_save_job(saves_dir_ / game::kQuickSaveFile, game::SaveKind::Quick, "", error, q.version)) {
            op_error_title_ = "Salvataggio rapido non riuscito";
            op_error_ = error + ". Il salvataggio rapido è intatto.";
        }
    } else if (r == ui::ConfirmResult::Extra) {
        std::cout << "quick save: a new name instead (the Save page)" << std::endl;
        while (shell_.top() && shell_.top() != Page::Pause) shell_.back();
        if (shell_.open(Page::Save)) {
            refresh_saves();
            save_name_.clear();  // the suggestion: a new file
            save_result_.clear();
            pause_notice_.clear();
            c.focus().set("save.name", false);
        }
    } else {
        std::cout << "quick save: cancelled, quicksave.json left as it was" << std::endl;
        notify("Salvataggio rapido annullato: «quicksave.json» è rimasto com'era");
    }
}

void Application::step_simulation(double seconds) {
    // Phase 2.13: the time played, carried by the saves: the game scene, paused or not; not the menu.
    if (shell_.scene() == Scene::Map && shell_.game_in_progress() && seconds > 0) play_seconds_ += std::min(seconds, 1.0);
    // The calendar runs only in the game with nothing open over it: not behind the menu, not during the pause.
    if (!shell_.simulation_runs() || !sim_) return;
    const int days = clock_.due(seconds);
    if (days <= 0) return;
    const std::size_t log_from = sim_->state().log.size();
    apply_report(sim_->run(days));
    queue_notices(log_from);
    maybe_autosave();
}

void Application::menu_action(game::MenuAction action) {
    switch (action) {
        case game::MenuAction::NewGame: open_scenarios(true); break;  // phase 2.13: scenario, then nation, then game
        case game::MenuAction::Load: open_menu_page(Page::Load); break;
        case game::MenuAction::Continue: (void)continue_game(); break;
        case game::MenuAction::Scenarios: open_scenarios(false); break;
        case game::MenuAction::Options: open_menu_page(Page::Options); break;
        case game::MenuAction::Encyclopedia: open_menu_page(Page::Encyclopedia); break;
        case game::MenuAction::Credits: open_menu_page(Page::Credits); break;
        case game::MenuAction::Quit: open_menu_page(Page::QuitConfirm); break;
    }
}

void Application::open_menu_page(Page page) {
    if (shell_.top() == page) return;
    while (!shell_.pages().empty()) shell_.back();
    if (!shell_.open(page)) return;
    menu_notice_.clear();
    if (page == Page::Load) refresh_saves(), load_notice_.clear();
    if (ui_) ui_->states().forget("page.");  // a page opens at its top
}

// --- preferences ---------------------------------------------------------------------------------

void Application::load_preferences() {
    // Automated runs (screenshots, scripts, hidden windows, benchmarks) never touch the player's file.
    const bool automated = !options_.screenshot.empty() || !options_.editor_script.empty() || options_.hidden || options_.frames > 0;
    if (!options_.preferences.empty()) {
        prefs_path_ = options_.preferences;
    } else if (!options_.no_preferences && !automated) {
        if (char* pref = SDL_GetPrefPath("AETERNUM", "AETERNUM")) {
            prefs_path_ = std::filesystem::path(pref) / "preferences.json";
            SDL_free(pref);
        } else {
            prefs_status_ = std::string("Cartella delle preferenze non disponibile (") + SDL_GetError() + "): le opzioni valgono per questa sessione.";
        }
    } else {
        prefs_status_ = options_.no_preferences ? "Preferenze disattivate (--no-preferences): le opzioni valgono per questa sessione."
                                                : "Esecuzione automatica: le preferenze non vengono lette né scritte.";
    }
    if (!prefs_path_.empty()) {
        const PrefsLoad r = app::load_preferences(prefs_path_);
        prefs_ = r.prefs;
        prefs_writable_ = r.status != PrefsStatus::Newer;
        const char* what = r.status == PrefsStatus::Missing ? "not found, defaults"
                           : r.status == PrefsStatus::Loaded ? "loaded"
                           : r.status == PrefsStatus::Damaged ? "damaged, defaults"
                           : r.status == PrefsStatus::Newer ? "newer version, read only"
                                                            : "unreadable, defaults";
        std::cout << "preferences: " << prefs_path_.generic_string() << " (" << what << ")" << std::endl;
        for (const std::string& w : r.warnings) std::cout << "  " << w << "\n";
        if (!r.set_aside.empty()) std::cout << "  damaged file kept as " << r.set_aside.generic_string() << "\n";
        prefs_status_ = prefs_writable_ ? "Salvate in " + prefs_path_.generic_string()
                                        : "Il file delle preferenze è di una versione più recente: le modifiche valgono per questa sessione.";
        if (r.status == PrefsStatus::Damaged) prefs_status_ = "Il file delle preferenze era danneggiato: valori predefiniti. " + prefs_status_;
    }
    // What the command line gives wins for this run; the rest comes from the file (or the defaults).
    if (!options_.size_given) options_.width = prefs_.width, options_.height = prefs_.height;
    if (!options_.vsync_given) options_.vsync = prefs_.vsync;
    if (!options_.ui_scale_given) options_.ui_scale_percent = prefs_.ui_scale_percent;
    if (!options_.state_labels_given) options_.state_labels = prefs_.map_names;
    if (!options_.emblems_given) options_.emblems = prefs_.emblems;
    show_rivers_ = prefs_.rivers;
    animations_ = prefs_.animations;
}

void Application::save_preferences_now() {
    if (prefs_path_.empty() || !prefs_writable_) return;  // the status already says why
    if (const std::string e = save_preferences(prefs_path_, prefs_); !e.empty()) {
        prefs_status_ = "Opzioni non salvate: " + e;
        std::cerr << "preferences: " << e << "\n";
    } else {
        prefs_status_ = "Salvate in " + prefs_path_.generic_string();
    }
}

int Application::option_value(const std::string& id) const {
    if (id == "display.mode") return fullscreen_ ? 1 : 0;
    if (id == "display.size") {
        const auto& sizes = window_sizes();
        for (std::size_t i = 0; i < sizes.size(); ++i)
            if (sizes[i].width == options_.width && sizes[i].height == options_.height) return static_cast<int>(i);
        return -1;
    }
    if (id == "display.vsync") return vsync_ ? 1 : 0;
    if (id == "ui.scale") return index_of(ui_scale_choices(), static_cast<int>(std::lround(ui_scale_.user() * 100.0f)));
    if (id == "map.names") return options_.state_labels ? 1 : 0;
    if (id == "map.emblems") return show_emblems_ ? 1 : 0;
    if (id == "map.rivers") return show_rivers_ ? 1 : 0;
    if (id == "ui.animations") return animations_ ? 1 : 0;
    if (id == "ui.reduce_motion") return animations_ ? 0 : 1;
    if (id == "audio.master") return prefs_.volume_master / 10;
    if (id == "audio.music") return prefs_.volume_music / 10;
    if (id == "audio.ui") return prefs_.volume_ui / 10;
    if (id == "audio.game") return prefs_.volume_game / 10;
    if (id == "audio.ambient") return prefs_.volume_ambient / 10;
    if (id == "audio.mute") return prefs_.mute ? 1 : 0;
    if (id == "audio.mute_music") return prefs_.mute_music ? 1 : 0;
    if (id == "audio.mute_effects") return prefs_.mute_effects ? 1 : 0;
    if (id == "game.autosave") return prefs_.autosave ? 1 : 0;
    if (id == "game.autosave_every") return index_of(autosave_choices(), prefs_.autosave_months);
    if (id == "game.autosave_copies") return index_of(autosave_copy_choices(), prefs_.autosave_copies);
    return 0;
}

void Application::set_option(const std::string& id, int value) {
    const bool on = value != 0;
    if (id == "display.mode") {
        if (on != fullscreen_) {
            (void)SDL_SetWindowFullscreenMode(window_, nullptr);  // borderless on the desktop's mode: never a change of resolution
            if (SDL_SetWindowFullscreen(window_, on)) fullscreen_ = prefs_.fullscreen = on;
            else menu_notice_ = std::string("Schermo intero non disponibile: ") + SDL_GetError();
        }
    } else if (id == "display.size") {
        const auto& sizes = window_sizes();
        if (value < 0 || value >= static_cast<int>(sizes.size())) return;
        const WindowSize size = sizes[static_cast<std::size_t>(value)];
        options_.width = prefs_.width = size.width;
        options_.height = prefs_.height = size.height;
        if (!fullscreen_) {
            SDL_SetWindowSize(window_, size.width, size.height);
            SDL_SetWindowPosition(window_, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
        }
    } else if (id == "display.vsync") {
        if (SDL_GL_SetSwapInterval(on ? 1 : 0)) vsync_ = prefs_.vsync = on;
        else menu_notice_ = std::string("Sincronizzazione verticale non disponibile: ") + SDL_GetError();
    } else if (id == "ui.scale") {
        const auto& steps = ui_scale_choices();
        if (value < 0 || value >= static_cast<int>(steps.size())) return;
        prefs_.ui_scale_percent = steps[static_cast<std::size_t>(value)];
        ui_scale_.set_user(static_cast<float>(prefs_.ui_scale_percent) / 100.0f);
    } else if (id == "map.names") {
        options_.state_labels = prefs_.map_names = on;
    } else if (id == "map.emblems") {
        show_emblems_ = prefs_.emblems = on;
    } else if (id == "map.rivers") {
        show_rivers_ = prefs_.rivers = on;
    } else if (id == "ui.animations") {
        animations_ = prefs_.animations = on;
    } else if (id == "ui.reduce_motion") {  // phase 2.14: the same preference, said the other way
        animations_ = prefs_.animations = !on;
    } else if (id.starts_with("audio.")) {  // phase 2.14: into the mixer at once, during a game too
        const int percent = std::clamp(value, 0, 10) * 10;
        if (id == "audio.master") prefs_.volume_master = percent;
        else if (id == "audio.music") prefs_.volume_music = percent;
        else if (id == "audio.ui") prefs_.volume_ui = percent;
        else if (id == "audio.game") prefs_.volume_game = percent;
        else if (id == "audio.ambient") prefs_.volume_ambient = percent;
        else if (id == "audio.mute") prefs_.mute = on;
        else if (id == "audio.mute_music") prefs_.mute_music = on;
        else if (id == "audio.mute_effects") prefs_.mute_effects = on;
        else return;
        apply_audio_prefs();
        if (id != "audio.mute" && id != "audio.mute_music" && on) play_cue(id == "audio.game" ? "game.battle" : "ui.select");  // hear the new level
    } else if (id == "game.autosave") {
        prefs_.autosave = on;
    } else if (id == "game.autosave_every" || id == "game.autosave_copies") {  // phase 4.4: only values of the list
        const auto& values = id == "game.autosave_every" ? autosave_choices() : autosave_copy_choices();
        if (value < 0 || value >= static_cast<int>(values.size())) return;
        (id == "game.autosave_every" ? prefs_.autosave_months : prefs_.autosave_copies) = values[static_cast<std::size_t>(value)];
    } else {
        return;
    }
    std::cout << "option " << id << " = " << option_value(id) << std::endl;
    save_preferences_now();
}

// --- drawing: the main menu -------------------------------------------------------------------------

void Application::draw_menu_background() {
    // Europe and the Mediterranean, the stage of 1444, to the right of the column: about 64 degrees of longitude across
    // the window, drifting a few degrees east and west over a minute and a half (still with the animations off).
    const int vw = camera_->viewport_width(), vh = camera_->viewport_height();
    menu_camera_->set_viewport(vw, vh);
    const double unit_per_degree = projection_->forward({1.0, 0.0}).x - projection_->forward({0.0, 0.0}).x;
    const double ppu = static_cast<double>(vw) / (64.0 * unit_per_degree);
    menu_camera_->set_pixels_per_unit(ppu);
    const double drift = animations_ ? 3.0 * std::sin(menu_drift_ * 2.0 * std::numbers::pi / 90.0) : 0.0;
    geo::Vec2 centre = projection_->forward(geo::LonLat{17.0 + drift, 45.0});
    // The column covers the left of the window: the map's middle is the middle of what stays visible.
    const float title_w = ui_ ? ui_->text_width(ui::Face::HistoricCaps, 48.0f, "AETERNUM") : 0.0f;
    const float column_px = game::layout_menu_column(static_cast<float>(vw) / ui_scale_.effective(), static_cast<float>(vh) / ui_scale_.effective(),
                                                     game::kMenuEntries, title_w).column.x1 * ui_scale_.effective();
    centre.x -= static_cast<double>(column_px) * 0.5 / ppu;
    menu_camera_->set_center(centre);
    render::FrameOptions options;
    options.mode = render::MapMode::Physical;
    options.detail = map::choose_detail(ppu * unit_per_degree / static_cast<double>(pixel_scale_));
    options.show_rivers = true;
    options.show_sea_zones = false;
    options.show_occupation = false;
    renderer_->render(*menu_camera_, options);
}

void Application::draw_menu() {
    const Uint64 now = SDL_GetTicksNS();
    const double dt = menu_last_ticks_ == 0 ? 0.0 : std::min(static_cast<double>(now - menu_last_ticks_) / 1e9, 0.1);
    menu_last_ticks_ = now;
    menu_anim_.advance(dt);
    if (!animations_) menu_anim_.finish();
    menu_drift_ += dt;

    const int vw = camera_->viewport_width(), vh = camera_->viewport_height();
    prepare_scenario_preview();  // phase 2.13: the map of the scenario shown, rendered once, before the frame's drawing
    draw_menu_background();
    gl::Enable(gl::kBlend);
    gl::BlendFunc(gl::kSrcAlpha, gl::kOneMinusSrcAlpha);
    renderer_->begin_overlay(vw, vh);
    emblem_loads_left_ = 4;  // emblems of the encyclopedia: a few decodes per frame, as on the map
    if (ui_) {
        ui_begin_frame();
        draw_menu_ui();
        ui_end_frame();
    } else {
        ui_text("Interfaccia non disponibile: i file del tema o dei caratteri mancano (vedi il terminale).", 40.0f * pixel_scale_, 60.0f * pixel_scale_,
                18.0f * pixel_scale_, render::Rgba{242, 239, 230, 255});
    }
    renderer_->end_overlay();
}

void Application::draw_menu_ui() {
    ui::Context& c = *ui_;
    const ui::Theme& t = ui_theme_;
    const ui::Rect vp = c.viewport();
    const game::MenuColumnLayout l = game::layout_menu_column(vp.w, vp.h, game::kMenuEntries, c.text_width(ui::Face::HistoricCaps, 48.0f, "AETERNUM"));
    const float a = menu_anim_.intro;
    const std::optional<Page> top = shell_.top();

    // The map under a light veil, the column over it: the column reads first, the map stays a map.
    c.set_layer(ui::Layer::Hud);
    c.fill(vp, t.color("surface.primary", 0.42f));
    const ui::Rect column = rect_of(l.column);
    c.block("menu.column", column);
    c.fill(column, t.color("surface.primary", 0.95f * (0.4f + 0.6f * a)));
    c.fill(ui::Rect{column.x + column.w - 1.0f, 0, 1.0f, vp.h}, t.color("accent.gold", 0.7f * a));

    // Title, the line under it, a short rule.
    const ui::Rect title = rect_of(l.title);
    c.text(ui::Face::HistoricCaps, l.title_size, "AETERNUM", title.x, c.centred_baseline(ui::Face::HistoricCaps, l.title_size, title.y, title.h),
           t.color("text.gold", a));
    if (l.subtitle) {
        ui::label(c, rect_of(l.subtitle_box), "Grand strategy storico dal 1444",
                  ui::TextStyle{ui::Face::Ui, t.size("font.sm"), t.color("text.secondary", a), ui::Align::Start, false});
    }
    const float rule_y = l.entries.front().y0 - 18.0f;
    c.fill(ui::Rect{title.x, rule_y, 48.0f, 2.0f}, t.color("accent.gold", a));

    // The entries arrive one after the other, sliding in from the left edge of the column.
    const auto& entries = game::main_menu_entries();
    for (std::size_t i = 0; i < entries.size(); ++i) {
        const game::MenuEntry& e = entries[i];
        const float arrive = menu_anim_.arrival(i);
        ui::Rect r = rect_of(l.entries[i]);
        r.x -= (1.0f - arrive) * 18.0f;
        const bool selected = (e.action == game::MenuAction::Load && top == Page::Load) || (e.action == game::MenuAction::Options && top == Page::Options) ||
                              (e.action == game::MenuAction::Encyclopedia && top == Page::Encyclopedia) ||
                              (e.action == game::MenuAction::Credits && top == Page::Credits) ||
                              (e.action == game::MenuAction::Scenarios && top == Page::Scenarios && !scenarios_for_new_game_) ||
                              (e.action == game::MenuAction::NewGame && top == Page::Scenarios && scenarios_for_new_game_);
        bool enabled = pending_.kind == PendingKind::None;
        std::string reason = enabled ? std::string() : std::string("Un'operazione è in corso.");
        if (e.action == game::MenuAction::Continue && enabled && !game::continue_save(saves_)) {
            enabled = false;
            const bool checking = std::any_of(saves_.begin(), saves_.end(), [](const sim::SaveInfo& i) { return i.checking; });  // phase 4.4
            reason = checking ? "Verifica dei salvataggi in corso…" : saves_.empty() ? "Nessun salvataggio nella cartella." : "Nessun salvataggio valido: i file presenti non si possono caricare (vedi «Carica partita»).";
        }
        if (column_entry(c, std::string(e.id), e.label, e.icon, e.description, r, a * arrive, selected, enabled, reason) && enabled) menu_action(e.action);
    }
    column_keys(c, entries);

    // Footer: the version, then the project's links when configured.
    const ui::Rect footer = rect_of(l.footer);
    ui::label(c, ui::Rect{footer.x, footer.y + footer.h - 20.0f, footer.w, 20.0f}, std::string("Versione ") + kVersion,
              ui::TextStyle{ui::Face::Ui, t.size("font.xs"), t.color("text.secondary", a), ui::Align::Start, true});
    float lx = footer.x;
    for (const game::ProjectLink& link : links_) {
        const float w = c.text_width(ui::Face::UiBold, t.size("font.sm"), link.label) + t.size("space.2") * 2;
        ui::ButtonOptions o = ui::ButtonOptions::of(ui::ButtonStyle::Quiet);
        o.description = link.url;
        if (ui::button(c, "menu.link." + link.id, link.label, ui::Rect{lx - t.size("space.2"), footer.y, w, t.size("control.compact")}, o) &&
            !SDL_OpenURL(link.url.c_str()))
            std::cerr << "menu: cannot open " << link.url << "\n";
        lx += w + t.size("space.2");
    }

    // The page open from the column, or the question before quitting.
    // Phase 4.9B: with unsaved changes the quit page becomes the exit question (save, leave without saving, stay).
    if (top != Page::QuitConfirm && top != Page::AbandonConfirm) exit_page_checked_ = false;
    if (top == Page::QuitConfirm && !exit_page_checked_) {
        exit_page_checked_ = true;
        if (ask_exit(ExitIntent::Quit)) shell_.back();
    }
    if (top == Page::QuitConfirm && shell_.top() == Page::QuitConfirm) {
        const ui::ConfirmResult r =
            ui::confirm(c, "menu.quit", "Uscire da AETERNUM?",
                        shell_.game_in_progress() ? "La partita in corso non viene salvata all'uscita." + unsaved_rename_warning()
                                                  : "Il gioco si chiude. Le opzioni restano come le hai lasciate.",
                        "Esci", "Annulla");
        if (r == ui::ConfirmResult::Confirm) shell_.confirm_quit();
        else if (r == ui::ConfirmResult::Cancel) shell_.back();
    } else if (top) {
        c.set_layer(ui::Layer::Panel);
        draw_page(*top, rect_of(l.page), false);
        c.set_layer(ui::Layer::Hud);
    }
    if (top == Page::Load) draw_load_confirm(c);  // phase 4.3: the questions of the Load page (deleting) from the menu too
    draw_exit_question(c);
    draw_recovery(c);  // phase 4.4: after an interrupted session, once its check is done
    draw_op_error(c);  // phase 2.13: a failed load says its cause; an operation in progress covers everything
    draw_pending(c);
}

// --- drawing: the pause --------------------------------------------------------------------------------

void Application::draw_pause() {
    if (!ui_) return;
    ui::Context& c = *ui_;
    const ui::Theme& t = ui_theme_;
    const ui::Rect vp = c.viewport();
    const game::MenuColumnLayout l = game::layout_menu_column(vp.w, vp.h, game::kPauseEntries);
    const std::optional<Page> top = shell_.top();
    if (top == Page::QuickLoadConfirm) {  // phase 2.13: F9 over the map, without the pause
        const ui::ConfirmResult r = ui::confirm(c, "quickload", "Caricare il salvataggio rapido?",
                                                "La partita in corso viene sostituita dal salvataggio rapido (F5). I progressi non salvati andranno persi.",
                                                "Carica", "Annulla");
        if (r == ui::ConfirmResult::Confirm) {
            shell_.back();
            (void)quick_load();
        } else if (r == ui::ConfirmResult::Cancel) {
            shell_.back();
        }
        return;
    }
    // A tall window on the left, the map dimmed behind it: the same place and the same language as the main menu.
    const ui::Rect box{16.0f, 16.0f, l.column.x1 - 16.0f, std::max(0.0f, vp.h - 32.0f)};
    c.begin_modal("pause", box, "pause.resume");
    const ui::Rect title = rect_of(l.title);
    c.text(ui::Face::Historic, l.title_size, "Pausa", title.x, c.centred_baseline(ui::Face::Historic, l.title_size, title.y, title.h), t.color("text.gold"));
    if (l.subtitle && sim_) {
        const world::Nation* n = campaign_ ? campaign_->nation(sim_->state().player) : nullptr;
        ui::label(c, rect_of(l.subtitle_box), sim::format_it(sim_->state().date()) + " · " + (n ? n->name : std::string("Osservatore")),
                  ui::text_style(c, ui::Face::Ui, "font.sm", "text.secondary", ui::Align::Start, true), "pause.date");
    }
    c.fill(ui::Rect{title.x, l.entries.front().y0 - 18.0f, 48.0f, 2.0f}, t.color("accent.gold"));
    const auto& entries = game::pause_menu_entries();
    const bool own_layer = top == Page::Pause;  // the entries answer only while nothing is open over the pause
    for (std::size_t i = 0; i < entries.size(); ++i) {
        const game::PauseEntry& e = entries[i];
        const bool selected = (e.action == game::PauseAction::Options && top == Page::Options) || (e.action == game::PauseAction::Abandon && top == Page::AbandonConfirm);
        if (!column_entry(c, std::string(e.id), e.label, e.icon, e.description, rect_of(l.entries[i]), 1.0f, selected) || !own_layer) continue;
        switch (e.action) {
            case game::PauseAction::Resume: resume_game(); break;
            case game::PauseAction::Save:  // phase 2.13: the Save page, with a name
                if (shell_.open(Page::Save)) {
                    refresh_saves();
                    save_name_.clear();
                    save_result_.clear();
                    pause_notice_.clear();
                    c.focus().set("save.name", false);
                }
                break;
            case game::PauseAction::Load:
                if (shell_.open(Page::Load)) {
                    refresh_saves();
                    pause_notice_.clear();
                    load_notice_.clear();
                }
                break;
            case game::PauseAction::Options: shell_.open(Page::Options); break;
            case game::PauseAction::Abandon: shell_.open(Page::AbandonConfirm); break;
        }
    }
    if (own_layer) column_keys(c, entries);
    // The outcome of "Salva", under the entries, in the colour of success or failure (and in words).
    if (!pause_notice_.empty()) {
        const ui::Rect below{l.entries.back().x0 + t.size("space.4"), l.entries.back().y1 + t.size("space.3"), l.entries.back().x1 - l.entries.back().x0 - t.size("space.4") * 2,
                             60.0f};
        (void)ui::paragraph(c, below, pause_notice_, ui::text_style(c, ui::Face::Ui, "font.sm", pause_notice_ok_ ? "status.success" : "status.danger"));
    }
    ui::label(c, rect_of(l.footer), "Esc: riprendi la partita", ui::text_style(c, ui::Face::Ui, "font.xs", "text.secondary"));
    if (own_layer && c.escape_for("pause")) resume_game();
    c.end_modal();

    if (top == Page::Options || top == Page::Save || top == Page::Load) {
        draw_page(*top, rect_of(l.page), true);
    } else if (top == Page::AbandonConfirm && !exit_page_checked_ && (exit_page_checked_ = true) && ask_exit(ExitIntent::Abandon)) {
        shell_.back();  // phase 4.9B: unsaved changes: the exit question instead
    } else if (top == Page::AbandonConfirm) {
        const ui::ConfirmResult r = ui::confirm(c, "pause.abandon", "Abbandonare la partita?",
                                                "Vuoi davvero abbandonare questa partita e tornare al menu principale? Gli eventuali progressi non "
                                                "salvati andranno persi." + unsaved_rename_warning(),
                                                "Abbandona", "Annulla");
        if (r == ui::ConfirmResult::Confirm) abandon_game();
        else if (r == ui::ConfirmResult::Cancel) shell_.back();
    }
    // Phase 2.13: replacing a save is asked first; nothing changes on "Annulla".
    if (save_replace_confirm_ && top == Page::Save) {
        std::string detail;
        if (const auto i = game::find_save_named(saves_, save_replace_)) {
            const sim::SaveMeta& m = saves_[*i].meta;
            const auto d = sim::parse_date(m.game_date);
            // Phase 4.3: the file, the date it was saved and the date of its game, as the brief asks.
            detail = " (" + (m.player_name.empty() ? std::string("Osservatore") : m.player_name) + ", data di gioco " +
                     (m.game_date.empty() ? std::string("non disponibile") : d ? sim::format_it(*d) : m.game_date) + ", salvato il " +
                     game::local_time_label(m.saved_at) + ")";
        }
        // Phase 4.9: a file this session loaded or wrote, changed since by someone else (another session of the game).
        const auto known = known_versions_.find(game::save_path(saves_dir_, save_replace_));
        const bool changed = known != known_versions_.end() && known->second != save_replace_version_;
        const ui::ConfirmResult r = ui::confirm(c, "save.replace", "Sovrascrivere «" + save_replace_ + "»?",
                                                (changed ? std::string("Attenzione: questo file è stato cambiato da un'altra sessione del gioco dopo che questa "
                                                                       "partita l'aveva caricato o salvato. ")
                                                         : std::string()) +
                                                    "Il file «" + save_replace_ + ".json»" + detail +
                                                    " verrà sostituito: il suo contenuto diventa la partita in corso. Il file precedente resta come copia «" +
                                                    save_replace_ + ".json.bak» fino al prossimo salvataggio con questo nome.",
                                                changed ? "Sovrascrivi comunque" : "Sovrascrivi", "Annulla");
        if (r == ui::ConfirmResult::Confirm) {
            save_replace_confirm_ = false;
            request_save(save_replace_, true, save_replace_version_);
        } else if (r == ui::ConfirmResult::Cancel) {
            save_replace_confirm_ = false;
            save_result_ = "Nessun file sovrascritto.";
            save_result_ok_ = true;
        }
    }
    if (top == Page::Load) draw_load_confirm(c);
    if (top != Page::QuitConfirm && top != Page::AbandonConfirm) exit_page_checked_ = false;
    draw_quick_conflict(c);
    draw_exit_question(c);
}

// --- the pages ------------------------------------------------------------------------------------------

void Application::draw_page(Page page, const ui::Rect& r, bool modal) {
    ui::Context& c = *ui_;
    const ui::Theme& t = ui_theme_;
    const std::string id = std::string("page.") + page_name(page);
    const char* title = page == Page::Options        ? "Opzioni"
                        : page == Page::Load         ? "Carica partita"
                        : page == Page::Encyclopedia ? "Enciclopedia"
                        : page == Page::Scenarios    ? (scenarios_for_new_game_ ? "Nuova partita · scenario" : "Scenari")
                        : page == Page::Save         ? "Salva la partita"
                                                     : "Crediti";
    ui::Rect inner;
    if (modal) {  // over the pause: a window of its own, Esc goes back to the pause
        c.begin_modal(id, r, page == Page::Save ? "save.name" : "");  // phase 2.14: the Save page opens with its name field ready to type
        inner = ui::inset(r, ui::Insets::all(t.size("space.4")));
        const float size = t.size("font.xl");
        const ui::Rect band = ui::take_top(inner, c.line_height(ui::Face::Historic, size, "title") + t.size("space.1"), t.size("space.2"));
        ui::label(c, band, title, ui::TextStyle{ui::Face::Historic, size, t.color("text.gold"), ui::Align::Start, false});
        c.fill(ui::Rect{band.x, band.y + band.h, band.w, t.size("border.hairline")}, t.color("line.subtle"));
    } else {
        // Phase 4.3: opaque under the panel. In a small window the page covers the menu's column, which showed through it.
        c.fill(r, t.color("surface.primary"), t.size("radius.panel"));
        inner = ui::panel(c, id, r, title);
    }
    // "Indietro" at the bottom, where the eye ends: back to where the page was opened from.
    const ui::Rect actions = ui::take_bottom(inner, t.size("control.standard"), t.size("space.3"));
    ui::ButtonOptions back = ui::ButtonOptions::of(ui::ButtonStyle::Secondary);
    back.icon = "nav.back";
    back.description = shell_.scene() == Scene::Map ? "Torna alla pausa." : "Torna al menu principale.";
    back.command = "Esc";
    // Label, icon, the button's padding and gap, and a little air: the glyphs are measured at the baked pixel size.
    const float bw = c.text_width(ui::Face::UiBold, t.size("font.md"), "Indietro") + t.size("icon.md") + t.size("space.3") * 2 + t.size("space.2") + 8.0f;
    bool go_back = ui::button(c, "page.back", "Indietro", ui::Rect{actions.x, actions.y, bw, actions.h}, back);
    if (!menu_notice_.empty()) {
        ui::label(c, ui::Rect{actions.x + bw + t.size("space.4"), actions.y, actions.w - bw - t.size("space.4"), actions.h}, menu_notice_,
                  ui::text_style(c, ui::Face::Ui, "font.sm", "status.warning"), "page.notice");
    }
    switch (page) {
        case Page::Options: draw_options_page(inner); break;
        case Page::Load: draw_load_page(inner); break;
        case Page::Scenarios: draw_scenarios_page(inner); break;
        case Page::Save: draw_save_page(inner); break;
        case Page::Encyclopedia: draw_encyclopedia_page(inner); break;
        case Page::Credits: draw_credits_page(inner); break;
        default: break;
    }
    if (!modal) c.appear(id, r, "surface.primary", 0.16f);  // phase 2.14: a page of the menu comes in (its window over the pause does as a modal)
    if (modal) {
        if (c.escape_for(id)) go_back = true;
        c.end_modal();
    }
    if (go_back && shell_.top() == page && !save_replace_confirm_ && load_confirm_.empty() && delete_confirm_.empty() && pending_.kind == PendingKind::None) {
        shell_.back();
        menu_notice_.clear();
    }
}

void Application::draw_options_page(const ui::Rect& area) {
    ui::Context& c = *ui_;
    const ui::Theme& t = ui_theme_;
    struct Row {
        const char* id;
        const char* label;
        std::string note;
        bool toggle;
        std::vector<std::string> values;  // a choice
        bool enabled;
        std::string reason;  // why it is off
    };
    const auto on_off = [](const char* id, const char* label, std::string note) { return Row{id, label, std::move(note), true, {}, true, {}}; };
    const auto one_of = [](const char* id, const char* label, std::string note, std::vector<std::string> values, bool enabled = true,
                           std::string reason = {}) { return Row{id, label, std::move(note), false, std::move(values), enabled, std::move(reason)}; };
    struct Section {
        const char* title;
        std::vector<Row> rows;
    };
    std::vector<std::string> sizes;
    for (const WindowSize& s : window_sizes()) sizes.push_back(std::to_string(s.width) + " × " + std::to_string(s.height));
    std::vector<std::string> scales;
    for (const int p : ui_scale_choices()) scales.push_back(std::to_string(p) + "%");
    const bool custom_size = option_value("display.size") < 0;
    if (custom_size) sizes.insert(sizes.begin(), std::to_string(options_.width) + " × " + std::to_string(options_.height));
    const char* const fullscreen_note = "A schermo intero vale la risoluzione dello schermo.";
    const std::vector<Section> sections = {
        {"Schermo",
         {one_of("display.mode", "Modalità", "", {"Finestra", "Schermo intero"}),
          one_of("display.size", "Dimensione della finestra", fullscreen_ ? fullscreen_note : "", sizes, !fullscreen_, fullscreen_note),
          on_off("display.vsync", "Sincronizzazione verticale", "Un'immagine per ogni aggiornamento dello schermo.")}},
        {"Interfaccia",
         {one_of("ui.scale", "Scala dell'interfaccia", "Testi, pulsanti e pannelli; la densità dello schermo la moltiplica.", scales),
          on_off("map.names", "Nomi degli Stati sulla mappa", ""),
          on_off("map.emblems", "Stemmi accanto ai nomi", "Il tasto C li mostra o li nasconde per la sessione."),
          on_off("map.rivers", "Fiumi", "Il tasto R li mostra o li nasconde per la sessione."),
          on_off("ui.reduce_motion", "Riduci animazioni",
                 "Niente scorrimenti, dissolvenze, cursori lampeggianti né mappa dello sfondo in movimento; i cambiamenti di stato si vedono subito.")}},
        {"Audio",
         {one_of("audio.master", "Volume generale", audio_.available() ? "Dispositivo: " + audio_.status() + "." : "Audio non disponibile: " + audio_.status() + ". Il gioco funziona allo stesso modo.", volume_labels()),
          one_of("audio.ui", "Effetti dell'interfaccia", "Pulsanti, finestre, conferme, notifiche, salvataggi.", volume_labels()),
          one_of("audio.game", "Effetti di gioco", "Battaglie, assedi, diplomazia ed eventi dello Stato giocato.", volume_labels()),
          one_of("audio.music", "Musica", audio_.music_tracks() == 0 ? "Nessuna traccia: il progetto non ha ancora musiche con una licenza adatta." : "", volume_labels()),
          one_of("audio.ambient", "Ambiente", "Nessun suono d'ambiente per ora: il volume vale per quelli che verranno.", volume_labels()),
          on_off("audio.mute", "Silenzia tutto", "Ogni suono ha anche un messaggio scritto: senza audio non si perde nulla."),
          on_off("audio.mute_music", "Silenzia la musica", ""),
          on_off("audio.mute_effects", "Silenzia gli effetti", "Interfaccia, gioco e ambiente.")}},
        {"Partita",
         {on_off("game.autosave", "Salvataggio automatico",
                 "Nella cartella «autosaves», separata dai salvataggi con nome, a date del calendario di gioco. Un nuovo file sostituisce il più vecchio solo dopo essere stato scritto e ricaricato con successo."),
          one_of("game.autosave_every", "Frequenza", "", autosave_labels(), prefs_.autosave, "Salvataggio automatico disattivato."),
          one_of("game.autosave_copies", "Copie conservate", "Per ogni partita; i salvataggi con nome non vengono mai toccati.", autosave_copy_labels(), prefs_.autosave,
                 "Salvataggio automatico disattivato.")}},
    };
    // Nothing is cut: notes and the status wrap, and a row grows to hold its note (measured at the width the view will
    // have with its scroll bar, as the drawing wraps).
    const ui::TextStyle note_style = ui::text_style(c, ui::Face::Ui, "font.sm", "text.secondary");
    const ui::TextStyle status_style = ui::text_style(c, ui::Face::Ui, "font.sm", prefs_writable_ && !prefs_path_.empty() ? "text.secondary" : "status.warning");
    const std::string intro = "Le modifiche hanno effetto subito; nessuna richiede di riavviare il gioco.";
    const float head_h = c.line_height(ui::Face::UiBold, t.size("font.lg"), "title") + t.size("space.2");
    const float lh = c.line_height(ui::Face::Ui, t.size("font.md"));
    const auto layout_w = [&](float view_w) {
        const float control_w = std::min(280.0f, view_w * 0.45f);
        return std::pair{control_w, view_w - control_w - t.size("space.4")};
    };
    const auto row_height = [&](const Row& row, float label_w) {
        const float note = row.note.empty() ? 0.0f : ui::paragraph_height(c, label_w, row.note, note_style);
        return std::max(52.0f, lh + note + t.size("space.2") * 2);
    };
    const float measure_w = ui::scroll_view_width(area.w);
    float content = ui::paragraph_height(c, measure_w, intro, note_style) + ui::paragraph_height(c, measure_w, prefs_status_, status_style) + t.size("space.3") * 2;
    for (const Section& s : sections) {
        content += head_h + t.size("space.4");
        for (const Row& row : s.rows) content += row_height(row, layout_w(measure_w).second);
    }
    const ui::Scroll scroll = ui::begin_scroll(c, "page.options.scroll", area, content);
    const ui::Rect view = scroll.view;
    float y = view.y - scroll.offset;
    // Changes are applied at once and saved: say where, or why not, and that nothing waits for a restart.
    y += ui::paragraph(c, ui::Rect{view.x, y, view.w, view.h}, intro, note_style);
    y += ui::paragraph(c, ui::Rect{view.x, y, view.w, view.h}, prefs_status_, status_style) + t.size("space.3") * 2;
    const auto [control_w, label_w] = layout_w(view.w);
    for (const Section& s : sections) {
        ui::label(c, ui::Rect{view.x, y, view.w, head_h - t.size("space.2")}, s.title, ui::text_style(c, ui::Face::UiBold, "font.lg", "text.gold"));
        y += head_h;
        for (const Row& row : s.rows) {
            const float ch = t.size("control.standard");
            const float row_h = row_height(row, label_w);
            const float note_h = row.note.empty() ? 0.0f : ui::paragraph_height(c, label_w, row.note, note_style);
            const float text_top = y + (row_h - (lh + note_h)) * 0.5f;
            ui::label(c, ui::Rect{view.x, text_top, label_w, lh}, row.label, ui::text_style(c, ui::Face::Ui, "font.md", row.enabled ? "text.primary" : "text.disabled"));
            if (!row.note.empty()) (void)ui::paragraph(c, ui::Rect{view.x, text_top + lh, label_w, note_h}, row.note, note_style);
            const ui::Rect control{view.x + view.w - control_w, y + (row_h - ch) * 0.5f, control_w, ch};
            const std::string cid = std::string("opt.") + row.id;
            if (row.toggle) {
                bool v = option_value(row.id) != 0;
                if (ui::toggle(c, cid, control, v, row.enabled, row.reason)) set_option(row.id, v ? 1 : 0);
            } else {
                int index = option_value(row.id);
                const int offset = std::string_view(row.id) == "display.size" && custom_size ? 1 : 0;
                int shown = index + offset;
                if (ui::choice(c, cid, control, row.values, shown, row.enabled, row.reason)) set_option(row.id, shown - offset);
            }
            c.fill(ui::Rect{view.x, y + row_h - 1.0f, view.w, 1.0f}, t.color("line.subtle", 0.6f));
            y += row_h;
        }
        y += t.size("space.4");
    }
    ui::end_scroll(c, scroll);
}

void Application::draw_encyclopedia_page(const ui::Rect& area) {
    ui::Context& c = *ui_;
    const ui::Theme& t = ui_theme_;
    ui::Rect body = area;
    const std::size_t states = campaign_ ? campaign_->nations.size() : 0;
    const ui::TabBarResult tabs = ui::tab_bar(c, "page.encyclopedia.tabs", std::vector<std::string>{"Stati (" + std::to_string(states) + ")", "Fonti dei dati"},
                                              encyclopedia_tab_, ui::take_top(body, t.size("control.standard"), t.size("space.3")), "Altre");
    if (tabs.clicked >= 0) encyclopedia_tab_ = tabs.clicked;
    encyclopedia_tab_ = std::clamp(encyclopedia_tab_, 0, 1);
    const ui::TextStyle text = ui::text_style(c, ui::Face::Ui, "font.md", "text.primary");
    const ui::TextStyle secondary = ui::text_style(c, ui::Face::Ui, "font.sm", "text.secondary");
    if (encyclopedia_tab_ == 1) {  // the sources of the data, from data/sources/registry.json
        if (!registry_) {
            geo::IssueLog log;
            registry_ = sources::load_registry(options_.root / "data/sources/registry.json", log);
        }
        if (!registry_) {
            (void)ui::paragraph(c, body, "Il registro delle fonti (data/sources/registry.json) non si legge.", text);
            return;
        }
        const float w = ui::scroll_view_width(body.w);
        const auto line_of = [](const sources::Source& src) {
            const std::string usage = src.usage == sources::Usage::InUse ? "in uso" : (src.usage == sources::Usage::Excluded ? "esclusa" : "candidata");
            return src.license.name + " · " + usage + " · revisione: " + std::string(sources::to_string(src.review.status));
        };
        float content = 0;
        for (const sources::Source& src : registry_->sources)
            content += ui::paragraph_height(c, w, src.title, text) + ui::paragraph_height(c, w, line_of(src), secondary) + t.size("space.3");
        const ui::Scroll s = ui::begin_scroll(c, "page.encyclopedia.sources", body, content);
        float y = s.view.y - s.offset;
        for (const sources::Source& src : registry_->sources) {
            const float h1 = ui::paragraph_height(c, s.view.w, src.title, text), h2 = ui::paragraph_height(c, s.view.w, line_of(src), secondary);
            if (y + h1 + h2 >= s.view.y && y <= s.view.y + s.view.h) {
                (void)ui::paragraph(c, ui::Rect{s.view.x, y, s.view.w, h1}, src.title, text);
                (void)ui::paragraph(c, ui::Rect{s.view.x, y + h1, s.view.w, h2}, line_of(src), secondary);
            }
            y += h1 + h2 + t.size("space.3");
        }
        ui::end_scroll(c, s);
        return;
    }
    // The states of the loaded scenario: the list on the left, the entry on the right.
    if (!campaign_) {
        (void)ui::paragraph(c, body, campaign_warning_.empty() ? std::string("Nessuno scenario caricato.") : "Nessuno scenario caricato: " + campaign_warning_, text);
        return;
    }
    std::vector<const world::Nation*> nations;
    for (const world::Nation& n : campaign_->nations) nations.push_back(&n);
    std::sort(nations.begin(), nations.end(), [](const world::Nation* a, const world::Nation* b) { return a->name < b->name; });
    if (encyclopedia_tag_.empty() && !nations.empty()) encyclopedia_tag_ = nations.front()->tag;
    const float list_w = std::clamp(body.w * 0.32f, 200.0f, 300.0f);
    const ui::Rect list_box = ui::take_left(body, list_w, t.size("space.6"));
    c.fill(list_box, t.color("surface.sunken"), t.size("radius.control"));
    ui::list(c, "page.encyclopedia.states", list_box, static_cast<int>(nations.size()), 32.0f, [&](int i, const ui::Rect& row) {
        const world::Nation* n = nations[static_cast<std::size_t>(i)];
        const std::string id = "encyclopedia.state." + n->tag;
        const bool on = n->tag == encyclopedia_tag_;
        const ui::Interaction in = c.interact(id, row);
        if (on || in.hovered) c.fill(row, t.color(on ? "surface.secondary" : "surface.raised"));
        if (on) c.fill(ui::Rect{row.x, row.y + 4.0f, 3.0f, row.h - 8.0f}, t.color("accent.gold"));
        const float text_w = row.w - t.size("space.3") * 2;
        ui::label(c, ui::Rect{row.x + t.size("space.3"), row.y, text_w, row.h}, n->name, ui::text_style(c, ui::Face::Ui, "font.md", on ? "text.gold" : "text.primary"));
        if (c.ellipsize(ui::Face::Ui, t.size("font.md"), n->name, text_w) != n->name) c.tooltip(id, n->name);  // a cut name, whole on hover
        ui::focus_ring(c, id, row);
        if (in.triggered()) encyclopedia_tag_ = n->tag;
    });
    const world::Nation* n = campaign_->nation(encyclopedia_tag_);
    if (!n) return;
    // The entry: the emblem, the name (IM FELL), the kind of state, then the documented facts.
    const game::CardSymbol sym = game::card_symbol(heraldry_ ? &*heraldry_ : nullptr, n->entity_id);
    const float emblem = 84.0f;
    if (const EmblemTexture* tex = state_mark(n->tag, true)) {  // phase 2.12.1: or the provisional mark (the line beside the name says why)
        const heraldry::Fit f = heraldry::fit_image(tex->width, tex->height, emblem, emblem);
        if (const ui::Rgba plate = symbol_plate(n->tag); plate.a > 0)  // phase 2.12.2
            c.fill(ui::Rect{body.x + (emblem - f.width) * 0.5f, body.y + (emblem - f.height) * 0.5f, f.width, f.height}, plate);
        c.image(tex->texture, ui::Rect{body.x + (emblem - f.width) * 0.5f, body.y + (emblem - f.height) * 0.5f, f.width, f.height});
    } else {  // no documented symbol: the place it would take, empty (the line beside the name says why)
        c.frame(ui::Rect{body.x + 8.0f, body.y + 4.0f, emblem - 16.0f, emblem - 8.0f}, t.size("border.hairline"), t.color("line.subtle"), t.size("radius.control"));
    }
    const float hx = body.x + emblem + t.size("space.4"), hw = body.w - emblem - t.size("space.4");
    float hy = body.y;
    hy += ui::paragraph(c, ui::Rect{hx, hy, hw, 200.0f}, n->name, ui::text_style(c, ui::Face::Historic, "font.xl", "text.gold"));
    hy += ui::paragraph(c, ui::Rect{hx, hy, hw, 60.0f}, game::entity_type_label(n->entity_type) + (n->government.empty() ? "" : " · " + n->government), secondary);
    (void)ui::paragraph(c, ui::Rect{hx, hy, hw, 60.0f}, sym.caption + " · " + sym.status,
                        ui::text_style(c, ui::Face::Ui, "font.sm", sym.present ? "text.secondary" : "status.warning"));
    ui::Rect facts{body.x, std::max(body.y + emblem, hy + 24.0f) + t.size("space.4"), body.w, 0};
    facts.h = std::max(0.0f, body.y + body.h - facts.y);
    const auto join = [](const std::vector<std::string>& v) {
        std::string out;
        for (const std::string& x : v) out += (out.empty() ? "" : ", ") + x;
        return out;
    };
    const std::vector<std::pair<std::string, std::string>> rows = {
        {"Sovrano", n->ruler},
        {"Capitale", n->capital_name},
        {"Esistenza", n->start_date.empty() && n->end_date.empty() ? std::string{} : n->start_date + " – " + n->end_date},
        {"Religione", join(n->religions)},
        {"Cultura", join(n->cultures)},
        {"Descrizione", n->notes},
        {"Fonti", n->sources.empty() ? std::string{} : n->sources.front()},
        {"Verifica", "bozza: nessun dato di questa voce è stato rivisto da una persona"},
    };
    const float label_w = 140.0f, value_w = std::max(0.0f, ui::scroll_view_width(facts.w) - label_w);
    float content = 0;
    for (const auto& [label, value] : rows)
        if (!value.empty()) content += ui::paragraph_height(c, value_w, value, text) + t.size("space.2");
    const ui::Scroll s = ui::begin_scroll(c, "page.encyclopedia.entry", facts, content);
    float y = s.view.y - s.offset;
    for (const auto& [label, value] : rows) {
        if (value.empty()) continue;
        const float h = ui::paragraph_height(c, value_w, value, text);
        ui::label(c, ui::Rect{s.view.x, y, label_w - t.size("space.3"), c.line_height(ui::Face::Ui, t.size("font.md"))}, label,
                  ui::text_style(c, ui::Face::Ui, "font.sm", "text.gold"));
        (void)ui::paragraph(c, ui::Rect{s.view.x + label_w, y, value_w, h}, value, text);
        y += h + t.size("space.2");
    }
    ui::end_scroll(c, s);
}

void Application::draw_credits_page(const ui::Rect& area) {
    ui::Context& c = *ui_;
    const ui::Theme& t = ui_theme_;
    struct Line {
        std::string text;
        bool heading;
    };
    std::vector<Line> lines;
    lines.push_back({"AETERNUM", true});
    lines.push_back({std::string("Versione ") + kVersion + " · grand strategy storico open source · licenza MIT (file LICENSE).", false});
    lines.push_back({"Collaboratori", true});
    lines.push_back({"Il repository non contiene ancora un elenco dei collaboratori: nessun nome viene mostrato finché non esiste.", false});
    std::string section;
    for (const game::CreditRow& r : credits_) {
        if (r.cells.size() < 3) continue;
        if (r.section != section) {
            section = r.section;
            lines.push_back({section, true});
        }
        lines.push_back({r.cells[0] + " — " + r.cells[1] + " — " + r.cells[2], false});
    }
    if (!registry_) {
        geo::IssueLog log;
        registry_ = sources::load_registry(options_.root / "data/sources/registry.json", log);
    }
    if (registry_) {
        lines.push_back({"Fonti dei dati in uso", true});
        for (const sources::Source& src : registry_->sources)
            if (src.usage == sources::Usage::InUse) lines.push_back({src.title + " — " + src.license.name, false});
    }
    if (heraldry_) {
        std::size_t images = 0;
        for (const auto& [id, rec] : heraldry_->records) images += rec.symbols.size();
        lines.push_back({"Immagini araldiche", true});
        lines.push_back({std::to_string(images) + " immagini da Wikimedia Commons: autore, file d'origine e licenza di ciascuna in assets/heraldry/ATTRIBUTION.md.", false});
    }
    lines.push_back({"Sfondo del menu", true});
    lines.push_back({"La mappa fisica del gioco, disegnata dai dati geografici del progetto (vedi «Fonti dei dati in uso»): nessuna immagine esterna.", false});
    lines.push_back({"Icone", true});
    lines.push_back({"Lucide 0.460.0, licenza ISC (assets/ui/icons/LICENSE-lucide.txt).", false});

    const ui::TextStyle head = ui::text_style(c, ui::Face::UiBold, "font.lg", "text.gold");
    const ui::TextStyle body = ui::text_style(c, ui::Face::Ui, "font.md", "text.primary");
    const float w = std::min(ui::scroll_view_width(area.w), 760.0f);
    float content = 0;
    for (const Line& l : lines) content += ui::paragraph_height(c, w, l.text, l.heading ? head : body) + (l.heading ? t.size("space.4") : t.size("space.1"));
    const ui::Scroll s = ui::begin_scroll(c, "page.credits.scroll", area, content);
    float y = s.view.y - s.offset;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        const Line& l = lines[i];
        if (l.heading && i > 0) y += t.size("space.3");
        const float h = ui::paragraph_height(c, w, l.text, l.heading ? head : body);
        if (y + h >= s.view.y && y <= s.view.y + s.view.h) (void)ui::paragraph(c, ui::Rect{s.view.x, y, w, h}, l.text, l.heading ? head : body);
        y += h + (l.heading ? t.size("space.1") : t.size("space.1"));
    }
    ui::end_scroll(c, s);
}

// --- scenario and campaign ----------------------------------------------------------------------

void Application::select_scenario(int index) {
    if (scenarios_.empty()) return;
    scenario_index_ = std::clamp(index, 0, static_cast<int>(scenarios_.size()) - 1);
    const std::string& id = scenarios_[static_cast<std::size_t>(scenario_index_)].id;
    scenario_preview_.reset();
    if (id != options_.campaign || !campaign_) {  // only to list its states; loading happens on "Inizia"
        geo::IssueLog log;
        scenario_preview_ = world::load_campaign(options_.root / "data/campaigns" / id / "campaign.json", log);
    }
    chosen_tag_.clear();
}

bool Application::start_campaign(const game::CountrySelection* selection) {
    if (scenarios_.empty()) {
        menu_notice_ = "Nessuno scenario disponibile.";
        return false;
    }
    const std::string id = scenarios_[static_cast<std::size_t>(scenario_index_)].id;
    // Always a fresh simulation from the scenario file: the same loader as at
    // start, validation against the world map included.
    if (std::string error; !load_campaign_data(id, error, selection)) {
        menu_notice_ = "Scenario non caricato: " + error;
        return false;
    }
    scenario_preview_.reset();
    has_selection_ = false;
    close_state_card();
    apply_mode(render::MapMode::Political);  // rebuilds holders, borders, labels and colours for this campaign
    if (!selection) {
        sim_->state().player = campaign_->nation(chosen_tag_) ? chosen_tag_ : std::string{};  // else set in the candidate
        // Phase 4.8: the same campaign, now with the state chosen in the menu (its id was made by load_campaign_data).
        const std::string id_made = campaign_identity_.id;
        campaign_start_.nation = sim_->state().player;
        const world::Nation* n = campaign_->nation(campaign_start_.nation);
        campaign_start_.nation_name = n ? n->name : std::string();
        campaign_identity_ = game::new_campaign(campaign_start_);
        campaign_identity_.id = id_made;
        campaign_identity_.name = game::unique_campaign_name(campaign_identity_.name, id_made, saves_);
    }
    const std::string& player = sim_->state().player;
    shell_.start_game();
    camera_->fit_world();
    camera_->set_center(geo::Vec2{10.0, 25.0});
    if (const world::Nation* n = campaign_->nation(player)) {
        for (const world::ProvinceRecord& p : world_->provinces) {
            if (p.id != n->capital) continue;
            camera_->set_pixels_per_unit(36.0 * pixel_scale_);
            camera_->set_center(projection_->forward(p.label_point));  // the panel stays closed: the map first
            break;
        }
    }
    play_seconds_ = 0;  // phase 2.13: a new game, a new count
    saved_checksum_ = sim_->checksum();  // phase 4.9B: a game just started has nothing to lose yet
    saved_date_.clear();
    std::cout << "campaign started: " << id << (player.empty() ? std::string(" (observer)") : " as " + player) << "\n";
    return true;
}

// --- events --------------------------------------------------------------------------------------

bool Application::menu_handle(const SDL_Event& event) {
    if (event.type != SDL_EVENT_KEY_DOWN) return false;
    const SDL_Keycode key = event.key.key;
    if (key == SDLK_ESCAPE || key == SDLK_BACKSPACE) {  // closes the page; on the bare menu, asks before quitting
        if (shell_.top()) menu_notice_.clear();
        if (shell_.top() != Page::QuitConfirm) shell_.back();
        return true;
    }
    // The first arrow or Tab-less Enter shows the focus on the first entry: from there the components take the keys.
    if ((key == SDLK_DOWN || key == SDLK_UP || key == SDLK_RETURN || key == SDLK_KP_ENTER) && ui_ && !shell_.top()) {
        const auto& entries = game::main_menu_entries();
        ui_->focus().set(std::string(key == SDLK_UP ? entries.back().id : entries.front().id), true);
        return true;
    }
    return false;
}

bool Application::pause_handle(const SDL_Event& event) {
    if (event.type != SDL_EVENT_KEY_DOWN) return false;
    // The window of the pause takes every key once drawn; before that (the frame it opens in) Esc and F10 resume.
    if (event.key.key == SDLK_ESCAPE || event.key.key == SDLK_F10) {
        if (shell_.top() == Page::Pause) resume_game();
        else shell_.back();
        return true;
    }
    return false;
}

// Editor-script commands of the shell (automation and screenshots, docs/main-menu.md):
//   scene menu|map · menu open NAME · menu focus N · menu activate · menu back · menu quit
//   menu scenario N · menu nation TAG|none · menu start · menu option ROW VALUE · menu tab N · menu entry TAG
//   menu scroll N · pause-menu open|resume|save|options|abandon|confirm|back · shell  ("pause on|off" is the clock)
bool Application::run_menu_command(const std::string& line, std::string& error) {
    std::istringstream words(line);
    std::string head, verb;
    words >> head;
    if (head == "shell") {
        std::cout << "  shell: " << shell_.describe() << ", calendar " << (shell_.simulation_runs() ? "running" : "stopped") << ", game "
                  << (shell_.game_in_progress() ? "in progress" : "none") << ", date " << (sim_ ? sim::format_iso(sim_->state().date()) : std::string("-"))
                  << std::endl;
        return true;
    }
    if (head == "catalog") {  // phase 4.6: the Scenarios page's catalog, driven and checked by scripts (any scene)
        std::string what, arg;
        words >> what;
        std::getline(words >> std::ws, arg);
        const auto ids = [&] {
            std::string out;
            for (const world::CatalogEntry* e : catalog_rows_) out += (out.empty() ? "" : ",") + e->id;
            return out;
        };
        if (what == "search") catalog_query_.text = arg == "-" ? std::string{} : arg, refresh_catalog_rows();
        else if (what == "sort") catalog_sort_ = arg == "name" ? 1 : 0, refresh_catalog_rows();
        else if (what == "period") catalog_period_ = std::atoi(arg.c_str()), refresh_catalog_rows();
        else if (what == "filter") catalog_filter_ = std::atoi(arg.c_str()), refresh_catalog_rows();
        else if (what == "select") {
            if (!catalog_.find(arg)) return error = "catalog select: no scenario " + arg, false;
            catalog_select(arg);
        } else if (what == "expect-rows") {
            if (ids() != arg) return error = "catalog expect-rows: " + ids() + ", expected " + arg, false;
        } else if (what == "expect-card") {  // ID TECHNICAL|PLAYABILITY words, as the card says them
            const world::CatalogEntry* e = catalog_.find(catalog_selected_);
            const std::string got = e ? e->id + " " + std::string(world::technical_label(e->technical)) + "|" + std::string(world::playability_label(e->playability())) : "-";
            if (got != arg) return error = "catalog expect-card: " + got + ", expected " + arg, false;
        } else if (what == "expect-selection") {  // ID or none: what the choice handed to the next step
            const std::string got = scenario_selection_.empty() ? std::string("none") : scenario_selection_.id;
            if (got != arg) return error = "catalog expect-selection: " + got + ", expected " + arg, false;
        } else {
            return error = "catalog search|sort|period|filter|select|expect-rows|expect-card|expect-selection", false;
        }
        std::cout << "  catalog: rows " << ids() << ", card " << (catalog_selected_.empty() ? "-" : catalog_selected_) << ", selection "
                  << (scenario_selection_.empty() ? std::string("none") : scenario_selection_.id + " v" + std::to_string(scenario_selection_.data_version) + " " + scenario_selection_.start_date)
                  << std::endl;
        return true;
    }
    if (head == "audio") {  // phase 2.14: status | play ID | unplug | replug (SDL's own device events, sent as SDL sends them)
        words >> verb;
        if (verb == "play") {
            std::string id;
            words >> id;
            std::cout << "  audio play " << id << ": " << (audio_.play(id) ? "started" : "not started") << std::endl;
        } else if (verb == "unplug" || verb == "replug") {
            SDL_Event e{};
            e.type = verb == "unplug" ? SDL_EVENT_AUDIO_DEVICE_REMOVED : SDL_EVENT_AUDIO_DEVICE_ADDED;
            e.adevice.which = audio_.device_id();
            e.adevice.recording = false;
            handle(e);
        } else if (verb == "wait") {  // MS of real time: the device's thread mixes meanwhile
            int ms = 0;
            words >> ms;
            SDL_Delay(static_cast<Uint32>(std::max(0, ms)));
        } else if (verb != "status") {
            return error = "audio status|play ID|unplug|replug|wait MS", false;
        }
        std::cout << "  audio: " << (audio_.available() ? "available" : "not available") << " (" << audio_.status() << "), " << audio_.cues_loaded() << " sounds, "
                  << audio_.music_tracks() << " music tracks, " << audio_.mixer().active_voices() << " voices, " << audio_.mixer().frames_mixed() << " frames mixed" << std::endl;
        return true;
    }
    if (head == "hold-load" || head == "wait-load") {  // phase 2.14: a load in progress, for its screenshot; then its end
        if (head == "hold-load") {
            words >> verb;
            hold_load_ = verb == "on";
        } else {
            hold_load_ = false;
            if (load_job_) load_job_->result.wait();
            poll_load_job();
        }
        std::cout << "  " << head << ": load " << (load_job_ ? "in progress" : "none") << ", shell " << shell_.describe() << std::endl;
        return true;
    }
    if (head == "saves") {  // phase 2.13: the saves folder as the Load page lists it (problems included), and Continua's choice
        for (int i = 0; i < 3 && pending_.kind != PendingKind::None && !pending_.writing; ++i) frame();  // a save asked for starts
        poll_write_job(true);  // a save being written on another thread is waited for: the list is the folder's after it
        refresh_saves();
        const auto next = game::continue_save(saves_);
        std::cout << "  saves: " << saves_.size() << " in " << game::utf8_path(saves_dir_) << ", continue "
                  << (next ? game::utf8_path(saves_[*next].path.filename()) : std::string("off")) << std::endl;
        for (const sim::SaveInfo& s : saves_)
            std::cout << "    " << game::utf8_path(s.path.filename()) << ": "
                      << (s.loadable ? std::string("loadable, ") + game::save_kind_label(game::save_kind(s.meta)) + ", " + s.meta.player + " " + s.meta.game_date +
                                           (s.meta.migrated_from ? ", format " + std::to_string(s.meta.migrated_from) + " migrated" : ", format " + std::to_string(s.meta.format))
                                     : "NOT loadable: " + s.problem)
                      << " [" << game::save_compatibility(s).label << ", " << s.bytes << " bytes]"
                      << (s.loadable ? " campaign " + s.meta.campaign.id.substr(0, 8) + " \"" + s.meta.campaign.name + "\" " + game::campaign_status_label(s.meta.campaign.status) : std::string())
                      << std::endl;
        return true;
    }
    if (head == "scene") {
        words >> verb;
        if (verb == "menu") open_menu();
        else if (verb == "map") shell_.enter(Scene::Map);
        else return error = "scene menu|map", false;
        return true;
    }
    words >> verb;
    if (head == "pause-menu") {
        if (verb == "open") {
            if (shell_.scene() != Scene::Map || !shell_.game_in_progress()) return error = "pause-menu open: no game in progress on the map", false;
            open_pause();
        } else if (verb == "resume") {
            resume_game();
        } else if (verb == "save-page" || verb == "load-page") {  // phase 2.13
            if (!shell_.open(verb == "save-page" ? Page::Save : Page::Load)) return error = "pause-menu " + verb + ": open the pause first", false;
            refresh_saves();
            save_name_.clear();
            save_result_.clear();
        } else if (verb == "save") {
            if (!shell_.is_open(Page::Pause)) return error = "pause-menu save: the pause is not open", false;
            pause_notice_ok_ = quick_save(pause_notice_);
            notify(pause_notice_);
            std::cout << "  " << pause_notice_ << std::endl;
        } else if (verb == "options" || verb == "abandon") {
            if (!shell_.open(verb == "options" ? Page::Options : Page::AbandonConfirm)) return error = "pause-menu " + verb + ": open the pause first", false;
        } else if (verb == "confirm") {
            if (!shell_.is_open(Page::AbandonConfirm)) return error = "pause-menu confirm: the abandon question is not open", false;
            abandon_game();
        } else if (verb == "back") {
            shell_.back();
        } else {
            return error = "pause-menu open|resume|save|save-page|load-page|options|abandon|confirm|back", false;
        }
        return true;
    }
    // On the start screen the commands of the old "Nuova partita" page act on it.
    if (shell_.scene() == Scene::Start) {
        if (verb == "scenario") {
            int n = 0;
            words >> n;
            start_select_scenario(n);
        } else if (verb == "nation") {
            std::string tag;
            words >> tag;
            if (tag == "none") chosen_tag_.clear();
            else start_select_nation(tag, false);
        } else if (verb == "start") {
            if (!start_play()) return error = "menu start: " + start_notice_, false;
        } else if (verb == "back") {
            close_start_screen();
        } else {
            return error = "on the start screen: menu scenario|nation|start|back (or the 'start' commands)", false;
        }
        return true;
    }
    if (verb == "option") {  // also over the pause
        int row = 0, value = 1;
        words >> row >> value;
        if (row < 0 || row >= static_cast<int>(std::size(kOptionIds))) return error = "menu option ROW VALUE: row 0-19", false;
        set_option(kOptionIds[row], value);
        // A script has no event loop: the window's new size (fullscreen, size) reaches the game as the loop would bring it.
        SDL_SyncWindow(window_);
        for (SDL_Event e; SDL_PollEvent(&e);) handle(e);
        int pw = 0, ph = 0;
        SDL_GetWindowSizeInPixels(window_, &pw, &ph);
        std::cout << "  window: " << pw << "x" << ph << " pixels, fullscreen " << ((SDL_GetWindowFlags(window_) & SDL_WINDOW_FULLSCREEN) != 0 ? "yes" : "no")
                  << ", view " << camera_->viewport_width() << "x" << camera_->viewport_height() << std::endl;
        return true;
    }
    if (shell_.scene() != Scene::Menu) return error = "'menu' needs 'scene menu' first", false;
    const auto& entries = game::main_menu_entries();
    if (verb == "open") {
        std::string name;
        words >> name;
        if (name == "main") {
            while (!shell_.pages().empty()) shell_.back();
        } else if (name == "new_game") {  // the scripts' shortcut to the nations of the current scenario (the click goes through Scenari)
            while (!shell_.pages().empty()) shell_.back();
            open_start_screen();
        } else if (name == "load") {
            open_menu_page(Page::Load);
        } else if (name == "scenarios") {  // phase 2.13
            open_scenarios(false);
        } else if (name == "options") {
            open_menu_page(Page::Options);
        } else if (name == "encyclopedia") {
            open_menu_page(Page::Encyclopedia);
        } else if (name == "credits") {
            open_menu_page(Page::Credits);
        } else if (name == "quit") {
            open_menu_page(Page::QuitConfirm);
        } else {
            return error = "menu open main|new_game|load|scenarios|options|encyclopedia|credits|quit", false;
        }
    } else if (verb == "focus") {
        int n = 0;
        words >> n;
        if (n < 0 || n >= static_cast<int>(entries.size()) || !ui_) return error = "menu focus 0-7", false;
        ui_->focus().set(std::string(entries[static_cast<std::size_t>(n)].id), true);
    } else if (verb == "activate") {
        for (const game::MenuEntry& e : entries)
            if (ui_ && ui_->focus().focused() == e.id) menu_action(e.action);
    } else if (verb == "back") {
        shell_.back();
    } else if (verb == "quit") {
        shell_.confirm_quit();
        if (!shell_.quit_requested()) return error = "menu quit: the quit question is not open", false;
    } else if (verb == "scenario") {
        int n = 0;
        words >> n;
        select_scenario(n);
    } else if (verb == "nation") {
        std::string tag;
        words >> tag;
        chosen_tag_ = tag == "none" ? std::string{} : tag;
    } else if (verb == "start") {
        if (!start_campaign()) return error = "menu start: " + menu_notice_, false;
    } else if (verb == "tab") {
        words >> encyclopedia_tab_;
    } else if (verb == "entry") {
        words >> encyclopedia_tag_;
    } else if (verb == "scroll") {
        float rows = 0;
        words >> rows;
        if (ui_ && shell_.top()) {
            const char* scroll = shell_.top() == Page::Options ? "page.options.scroll" : shell_.top() == Page::Load ? "page.load.list"
                                 : shell_.top() == Page::Credits ? "page.credits.scroll" : encyclopedia_tab_ == 1 ? "page.encyclopedia.sources"
                                                                                             : "page.encyclopedia.states";
            ui_->state(scroll).scroll = rows * 32.0f;
        }
    } else {
        return error = "unknown menu command: " + verb, false;
    }
    return true;
}

}  // namespace aeternum::app
