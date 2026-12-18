#include "app/application.hpp"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <iostream>
#include <sstream>

#include "app/commands.hpp"
#include "app/version.hpp"
#include "sim/ai.hpp"
#include "sim/economy.hpp"
#include "sim/experiment.hpp"
#include "sim/journal.hpp"
#include "sim/war_city.hpp"
#include "sim/war_crown.hpp"
#include "sim/war_peace.hpp"
#include "game/rebellion_card.hpp"
#include "game/seas.hpp"
#include "geodata/raster.hpp"
#include "map/lod.hpp"
#include "map/text.hpp"
#include "provinces/sha256.hpp"
#include "render/offscreen.hpp"
#include "world/scenario.hpp"
#include "world/world_map_io.hpp"
#include "ui/components.hpp"
#include "ui/sdl_input.hpp"

namespace aeternum::app {

namespace {

constexpr render::Rgba kPanel{20, 24, 26, 205};
constexpr render::Rgba kText{236, 230, 214, 255};
constexpr render::Rgba kTextDim{176, 172, 160, 255};
constexpr float kTextScale = 2.0f;

std::filesystem::path find_root(std::filesystem::path start) {
    for (std::filesystem::path dir = std::filesystem::absolute(start); !dir.empty(); dir = dir.parent_path()) {
        if (std::filesystem::exists(dir / "data/geo/sources.json")) return dir;
        if (dir == dir.parent_path()) break;
    }
    return {};
}

void* gl_proc(const char* name) { return reinterpret_cast<void*>(SDL_GL_GetProcAddress(name)); }

std::vector<render::Rgba> to_render(const std::vector<game::Rgba>& colors) {
    std::vector<render::Rgba> out;
    out.reserve(colors.size());
    for (const game::Rgba& c : colors) out.push_back(render::Rgba{c[0], c[1], c[2], c[3]});
    return out;
}

const char* mode_name(render::MapMode mode) {
    switch (mode) {
        case render::MapMode::Physical: return "Fisica";
        case render::MapMode::Political: return "Politica";
        case render::MapMode::Provinces: return "Province";
        case render::MapMode::Review: return "Revisione confini";
        case render::MapMode::Diagnostics: return "Diagnostica";
        case render::MapMode::Seas: return "Mari";
        case render::MapMode::Economy: return "Economia";
        case render::MapMode::Religion: return "Religione";
        case render::MapMode::Evolution: return "Evoluzione";
    }
    return "?";
}

}  // namespace

Application::Application(Options options) : options_(std::move(options)) {}

Application::~Application() {
    end_session();  // phase 4.4: the save in progress ends, the marker says the session closed regularly
    audio_.close();  // phase 2.14: the audio thread ends first, before anything it could reach
    // GL objects go while the context still exists: RmlUi, emblems, fonts, renderer.
    rml_stop();
    render::MapRenderer::destroy_texture(army_atlas_texture_);
    render::MapRenderer::destroy_texture(minimap_texture_);
    minis_.reset();  // meshes and shaders of the miniatures
    render::MapRenderer::destroy_texture(card_map_texture_);
    for (const auto& [file, t] : emblem_textures_) render::MapRenderer::destroy_texture(t.texture);
    for (const auto& [tag, t] : provisional_textures_) render::MapRenderer::destroy_texture(t.texture);
    ui_.reset();
    ui_fonts_.release();  // the atlases of the interface components
    render::MapRenderer::destroy_texture(ornament_.texture);
    gpu_timer_.reset();  // its queries (phase 2.8)
    renderer_.reset();  // GL objects go before the context
    map_font_.reset();
    ui_font_.reset();
    if (context_ != nullptr) SDL_GL_DestroyContext(context_);
    if (shell_.quit_requested()) std::cout << "AETERNUM: textures, fonts, renderer and OpenGL context released" << std::endl;
    if (window_ != nullptr) SDL_DestroyWindow(window_);
    SDL_Quit();
}

void Application::fail(const std::string& message) {
    std::cerr << "AETERNUM: " << message << "\n";
    if (options_.screenshot.empty() && !options_.hidden) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "AETERNUM", message.c_str(), window_);
    }
}

bool Application::load_data() {
    if (options_.root.empty()) {
        const char* base = SDL_GetBasePath();
        options_.root = find_root(base != nullptr ? std::filesystem::path(base) : std::filesystem::current_path());
        if (options_.root.empty()) options_.root = find_root(std::filesystem::current_path());
    }
    if (options_.root.empty()) {
        fail("Cannot find the data directory (data/geo/sources.json). Run from the repository or pass --root.");
        return false;
    }
    const std::filesystem::path cache = options_.root / "data/geo/build/world.aegeo";
    std::string error;
    world_ = world::read_world_map(cache, error);
    place_names_ = world_ ? game::PlaceNames(*world_) : game::PlaceNames{};
    if (world_) {
        // Non-critical: the game starts, the problems are listed.
        const std::vector<std::string> warnings = world::world_map_warnings(*world_);
        for (std::size_t k = 0; k < warnings.size() && k < 20; ++k) std::cout << "world map: " << warnings[k] << "\n";
        if (warnings.size() > 20) std::cout << "world map: " << warnings.size() - 20 << " further warnings\n";
        if (warnings.empty()) std::cout << "world map: load checks passed (" << world_->provinces.size() << " provinces)\n";
    }
    if (!world_) {
        fail("Cannot load the world map.\n" + error +
             "\n\nBuild it with:\n  scripts/fetch_natural_earth (download)\n  aeternum_import (import)");
        return false;
    }
    // The rules of the engine, as every tool reads them (sim/engine.hpp). A world with something missing still opens: it says so.
    engine_ = sim::load_engine_rules(options_.root);
    if (engine_.time) clock_ = sim::SimulationClock(*engine_.time);
    else std::cerr << "time: prototype speeds used\n";
    {
        geo::IssueLog theme_log;  // thematic maps (docs/cartography.md): without the rules they stay closed
        theme_rules_ = game::load_theme_rules(options_.root / "data/rules/map_modes.json", theme_log);
        for (const geo::Issue& issue : theme_log.items()) std::cerr << "map modes: " << issue.message << "\n";
    }
    // Armies (docs/military.md): the land graph built once from the map; E4.1: geography and season in the time of a march.
    movement_graph_ = sim::build_engine_graph(*world_, options_.root, engine_);
    std::cout << "movement graph: " << movement_graph_->vertex_count() << " land provinces, " << movement_graph_->edge_count() << " land links\n";
    for (const sim::EngineIssue& issue : engine_.issues) std::cerr << issue.component << " (" << issue.file << "): " << issue.message << "\n";
    // The map still works without a valid campaign: show it unowned.
    if (std::string campaign_error; !load_campaign_data(options_.campaign, campaign_error))
        campaign_warning_ = "Campagna non caricata: " + campaign_error;
    query_ = std::make_unique<game::MapQuery>(*world_);
    // Heraldry is not critical: without the registry every state shows the placeholder.
    geo::IssueLog heraldry_log;
    heraldry_ = heraldry::load_registry(options_.root / "data/heraldry/heraldry.json", heraldry_log);
    for (const geo::Issue& issue : heraldry_log.items()) std::cerr << "heraldry: " << issue.message << "\n";
    if (heraldry_) std::cout << "heraldry: " << heraldry_->records.size() << " records\n";
    heraldry_catalog_ = heraldry::load_catalog(options_.root / "data/heraldry/catalog.json", heraldry_log);  // ED-3.4
    if (!heraldry_catalog_) std::cerr << "heraldry: catalog.json not read; original compositions show the provisional mark\n";
    show_emblems_ = options_.emblems;
    return true;
}

// The one way a campaign enters the game: at start (--campaign) and from
// "Nuova partita" in the menu. On failure the loaded campaign is kept.
void Application::reset_campaign() {
    shell_.set_game_in_progress(false);
    campaign_ = nullptr;
    sim_.reset();
    notice_queue_.clear();  // the warnings of the previous campaign are not this one's
    new_game_session();
    journal_open_ = false;
    selected_army_ = 0;
    clear_route_preview();
}

sim::SaveMeta Application::save_meta(game::SaveKind kind, const std::string& name) {
    sim::SaveMeta meta;
    meta.game_version = kVersion;
    // The label of the files before format 27 is kept for older readers; the kind and the name say the same now.
    meta.label = kind == game::SaveKind::Auto ? "automatico" : kind == game::SaveKind::Script ? "script" : kind == game::SaveKind::Quick ? "rapido" : "manuale";
    meta.kind = game::save_kind_id(kind);
    meta.name = name;
    meta.play_seconds = static_cast<std::int64_t>(play_seconds_);
    if (!sim_) return meta;
    meta.campaign = campaign_identity_;  // phase 4.8: the same campaign in every save of this game
    std::ifstream in(options_.root / "data/campaigns" / sim_->state().scenario / "campaign.json", std::ios::binary);
    std::ostringstream text;
    text << in.rdbuf();
    meta.scenario_sha256 = provinces::sha256_hex(text.str());
    return meta;
}

// The synchronous save (editor scripts): snapshot, write and picture in this call.
bool Application::save_game(const std::string& file_name, game::SaveKind kind, const std::string& name, std::string& error) {
    if (!sim_) {
        error = "nessuna partita in corso";
        return false;
    }
    poll_write_job(true);  // never two writes at once
    const sim::SaveMeta meta = save_meta(kind, name);
    // The file name is UTF-8 (a name the player typed): built without the system's code page.
    const std::filesystem::path file = saves_dir_ / std::filesystem::path(std::u8string(reinterpret_cast<const char8_t*>(file_name.data()), file_name.size()));
    const auto t0 = std::chrono::steady_clock::now();
    const bool ok = sim::write_save(*sim_, meta, file, error);
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    if (!ok) return false;
    known_versions_[file] = game::file_version(file);  // phase 4.9: this session wrote it
    saved_checksum_ = sim_->checksum();  // phase 4.9B: what an exit compares with
    saved_date_ = sim::format_it(sim_->state().date());
    if (meta.campaign.id == campaign_identity_.id && meta.campaign.name == campaign_identity_.name) campaign_name_unsaved_ = campaign_name_provisional_ = false;
    // The picture of the map beside the save, once the save is in place: without it the save is still whole.
    const bool picture = write_save_preview(file);
    std::cout << "saved " << game::utf8_path(file) << " (" << sim::format_iso(sim_->state().date()) << ", " << game::save_kind_label(kind) << ", written and verified in "
              << static_cast<int>(ms) << " ms" << (picture ? ", preview" : ", no preview") << ")\n";
    return true;
}

bool Application::load_game(const std::filesystem::path& file, std::string& error) {
    std::vector<std::string> warnings;
    sim::SaveMeta meta;
    const game::FileVersion version = game::file_version(file);  // before reading: what this session knows of the file
    auto loaded = sim::load_save(file, options_.root, error, warnings, &meta);
    if (!loaded) return false;
    return finish_load(std::move(*loaded), meta, std::move(warnings), file, error, version);
}

// Phase 2.14: the part of a load that replaces the game in progress, on the game's thread (load_save, which builds the
// new simulation apart, may have run on another one). Phase 4.1: the rules and systems go on the loaded game first, as
// for a new game (its events are in the save); only a loaded game that installed and passed the invariants replaces the
// one in progress.
bool Application::finish_load(sim::Simulation&& loaded_sim, const sim::SaveMeta& meta, std::vector<std::string> warnings, const std::filesystem::path& file,
                              std::string& error, const game::FileVersion& version) {
    std::optional<sim::Simulation> loaded;
    loaded.emplace(std::move(loaded_sim));
    if (!sim::complete_load(*loaded, engine_, &*world_, movement_graph_, error)) return false;
    std::cerr << "AETERNUM: caricato " << file.filename().string() << ": " << sim::describe_migration(meta.migration) << "\n";  // phase 4.2: technical log
    std::ifstream in(options_.root / "data/campaigns" / meta.scenario / "campaign.json", std::ios::binary);
    std::ostringstream text;
    text << in.rdbuf();
    if (!meta.scenario_sha256.empty() && provinces::sha256_hex(text.str()) != meta.scenario_sha256)
        warnings.push_back("lo scenario è cambiato dopo il salvataggio");
    reset_campaign();
    sim_.emplace(std::move(*loaded));
    new_game_session();
    campaign_ = &sim_->state().campaign;
    options_.campaign = meta.scenario;
    // Phase 4.8: the campaign of the file, never a new one (a legacy file has the id derived from its content).
    campaign_identity_ = meta.campaign;
    known_versions_[file] = version;
    saved_checksum_ = sim_->checksum();  // phase 4.9B: the game as the file holds it
    saved_date_ = sim::format_it(sim_->state().date());
    campaign_name_unsaved_ = false;
    campaign_name_provisional_ = campaign_identity_.name.empty();  // phase 4.9: a name made here is said to be provisional
    if (campaign_identity_.name.empty()) {
        std::string scenario_name = meta.scenario;
        for (const game::ScenarioInfo& s : scenarios_)
            if (s.id == meta.scenario) scenario_name = s.name;
        campaign_identity_.name = game::campaign_display_name(meta, scenario_name);
    }
    campaign_name_edit_.clear();
    campaign_rename_note_.clear();
    autosave_.reset(sim_->state().months_run);  // a load is not a reason to save: the next deadline counts from here
    continue_stream(file);
    has_selection_ = false;
    close_state_card();
    apply_mode(render::MapMode::Political);
    shell_.start_game();
    clock_.set_paused(true);
    camera_->fit_world();
    camera_->set_center(geo::Vec2{10.0, 25.0});
    if (const world::Nation* n = campaign_->nation(sim_->state().player)) {
        for (const world::ProvinceRecord& p : world_->provinces) {
            if (p.id != n->capital) continue;
            camera_->set_pixels_per_unit(36.0 * pixel_scale_);
            camera_->set_center(projection_->forward(p.label_point));  // the panel stays closed: the map first
            break;
        }
    }
    play_seconds_ = meta.play_seconds > 0 ? static_cast<double>(meta.play_seconds) : 0.0;  // phase 2.13: the time played goes on
    // Phase 4.4: an autosave says it is one (a recovery or a load from the list), with the date the game resumes from.
    std::string note = (autosave_stream_.empty() ? "Partita caricata: " : "Partita recuperata dal salvataggio automatico: ") + game::utf8_path(file.filename()) +
                       ", " + sim::format_it(sim_->state().date());
    for (const std::string& w : warnings) note += " — " + w;
    notify(note);
    std::cout << "loaded " << game::utf8_path(file) << (warnings.empty() ? "" : " with warnings") << "\n";
    for (const std::string& w : warnings) std::cout << "  " << w << "\n";
    return true;
}

// The systems of a campaign after its core rules, for a new game (a loaded one: sim::complete_load):
// economy and its AI, armies and their AI (docs/military.md), diplomacy and its AI
// (docs/diplomacy.md). Installing reads nothing from the save: it only adds the rules.
void Application::install_systems() { (void)sim::install_engine_systems(*sim_, engine_, &*world_, movement_graph_); }

void Application::apply_report(const sim::AdvanceReport& report) {
    // Holders changed: borders, labels, colours and the open card follow.
    if (report.changes.owners && mode_ == render::MapMode::Political) apply_mode(mode_);
    // Thematic maps follow the game once a month (development, occupations): only the colours.
    if (render::thematic(mode_) && sim_ && (report.changes.owners || sim_->state().months_run != thematic_month_)) refresh_thematic();
    if (report.finished) {
        clock_.set_paused(true);
        notify("Campagna conclusa: " + sim::format_it(sim_->state().date()));
    }
}

// Phase 4.4: at the safe point (step_simulation, after whole days of the simulation, their events, deadlines and monthly
// passes): on the game's calendar, one save per interval, the newest state when a deadline met a save in progress.
void Application::maybe_autosave() {
    if (!sim_ || !sim_->running().empty()) return;  // never inside a day (run() has returned at the safe point)
    const int every = prefs_.autosave ? prefs_.autosave_months : 0;
    const std::string date = sim::format_iso(sim_->state().date());
    const auto decision = autosave_.at_safe_point(sim_->state().months_run, every, busy_saving());
    if (decision == game::AutosaveScheduler::Decision::Busy)
        std::cout << "autosave: the deadline of " << date << " met a save in progress: postponed to the next free safe point (" << autosave_.skipped
                  << " postponed so far)" << std::endl;
    if (decision != game::AutosaveScheduler::Decision::Save) return;
    if (autosave_stream_.empty()) {  // the first autosave of this game: its stream
        autosave_stream_ = game::new_stream_id();
        // Phase 4.9B: held by this session for as long as it writes it (a new id: nobody else has it).
        stream_lock_ = game::ProcessLock::acquire(game::autosave_dir(saves_dir_) / ("auto-" + autosave_stream_ + ".lock"), 0);
        autosave_sequence_ = 0;
        session_.stream = autosave_stream_;
        session_.last_autosave.clear();
        session_.last_sequence = 0;
        write_marker();
        std::cout << "autosave: new stream " << autosave_stream_ << std::endl;
    }
    const std::filesystem::path dir = game::autosave_dir(saves_dir_);
    autosave_sequence_ = game::next_sequence(dir, autosave_stream_, autosave_sequence_);
    // Written on another thread from a snapshot taken now (start_save_job); the game goes on.
    if (std::string error; !start_save_job(dir / game::autosave_file_name(autosave_stream_, autosave_sequence_, date), game::SaveKind::Auto, "", error)) {
        autosave_error_ = error;
        notify("Salvataggio automatico non riuscito: " + error);
    }
}

void Application::continue_stream(const std::filesystem::path& loaded_from) {
    const auto name = loaded_from.parent_path() == game::autosave_dir(saves_dir_) ? game::parse_autosave_name(game::utf8_path(loaded_from.filename())) : std::nullopt;
    // From one of its autosaves the stream goes on; any other save (manual, quick, of before 4.4) starts a new one at the
    // first autosave: a manual save is never mixed with the autosaves of another game.
    autosave_stream_ = name ? name->stream : std::string();
    autosave_sequence_ = name ? name->sequence : 0;
    // Phase 4.9B: a stream is continued only by the session that holds it. Another session of the game writing it (the
    // same autosave loaded twice) keeps it: this one starts its own at its first autosave, same campaign id, and never
    // writes, numbers or rotates the other's files.
    stream_lock_.reset();
    if (name) {
        stream_lock_ = game::ProcessLock::acquire(game::autosave_dir(saves_dir_) / ("auto-" + name->stream + ".lock"), 0);
        if (!stream_lock_) {
            std::cout << "autosave: stream " << name->stream << " is written by another session of the game: this one will start its own" << std::endl;
            autosave_stream_.clear();
            autosave_sequence_ = 0;
        } else {
            std::cout << "autosave: stream " << name->stream << " continued (held by this session)" << std::endl;
        }
    }
    autosave_last_date_.clear();
    autosave_error_.clear();
    session_.stream = autosave_stream_;
    session_.last_autosave = name && stream_lock_ ? game::utf8_path(loaded_from.filename()) : std::string();
    session_.last_sequence = autosave_sequence_;
    write_marker();
}

namespace {

std::int64_t now_seconds() {
    return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
}

}  // namespace

void Application::start_session() {
    // Interactive sessions, and editor scripts given their own folder (--saves); never plain captures nor --frames runs.
    session_tracked_ = options_.frames == 0 && (options_.editor_script.empty() ? options_.screenshot.empty() : !options_.saves.empty());
    if (!session_tracked_) return;
    session_lock_ = game::ProcessLock::acquire(game::autosave_dir(saves_dir_) / "session.lock", 0);
    if (!session_lock_) {
        std::cout << "session: another session of the game is open on this folder: the marker stays its own (no recovery question here)" << std::endl;
        session_tracked_ = false;
        return;
    }
    // The previous session's marker and files are read on another thread (each file's integrity check reads all of it);
    // until it ends this session writes no marker, so a crash meanwhile leaves the previous one as it was.
    recovery_job_ = std::async(std::launch::async, [dir = saves_dir_, root = options_.root]() { return game::check_previous_session(dir, root); });
    if (!options_.editor_script.empty()) poll_recovery();
}

void Application::poll_recovery() {
    if (!recovery_job_) return;
    if (options_.editor_script.empty() && recovery_job_->wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
    game::SessionCheck check = recovery_job_->get();
    recovery_job_.reset();
    // Phase 4.9B: a marker that says "running" while its stream is still held is another session of the game, open now,
    // not an interrupted one: nothing to recover (its files stay its own).
    if (check.interrupted && check.offer && !check.offer->stream.empty() &&
        !game::ProcessLock::acquire(game::autosave_dir(saves_dir_) / ("auto-" + check.offer->stream + ".lock"), 0)) {
        std::cout << "session: the marker's stream " << check.offer->stream << " is held by another session of the game, open now: no recovery offered" << std::endl;
        check.interrupted = false;
        check.offer.reset();
    }
    const char* marker = check.marker == game::MarkerRead::Ok ? "read" : check.marker == game::MarkerRead::Missing ? "missing (first start)" : "damaged (ignored)";
    std::cout << "session: previous marker " << marker << (check.interrupted ? ", interrupted" : "")
              << (check.offer ? ", recovery point " + game::utf8_path(check.offer->file.filename()) : std::string()) << std::endl;
    // This session's marker: what a game started meanwhile already wrote is kept.
    game::SessionMarker m = game::starting_marker(check, now_seconds());
    m.stream = session_.stream;
    m.last_autosave = session_.last_autosave;
    m.last_sequence = session_.last_sequence;
    session_ = m;
    write_marker();
    if (check.interrupted && check.offer) recovery_ = std::move(check);
    else if (check.interrupted)
        menu_notice_ = "La sessione precedente non si è chiusa regolarmente, ma non ha lasciato un salvataggio automatico valido: nessun punto di recupero disponibile.";
}

void Application::write_marker() {
    if (!session_tracked_ || recovery_job_) return;  // not tracked, or the previous session not read yet
    session_.updated = now_seconds();
    if (const std::string e = game::write_session_marker(saves_dir_, session_); !e.empty()) std::cout << "session: marker not written: " << e << std::endl;
}

void Application::end_session() {
    if (write_job_) std::cout << "exit: the save in progress (" << game::utf8_path(write_job_->file.filename()) << ") is finished first" << std::endl;
    poll_write_job(true);  // never a worker left running; its temporary file is either in place, verified, or gone
    if (scan_job_) scan_job_->wait();
    scan_job_.reset();
    if (recovery_job_) {  // closed before the previous session was even read: its marker stays as it was
        recovery_job_->wait();
        recovery_job_.reset();
        return;
    }
    if (!session_tracked_) return;
    session_.running = false;
    write_marker();
    std::cout << "session: closed regularly" << (session_.pending_recovery.empty() ? "" : " (the recovery question stays for the next start)") << std::endl;
}

std::string Application::autosave_status() const {
    if (!prefs_.autosave) return "Salvataggio automatico disattivato (Opzioni).";
    if (write_job_ && write_job_->kind == game::SaveKind::Auto) return "Salvataggio automatico in corso…";
    if (!autosave_error_.empty()) return "Ultimo salvataggio automatico non riuscito: " + autosave_error_ + ". I precedenti sono intatti.";
    const int m = prefs_.autosave_months;
    const std::string every = m == 1 ? "ogni mese" : m == 12 ? "ogni anno" : m % 12 == 0 ? "ogni " + std::to_string(m / 12) + " anni" : "ogni " + std::to_string(m) + " mesi";
    return "Salvataggio automatico " + every + ", " + std::to_string(prefs_.autosave_copies) + " copie · " +
           (autosave_last_date_.empty() ? std::string("nessuno ancora in questa sessione") : "ultimo: " + autosave_last_date_);
}

namespace {

// The game's notices follow one convention: "Fatto: …", "Ordine dato: …", "Partita salvata: …" (done), "Non possibile:
// …" (refused), "… non riuscito …" and "… non disponibili …" (failed); everything else informs. The toast takes its
// severity from it (phase 2.5).
ui::ToastSeverity notice_severity(const std::string& text) {
    if (text.find("non riuscit") != std::string::npos || text.find("non disponibil") != std::string::npos) return ui::ToastSeverity::Error;
    if (text.starts_with("Non possibile") || text.starts_with("Nessun percorso")) return ui::ToastSeverity::Warning;
    if (text.starts_with("Fatto") || text.starts_with("Ordine dato") || text.starts_with("Partita salvata") || text.starts_with("Salvataggio automatico:"))
        return ui::ToastSeverity::Success;
    return ui::ToastSeverity::Info;
}

}  // namespace

void Application::notify(const std::string& text) {
    map_notice_ = place_names_.humanize(text);  // phase 2.10: names, not ids, on the screen; the message keeps the text
    map_notice_until_ = SDL_GetTicksNS() + 5'000'000'000ull;
    const ui::ToastSeverity severity = notice_severity(text);
    // Phase 2.14: a sound with the message, never in its place.
    if (text.starts_with("Partita salvata")) play_cue("ui.saved");
    else if (text.starts_with("Partita caricata")) play_cue("ui.loaded");
    else if (severity == ui::ToastSeverity::Error) play_cue("ui.error");
    else if (severity == ui::ToastSeverity::Warning) play_cue("ui.notify");
    if (ui_) toast(text, severity);  // phase 2.5: a toast; the native strip only without the components
    // ... and a message: closing the toast does not lose it.
    if (sim_ && !text.empty())
        inbox_.add_local(sim::to_serial(sim_->state().date()), "interface", text, severity == ui::ToastSeverity::Warning || severity == ui::ToastSeverity::Error);
}

// Another game (a new campaign, a loaded save, none): the messages read and the toasts are the last game's.
void Application::new_game_session() {
    ++game_session_;
    inbox_.reset();
    toasts_.clear();
    if (ui_) ui_->close_menu();
    player_view_ = PlayerView{};
}

// Phase 2.14: one sound per kind of fact in a batch of notices about the state played; the text stays the message.
void Application::cues_for_notices(std::size_t log_from) {
    if (!sim_ || !audio_.available()) return;
    bool battle = false, siege = false, diplomacy = false, event = false;
    for (const sim::Notice& n : sim::notices(sim_->state(), log_from)) {
        const std::string& k = n.kind;
        if (k == "battle_started" || k == "battle_won" || k == "battle_lost" || k == "army_destroyed") battle = true;
        else if (k == "occupied" || k == "province_occupied" || k == "liberated") siege = true;
        else if (n.own && (k == "war_declared" || k == "war_declared_on" || k == "peace" || k == "alliance" || k == "alliance_broken" || k == "ally_joins" ||
                           k == "pact" || k == "pact_broken" || k == "denounce" || k == "marriage" || k == "proposal_received"))
            diplomacy = true;
        else if (n.own && (k == "court_event" || k == "succession" || k == "succession_crisis" || k == "reign_end" || k == "heir_born" || k == "heir_died" ||
                           k == "election" || k == "revolution" || k == "coup"))
            event = true;
    }
    if (battle) play_cue("game.battle");
    if (siege) play_cue("game.siege");
    if (diplomacy) play_cue("game.diplomacy");
    if (event) play_cue("game.event");
}

void Application::play_cue(const std::string& id) { (void)audio_.play(id); }

void Application::start_audio() {
    if (options_.no_audio) {
        std::cout << "audio: off (--no-audio)\n";
        return;
    }
    // Automated runs (scripts, screenshots, hidden windows) make no sound on the player's speakers: SDL's "dummy"
    // driver runs the same code in silence, unless SDL_AUDIO_DRIVER chooses another.
    const bool automated = !options_.screenshot.empty() || !options_.editor_script.empty() || options_.hidden || options_.frames > 0;
    const char* chosen = SDL_getenv("SDL_AUDIO_DRIVER");
    if (automated && (chosen == nullptr || *chosen == 0)) SDL_SetHint(SDL_HINT_AUDIO_DRIVER, "dummy");
    (void)audio_.open();
    audio_.load(options_.root);
    apply_audio_prefs();
}

void Application::apply_audio_prefs() {
    audio::Volumes v;
    v.master = static_cast<float>(prefs_.volume_master) / 100.0f;
    v.bus = {static_cast<float>(prefs_.volume_music) / 100.0f, static_cast<float>(prefs_.volume_ui) / 100.0f, static_cast<float>(prefs_.volume_game) / 100.0f,
             static_cast<float>(prefs_.volume_ambient) / 100.0f};
    v.mute = prefs_.mute, v.mute_music = prefs_.mute_music, v.mute_effects = prefs_.mute_effects;
    audio_.mixer().set_volumes(v);
}

void Application::queue_notices(std::size_t log_from) {
    cues_for_notices(log_from);
    // Only warnings pop up; everything else waits in the journal (J). At high speed
    // a burst keeps the newest few rather than a queue that never ends.
    for (const sim::Notice& n : sim::notices(sim_->state(), log_from)) {
        if (!n.warning) continue;
        const std::string text = sim::format_it(sim::from_serial(n.day)) + ": " + n.text;
        if (ui_) toast(text, ui::ToastSeverity::Warning, "messages", "apre i messaggi");  // phase 2.5: the queue of the toasts
        else notice_queue_.push_back(text);
    }
    if (notice_queue_.size() > 4) notice_queue_.erase(notice_queue_.begin(), notice_queue_.end() - 4);
}

void Application::draw_notice(float top) {
    if ((map_notice_.empty() || SDL_GetTicksNS() > map_notice_until_) && !notice_queue_.empty()) {
        notify(notice_queue_.front());
        notice_queue_.erase(notice_queue_.begin());
    }
    if (map_notice_.empty() || SDL_GetTicksNS() > map_notice_until_) return;
    const float ps = pixel_scale_, size = 16.0f * ps;
    const float w = ui_width(map_notice_, size) + 36.0f * ps;
    const float x = (static_cast<float>(camera_->viewport_width()) - w) * 0.5f, y = top + 12.0f * ps;
    renderer_->overlay_rect(x, y, w, 34.0f * ps, render::Rgba{18, 14, 10, 230});
    renderer_->overlay_rect(x, y + 34.0f * ps - 1.5f * ps, w, 1.5f * ps, render::Rgba{196, 160, 88, 255});
    ui_text(map_notice_, x + 18.0f * ps, y + 23.0f * ps, size, render::Rgba{236, 224, 196, 255});
    panel_blockers_.push_back({x, y, x + w, y + 34.0f * ps});  // a surface: no click through it to the map (phase 2.4)
}

bool Application::load_campaign_data(const std::string& id, std::string& error, const game::CountrySelection* selection) {
    // Phase 4.5: manifest and modules, then their references, then a candidate built apart (sim::start_scenario).
    // The game in progress is replaced only by a candidate that was built whole.
    world::ScenarioReport report;
    auto scenario = world::load_scenario(options_.root, id, report);
    if (scenario) {
        const std::vector<std::string> units = sim::unit_type_ids(engine_);
        world::validate_scenario(*scenario, *world_, report, units.empty() ? nullptr : &units);
    }
    for (const world::ScenarioFinding& f : report.findings)
        if (f.severity != world::ScenarioSeverity::Info) std::cerr << "scenario: " << f.message << "\n";
    if (!scenario || report.blocked()) {
        error = report.first_error() ? report.first_error()->message : "scenario " + id + " non trovato";
        return false;
    }
    // Phase 4.7: the state confirmed on the start screen, against the data just read: same scenario, same version, same
    // content, the state still there with a territory. A failure here leaves the game in progress as it was.
    if (selection) {
        if (const game::StartCheck launch = game::check_launch(*selection, &*scenario, report); !launch.ok) {
            error = launch.reason;
            return false;
        }
    }
    // Phase 4.6: the scenario chosen in the catalog is started only if its data are still the ones chosen.
    if (scenario_selection_.id == id && scenario_selection_.content_sha256 != scenario->content_sha256) {
        error = "i dati dello scenario " + id + " sono cambiati dopo la scelta: riaprilo dal catalogo";
        return false;
    }
    // A new simulation every time: a new game starts from the scenario, not from the last state.
    sim::Setup setup;
    setup.seed = options_.seed;
    setup.end = clock_.config().end_date;  // data/rules/time.json
    if (selection) setup.player = selection->confirmed;  // phase 4.7: the candidate is built, and checked, with its player
    sim::ScenarioStart started;
    auto candidate = sim::start_scenario(*scenario, setup, engine_, &*world_, movement_graph_, error, &started);
    if (!candidate) return false;
    const sim::DataEvents events = started.events;
    sim_.reset();
    sim_.emplace(std::move(*candidate));
    notice_queue_.clear();
    new_game_session();
    selected_army_ = 0;
    clear_route_preview();
    campaign_ = &sim_->state().campaign;
    autosave_.reset(0);
    autosave_stream_.clear();  // phase 4.4: a new game has its own stream, made at its first autosave
    {
        // Phase 4.8: a new campaign, with the origin of this start (the menu's path sets its player after: start_campaign).
        game::CampaignStart start;
        start.scenario = scenario->manifest.id.empty() ? id : scenario->manifest.id;
        start.scenario_name = scenario->manifest.name;
        start.scenario_version = scenario->manifest.data_version;
        start.scenario_sha256 = scenario->content_sha256;
        start.start_date = sim::format_iso(sim_->state().date());
        start.nation = sim_->state().player;
        if (const world::Nation* n = sim_->state().campaign.nation(start.nation)) start.nation_name = n->name;
        start.seed = sim_->state().seed;
        start.created_at = sim::now_utc_iso();
        campaign_identity_ = game::new_campaign(start);
        campaign_identity_.name = game::unique_campaign_name(campaign_identity_.name, campaign_identity_.id, saves_);
        campaign_start_ = start;
        campaign_name_unsaved_ = campaign_name_provisional_ = false;
        saved_checksum_ = sim_->checksum();  // phase 4.9B: the start of a game (the menu's path sets it again with its player)
        saved_date_.clear();
        campaign_name_edit_.clear();
        campaign_rename_note_.clear();
    }
    autosave_sequence_ = 0;
    autosave_last_date_.clear();
    autosave_error_.clear();
    clock_.reset();  // a new campaign starts paused
    std::cout << "campaign " << id << ": " << events.scheduled << " dated events scheduled, " << events.imprecise
              << " of them known only to the year or month (applied after that period), seed " << setup.seed << "\n";
    options_.campaign = id;
    campaign_warning_.clear();
    return true;
}

const Application::EmblemTexture* Application::emblem_texture(const std::string& file, bool urgent) {
    if (file.empty()) return nullptr;
    if (auto it = emblem_textures_.find(file); it != emblem_textures_.end()) return it->second.failed ? nullptr : &it->second;
    if (!urgent && emblem_loads_left_ <= 0) {
        emblems_pending_ = true;  // next frame
        return nullptr;
    }
    --emblem_loads_left_;
    EmblemTexture& t = emblem_textures_[file];
    std::string error;
    std::optional<heraldry::Image> image;
    if (game::is_heraldic_key(file)) {  // ED-3.4: a composition, a flag or a variant drawn by the code, never on disk
        if (heraldry_catalog_) {
            if (auto r = game::render_heraldic_key(*heraldry_catalog_, options_.root, file, error)) image = heraldry::Image{r->width, r->height, std::move(r->rgba)};
        } else {
            error = "catalog.json non letto";
        }
    } else {
        image = heraldry::decode_image(options_.root / file, error);
    }
    if (image) t.texture = render::MapRenderer::create_image_texture(image->width, image->height, image->rgba.data());
    if (!image || !t.texture) {
        std::cerr << "heraldry: " << (error.empty() ? file + ": no texture" : error) << " (placeholder shown)\n";
        t.failed = true;
        return nullptr;
    }
    t.width = image->width;
    t.height = image->height;
    return &t;
}

const Application::EmblemTexture* Application::provisional_texture(const std::string& tag) {
    if (tag.empty()) return nullptr;
    if (auto it = provisional_textures_.find(tag); it != provisional_textures_.end()) return it->second.failed ? nullptr : &it->second;
    const world::Nation* n = campaign_ ? campaign_->nation(tag) : nullptr;
    const game::ProvisionalMark mark = game::provisional_mark(n ? n->color : std::array<std::uint8_t, 3>{128, 128, 128});
    EmblemTexture& t = provisional_textures_[tag];
    t.texture = render::MapRenderer::create_image_texture(mark.width, mark.height, mark.rgba.data());
    t.width = mark.width;
    t.height = mark.height;
    t.failed = t.texture == 0;
    return t.failed ? nullptr : &t;
}

ui::Rgba Application::symbol_plate(const std::string& tag) const {
    const auto sym = state_symbols_.find(tag);
    if (sym == state_symbols_.end() || !sym->second.present || !sym->second.plate) return ui::Rgba{0, 0, 0, 0};
    if (const auto t = emblem_textures_.find(sym->second.file); t == emblem_textures_.end() || t->second.failed) return ui::Rgba{0, 0, 0, 0};
    return ui::Rgba{game::kSymbolPlate[0], game::kSymbolPlate[1], game::kSymbolPlate[2], 255};
}

const Application::EmblemTexture* Application::state_mark(const std::string& tag, bool urgent, bool* provisional) {
    if (provisional) *provisional = false;
    const auto sym = state_symbols_.find(tag);
    if (sym != state_symbols_.end() && sym->second.present) {
        if (auto it = emblem_textures_.find(sym->second.file); it == emblem_textures_.end() || !it->second.failed) {
            if (const EmblemTexture* t = emblem_texture(sym->second.file, urgent)) return t;
            if (const auto again = emblem_textures_.find(sym->second.file); again == emblem_textures_.end() || !again->second.failed) return nullptr;  // waits for its decode
        }
    }
    if (provisional) *provisional = true;
    return provisional_texture(tag);  // no documented symbol, or its image could not be loaded
}

bool Application::init() {
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        std::cerr << "SDL_Init failed: " << SDL_GetError() << "\n";
        return false;
    }
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);  // the 3D miniatures of the armies (docs/miniatures.md)
    SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS, 1);
    SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES, 4);

    // The player's preferences (size, fullscreen, vsync, scale, map layers, autosave), before the window opens.
    load_preferences();
    SDL_WindowFlags flags = SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
    if (options_.hidden || !options_.screenshot.empty()) flags |= SDL_WINDOW_HIDDEN;
    window_ = SDL_CreateWindow("AETERNUM", options_.width, options_.height, flags);
    if (window_ == nullptr) {
        // Retry without multisampling (some drivers / virtual GPUs refuse it).
        SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS, 0);
        SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES, 0);
        window_ = SDL_CreateWindow("AETERNUM", options_.width, options_.height, flags);
    }
    if (window_ == nullptr) {
        fail(std::string("Cannot create the window: ") + SDL_GetError());
        return false;
    }
    context_ = SDL_GL_CreateContext(window_);
    if (context_ == nullptr) {
        fail(std::string("OpenGL 3.3 core is required: ") + SDL_GetError());
        return false;
    }
    SDL_GL_SetSwapInterval(options_.vsync ? 1 : 0);
    if (prefs_.fullscreen && !options_.size_given && !prefs_path_.empty()) {
        // Borderless fullscreen on the desktop's own mode (phase 2.4): the monitor's resolution is never changed.
        (void)SDL_SetWindowFullscreenMode(window_, nullptr);
        if (SDL_SetWindowFullscreen(window_, true)) fullscreen_ = true;
        else std::cerr << "AETERNUM: fullscreen not available (" << SDL_GetError() << "): windowed\n";
    }
    if (const std::string missing = gl::load(&gl_proc); !missing.empty()) {
        fail("OpenGL function not available: " + missing);
        return false;
    }
    std::cout << "OpenGL " << reinterpret_cast<const char*>(gl::GetString(gl::kVersion)) << " | "
              << reinterpret_cast<const char*>(gl::GetString(gl::kRenderer)) << "\n";
    // Phase 2.8: the GPU's time of the frame, on in developer mode (F3, script "gpu on|off"), off otherwise; the
    // benchmark turns it on for its frames. Without timer queries only the CPU is measured.
    gpu_timer_ = std::make_unique<render::GpuTimer>(render::opengl_queries());
    gpu_timer_->set_enabled(options_.developer && !options_.no_gpu_timer);
    if (!gpu_timer_->supported()) std::cout << "AETERNUM: GPU timer queries not available: CPU times only\n";

    if (!load_data()) return false;
    edges_ = game::shared_province_edges(*world_);

    projection_ = geo::make_default_projection();
    renderer_ = std::make_unique<render::MapRenderer>();
    if (const std::string error = renderer_->upload(*world_, *projection_); !error.empty()) {
        fail(error);
        return false;
    }
    load_terrain();
    camera_ = std::make_unique<map::Camera>(projection_->world_width(), projection_->min_y(), projection_->max_y());
    int pw = 0, ph = 0, ww = 0, wh = 0;
    SDL_GetWindowSizeInPixels(window_, &pw, &ph);
    SDL_GetWindowSize(window_, &ww, &wh);
    pixel_scale_ = ww > 0 ? static_cast<float>(pw) / static_cast<float>(ww) : 1.0f;
    camera_->set_viewport(pw, ph);
    camera_->fit_world();
    camera_->set_center(geo::Vec2{10.0, 25.0});
    if (options_.view_center) {
        camera_->set_pixels_per_unit(*options_.view_pixels_per_degree);
        camera_->set_center(projection_->forward(*options_.view_center));
    }

    show_modern_borders_ = options_.modern_borders;
    show_debug_ = options_.debug_panel;
    switch (options_.mode) {
        case StartMode::Physical: apply_mode(render::MapMode::Physical); break;
        case StartMode::Political: apply_mode(render::MapMode::Political); break;
        case StartMode::Provinces: apply_mode(render::MapMode::Provinces); break;
        case StartMode::Review: apply_mode(render::MapMode::Review); break;
        case StartMode::Diagnostics: apply_mode(render::MapMode::Diagnostics); break;
        case StartMode::Seas: apply_mode(render::MapMode::Seas); break;
    }
    load_fonts();
    load_ui();
    vsync_ = options_.vsync;
    load_menu_assets();
    start_audio();  // phase 2.14: after the preferences (the volumes); without a device the game goes on in silence
    if (!options_.saves.empty()) {
        saves_dir_ = options_.saves;
    } else if (char* pref = SDL_GetPrefPath("AETERNUM", "AETERNUM")) {
        saves_dir_ = std::filesystem::path(pref) / "saves";
        SDL_free(pref);
    } else {
        saves_dir_ = options_.root / "saves";
    }
    std::cout << "saves: " << saves_dir_.generic_string() << "\n";
    start_session();  // phase 4.4: the previous session checked (another thread), this one marked running
    // The map opened directly (--skip-menu and the options of a view) is a game in progress: it has the pause.
    if (options_.skip_menu) {
        shell_.enter(Scene::Map);
        shell_.set_game_in_progress(sim_.has_value());
    } else {
        open_menu();
    }
    if (options_.select) select_at(*options_.select);
    if (!options_.edit_province.empty()) start_editor(options_.edit_province);
    if (options_.rmlui && !options_.developer) {
        std::cerr << "AETERNUM: --rmlui is a developer tool: add --debug\n";
    } else if (options_.rmlui) {
        // A test mode: the game goes on without it when it cannot start.
        if (std::string error; !rml_start(error)) std::cerr << "AETERNUM: " << error << "\n";
    }
    return true;
}

void Application::load_terrain() {
    const std::filesystem::path dir = geodata::terrain_dir(options_.root);
    std::string error;
    // The images built from the geographic data (docs/cartography.md), else the Natural Earth ones.
    const bool physical = std::filesystem::exists(dir / "physical_land.aetimg") && std::filesystem::exists(dir / "physical_sea.aetimg");
    const auto land = geodata::read_image_file(dir / (physical ? "physical_land.aetimg" : "land.aetimg"), error);
    const auto sea = land ? geodata::read_image_file(dir / (physical ? "physical_sea.aetimg" : "sea.aetimg"), error) : std::nullopt;
    if (!land || !sea || land->channels != 4 || sea->channels != 3 || land->width != sea->width || land->height != sea->height) {
        std::cout << "terrain: not loaded (" << (error.empty() ? "images of different sizes or channels" : error)
                  << "); run aeternum_import terrain. The map is drawn without relief images.\n";
        return;
    }
    const double lon_scale = projection_->forward({1.0, 0.0}).x - projection_->forward({0.0, 0.0}).x;
    if (!renderer_->set_terrain(land->width, land->height, land->pixels.data(), sea->pixels.data(), lon_scale))
        std::cout << "terrain: the GPU cannot hold " << land->width << "x" << land->height << " images; the map is drawn without them\n";
    else
        std::cout << "terrain: " << land->width << "x" << land->height << (physical ? " images from the geographic data loaded\n" : " Natural Earth images loaded\n");
    if (physical) {
        const auto relief = geodata::read_image_file(dir / "physical_relief.aetimg", error);
        if (relief && relief->channels == 1 && renderer_->set_fine_relief(relief->width, relief->height, relief->pixels.data()))
            std::cout << "terrain: finer relief " << relief->width << "x" << relief->height << " loaded\n";
    }
}

void Application::apply_mode(render::MapMode mode) {
    mode_ = mode;
    // ED-3.7: the historical map shows the political layer of a past day (show_past_map), never the simulation's.
    const world::Campaign* campaign = past_campaign_ ? &*past_campaign_ : campaign_ ? &*campaign_ : nullptr;
    // Holders per feature and international borders (docs/political-map.md).
    // Rebuilt here because the edges change after a re-import from the editor.
    political_ = std::make_unique<game::PoliticalMap>(*world_, edges_);
    political_->rebuild(campaign);
    refresh_state_labels();
    std::vector<game::Rgba> colors;
    switch (mode) {
        case render::MapMode::Provinces: colors = game::atlas_colors(*world_, edges_); break;
        case render::MapMode::Review: colors = game::review_colors(*world_); break;
        case render::MapMode::Diagnostics:
            load_diagnostics();  // read again: the report may have changed since
            colors = diagnostics_ ? game::diagnostic_colors(*world_, *diagnostics_) : game::review_colors(*world_);
            break;
        case render::MapMode::Seas: colors = game::coast_colors(*world_); break;
        default: colors = game::political_colors(*world_, campaign); break;
    }
    thematic_.reset();
    if (render::thematic(mode)) refresh_thematic();  // uploads its own colours (or falls back to the political map)
    if (!thematic_) renderer_->set_province_colors(mode_, to_render(colors));
    // Occupied provinces (controller != owner): hatched over the owner's colour.
    // ED-3.2: provinces held by a revolt in its colour, those supporting a movement fainter (its area of influence).
    const std::map<std::string, int> revolts = sim_ && !past_campaign_ ? game::revolt_areas(sim_->state()) : std::map<std::string, int>{};
    renderer_->set_province_occupiers(to_render(game::occupation_colors(*world_, campaign, &revolts)));
    renderer_->set_sea_colors(to_render(game::sea_colors(*world_, mode == render::MapMode::Seas)));
    update_borders();
    update_state_highlight();
    minimap_dirty_ = true;
    card_map_key_.clear();
}

geo::LonLat Application::to_lonlat(float window_x, float window_y) const {
    const geo::Vec2 world_point =
        camera_->screen_to_world(geo::Vec2{window_x * pixel_scale_, window_y * pixel_scale_});
    geo::LonLat p = projection_->inverse(world_point);
    p.lon = geo::wrap_longitude(p.lon);
    return p;
}

void Application::select_at(geo::LonLat point) {
    ++map_selections_;
    selection_ = query_->pick(point);
    selection_point_ = point;
    has_selection_ = true;
    // Phase 2.6: a click on a province opens the province panel; on the sea or outside every province it clears the
    // selection (the sea zones stay selectable on the sea map of the developer mode). The camera is never moved.
    const bool province = selection_.province.has_value() && (selection_.kind == game::PickKind::Province || selection_.kind == game::PickKind::Lake);
    if (province) {
        const bool card_was_open = state_.open;
        select_province(*selection_.province, false);
        selection_ = query_->pick(point);  // the exact feature picked (a lake inside the province)
        // The national panel opens from the province panel, the bar and the column; an open one follows the click to
        // the province's state (phase 2.7: it has no "Provincia" tab any more).
        const game::StateSelection picked = game::select_state(campaign_ ? &*campaign_ : nullptr, *world_, selection_);
        const bool same_state = picked.open && card_was_open && !picked.owner.empty() && picked.owner == state_.owner;
        const int previous_tab = state_.tab;
        state_ = picked;
        // The national panel is a state's: a province without one leaves it closed (the province panel tells about it).
        if (!card_was_open || picked.owner.empty()) state_.open = false;
        reset_card_scroll();
        if (same_state) state_.tab = previous_tab;  // the same state: the tab it was on
        else card_tab_request_ = "Panoramica";      // another state: its overview
        update_state_highlight();
        return;
    }
    close_province_panel();
    has_selection_ = selection_.kind == game::PickKind::SeaZone && mode_ == render::MapMode::Seas;
    const game::StateSelection picked = game::select_state(campaign_ ? &*campaign_ : nullptr, *world_, selection_);
    state_ = picked;
    reset_card_scroll();
    update_state_highlight();
}

void Application::handle(const SDL_Event& event) {
    // Phase 2.14: the audio device comes and goes whatever the scene (unplugged headphones in the menu as in the game).
    if (event.type == SDL_EVENT_AUDIO_DEVICE_REMOVED || event.type == SDL_EVENT_AUDIO_DEVICE_ADDED) {
        audio_.handle(event);
        return;
    }
    // Quit and resize behave the same in every scene; everything else belongs to the scene and to what is open in it.
    const bool window_event = event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED;
    if (!window_event) {
        if (shell_.scene() == Scene::Menu) {  // the components first, then Esc and the first arrow
            if (!ui_handle(event)) menu_handle(event);
            return;
        }
        if (shell_.scene() == Scene::Start) {  // its own panels and its own map clicks (start_ui.cpp)
            start_handle(event);
            return;
        }
        if (!shell_.pages().empty()) {  // the pause: nothing reaches the map, the HUD or the keys of the game
            if (!ui_handle(event)) pause_handle(event);
            return;
        }
    }
    if (editor_handle(event)) return;
    // RmlUi prototype: an event the UI used (a press on a button, the wheel over a
    // panel) does not reach the map; a press that started a map drag ends it.
    if (rml_handle(event)) {
        if (event.type == SDL_EVENT_MOUSE_BUTTON_UP) dragging_ = false;
        return;
    }
    // Interface components (phase 2.2b): top layer first; what they take is not the map's.
    if (ui_handle(event)) return;
    switch (event.type) {
        case SDL_EVENT_QUIT:  // the window's X, Alt+F4, the system closing it (phase 4.9B: asked first when something would be lost)
            ++window_close_events_;
            if (exit_question_) break;  // already asked: the answer is awaited
            if (!ask_exit(ExitIntent::Quit)) {
                std::cout << "exit: the window was closed, nothing unsaved" << std::endl;
                running_ = false;
            } else {
                std::cout << "exit: the window was closed with unsaved changes: asked first" << std::endl;
            }
            break;
        case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED: {
            int pw = 0, ph = 0, ww = 0, wh = 0;
            SDL_GetWindowSizeInPixels(window_, &pw, &ph);
            SDL_GetWindowSize(window_, &ww, &wh);
            pixel_scale_ = ww > 0 ? static_cast<float>(pw) / static_cast<float>(ww) : 1.0f;
            camera_->set_viewport(pw, ph);
            rml_resize();
            break;
        }
        case SDL_EVENT_MOUSE_BUTTON_DOWN: {
            // A press on the national panel or on the bars belongs to them: no map drag starts there.
            const float px = event.button.x * pixel_scale_, py = event.button.y * pixel_scale_;
            const bool on_ui = on_state_card(event.button.x, event.button.y) || over_hud(px, py) || over_panel(px, py);
            dragging_ = !on_ui;
            if (event.button.button == SDL_BUTTON_LEFT && px >= hud_.minimap.x0 && px <= hud_.minimap.x1 && py >= hud_.minimap.y0 && py <= hud_.minimap.y1 &&
                !editing()) {
                minimap_drag_ = true;  // the minimap moves the view while pressed
                minimap_jump(px, py);
            }
            drag_moved_ = false;
            drag_start_x_ = event.button.x;
            drag_start_y_ = event.button.y;
            break;
        }
        case SDL_EVENT_MOUSE_BUTTON_UP:
            if (minimap_drag_) {
                minimap_drag_ = false;
                dragging_ = false;
                break;
            }
            if (event.button.button == SDL_BUTTON_LEFT && !drag_moved_ && hud_click(event.button.x, event.button.y)) {
                dragging_ = false;
                break;
            }
            if (event.button.button == SDL_BUTTON_RIGHT && over_hud(event.button.x * pixel_scale_, event.button.y * pixel_scale_)) {
                dragging_ = false;
                break;
            }
            if (event.button.button == SDL_BUTTON_LEFT && !drag_moved_ && show_debug_ && (SDL_GetModState() & SDL_KMOD_SHIFT) != 0 &&
                !over_panel(event.button.x * pixel_scale_, event.button.y * pixel_scale_)) {
                // Development tool (F3 open): Shift+click gives the province to the state of the open card.
                const game::PickResult hit = query_->pick(to_lonlat(event.button.x, event.button.y));
                if (hit.province && state_.open && !state_.owner.empty()) change_owner(world_->provinces[*hit.province].id, state_.owner);
                dragging_ = false;
                break;
            }
            // Armies (docs/military.md): a left click on a marker selects the army, a right click on the map shows the
            // route of an order, again to confirm. The army panel's buttons are components (phase 2.8): the router
            // takes their clicks before this point.
            // The rest of a panel (journal, army, war, help, debug, legends) is not the map (U14).
            if (!drag_moved_ && over_panel(event.button.x * pixel_scale_, event.button.y * pixel_scale_)) {
                dragging_ = false;
                break;
            }
            if (event.button.button == SDL_BUTTON_LEFT && !drag_moved_ && army_click(event.button.x, event.button.y)) {
                selected_battle_ = 0;  // the army's own battle or siege shows instead
                selected_siege_.clear();
                dragging_ = false;
                break;
            }
            if (event.button.button == SDL_BUTTON_LEFT && !drag_moved_ && war_click(event.button.x, event.button.y)) {
                dragging_ = false;
                break;
            }
            if (event.button.button == SDL_BUTTON_RIGHT && !drag_moved_ && selected_army_ != 0 && !on_state_card(event.button.x, event.button.y)) {
                army_order_at(to_lonlat(event.button.x, event.button.y));
                dragging_ = false;
                break;
            }
            if (event.button.button == SDL_BUTTON_LEFT && !drag_moved_) select_at(to_lonlat(event.button.x, event.button.y));
            dragging_ = false;
            break;
        case SDL_EVENT_MOUSE_MOTION:
            if (minimap_drag_) minimap_jump(event.motion.x * pixel_scale_, event.motion.y * pixel_scale_);
            if (dragging_) {
                if (std::abs(event.motion.x - drag_start_x_) + std::abs(event.motion.y - drag_start_y_) > 4.0f) {
                    drag_moved_ = true;
                }
                if (drag_moved_) camera_->pan_pixels(event.motion.xrel * pixel_scale_, event.motion.yrel * pixel_scale_);
            }
            cursor_ = to_lonlat(event.motion.x, event.motion.y);
            mouse_x_ = event.motion.x * pixel_scale_;
            mouse_y_ = event.motion.y * pixel_scale_;
            // No province hover under a panel (the prototype's, the bars, the national panel).
            cursor_on_map_ = !rml_over_ui() && !over_hud(mouse_x_, mouse_y_) && !over_panel(mouse_x_, mouse_y_) &&
                             !on_state_card(event.motion.x, event.motion.y);
            hover_ = query_->pick(cursor_);
            break;
        case SDL_EVENT_WINDOW_MOUSE_LEAVE:  // phase 2.6: the pointer left the window; nothing stays under it
            cursor_on_map_ = false;
            hover_ = game::PickResult{};
            if (ui_) (void)ui_->handle(ui::Event{ui::Event::Type::MouseMove, -1e6f, -1e6f});  // no component under it either
            break;
        case SDL_EVENT_MOUSE_WHEEL:
            if (over_hud(event.wheel.mouse_x * pixel_scale_, event.wheel.mouse_y * pixel_scale_) ||
                       over_panel(event.wheel.mouse_x * pixel_scale_, event.wheel.mouse_y * pixel_scale_)) {
                // the bars and the panels do not zoom the map under them
            } else if (event.wheel.y != 0.0f) {
                camera_->zoom_at(geo::Vec2{event.wheel.mouse_x * pixel_scale_, event.wheel.mouse_y * pixel_scale_},
                                 std::pow(1.2, static_cast<double>(event.wheel.y)));
            }
            break;
        case SDL_EVENT_KEY_DOWN: {
            // Keys are commands (src/app/commands.cpp): the table says which; the same keys as before phase 2.2C.
            const ui::Chord pressed = ui::chord_from_sdl(event.key.key, event.key.mod);
            if (const ui::Command* command = shortcuts_.match(pressed, false, options_.developer)) run_command(command->id);
            break;
        }
        default:
            break;
    }
}

void Application::run_command(const std::string& id) {
    const double step = 80.0 * pixel_scale_;
    const geo::Vec2 centre{camera_->viewport_width() * 0.5, camera_->viewport_height() * 0.5};
    const auto mode = [this](render::MapMode m) { apply_mode(m); };
    if (id == "map.mode.physical") mode(render::MapMode::Physical);
    else if (id == "map.mode.political") mode(render::MapMode::Political);
    else if (id == "map.mode.provinces") mode(render::MapMode::Provinces);
    else if (id == "map.mode.review") mode(render::MapMode::Review);
    else if (id == "map.mode.diagnostics") mode(render::MapMode::Diagnostics);
    else if (id == "map.mode.seas") mode(render::MapMode::Seas);
    else if (id == "map.mode.economy") mode(render::MapMode::Economy);
    else if (id == "map.mode.religion") mode(render::MapMode::Religion);
    else if (id == "map.mode.evolution") mode(render::MapMode::Evolution);
    else if (id == "map.straits") show_straits_ = !show_straits_;
    else if (id == "map.emblems") show_emblems_ = !show_emblems_;
    else if (id == "map.modern_borders") show_modern_borders_ = !show_modern_borders_;
    else if (id == "map.rivers") show_rivers_ = !show_rivers_;
    else if (id == "map.world") camera_->fit_world();
    else if (id == "ui.journal") journal_open_ = !journal_open_;
    else if (id == "ui.chronicle") {
        if (chronicle_open_) chronicle_open_ = false;
        else open_chronicle({});
    }
    else if (id == "ui.messages") toggle_messages();
    else if (id == "map.province_borders") show_province_borders_ = !show_province_borders_;
    else if (id == "map.occupation") show_occupation_ = !show_occupation_;
    else if (id == "army.confirm_route") confirm_route();
    else if (id == "army.stop") {
        if (selected_army_ != 0) run_army_action("stop");
    } else if (id == "army.disband") {
        if (selected_army_ != 0) run_army_action("disband");
    } else if (id == "game.back") {
        // First Esc closes what is open on the map; with nothing open, the menu. The help first (phase 2.8): it covers
        // the others and opens over them.
        if (show_help_) {
            show_help_ = false;
        } else if (!route_preview_to_.empty()) {
            clear_route_preview();
        } else if (selected_battle_ != 0 || !selected_siege_.empty()) {
            selected_battle_ = 0;
            selected_siege_.clear();
        } else if (selected_army_ != 0) {
            selected_army_ = 0;
        } else if (past_campaign_) {
            close_past_map();
        } else if (chronicle_open_) {
            chronicle_open_ = false;
        } else if (journal_open_) {
            journal_open_ = false;
        } else if (province_panel_open_ && !state_.open) {
            close_province_panel();
        } else if (has_selection_ || state_.open) {
            has_selection_ = false;
            if (!state_.open) close_province_panel();
            close_state_card();
        } else {
            open_pause();
        }
    } else if (id == "game.menu") open_pause();
    else if (id == "game.pause") clock_.toggle_pause();
    else if (id == "game.faster") clock_.faster();
    else if (id == "game.slower") clock_.slower();
    else if (id == "dev.debug") show_debug_ = !show_debug_;
    else if (id == "ui.help") show_help_ = !show_help_;
    else if (id == "dev.gallery") {  // the miniatures side by side, then the scenery of the sieges, then closed
        if (!mini_gallery_) mini_gallery_ = true, mini_gallery_page_ = 0;
        else if (mini_gallery_page_ == 0) mini_gallery_page_ = 1;
        else mini_gallery_ = false;
    } else if (id == "dev.rmlui") {  // RmlUi prototype on and off (docs/rmlui-evaluation.md): developer mode only
        std::string error;
        if (!options_.developer) return;
        if (rml_) rml_stop();
        else if (!rml_start(error)) notify(error);
    } else if (id == "game.save") {  // phase 2.13: the quick save (quicksave.json)
        std::string message;
        (void)quick_save(message);
        notify(message);
    } else if (id == "game.quickload") {  // phase 2.13: F9, after a question (the game in progress would be replaced)
        if (shell_.scene() == Scene::Map && shell_.game_in_progress()) shell_.open(Page::QuickLoadConfirm);
    } else if (id == "dev.editor") {
        if (has_selection_ && selection_.province) {
            start_editor(world_->provinces[*selection_.province].id);
        } else {
            std::cout << "editor: select a province first, then press E\n";
        }
    } else if (id == "map.pan_left") camera_->pan_pixels(step, 0);
    else if (id == "map.pan_right") camera_->pan_pixels(-step, 0);
    else if (id == "map.pan_up") camera_->pan_pixels(0, step);
    else if (id == "map.pan_down") camera_->pan_pixels(0, -step);
    else if (id == "map.zoom_in") camera_->zoom_at(centre, 1.25);
    else if (id == "map.zoom_out") camera_->zoom_at(centre, 0.8);
    else if (id == "game.screenshot") {
        std::error_code ec;
        std::filesystem::create_directories(options_.root / "screenshots", ec);
        const auto path = options_.root / "screenshots" / ("aeternum_" + std::to_string(SDL_GetTicks()) + ".bmp");
        if (save_screenshot(path)) {
            const geo::LonLat c = projection_->inverse(camera_->center());
            std::cout << "saved " << path.generic_string() << " (view " << c.lon << "," << c.lat << ","
                      << camera_->pixels_per_unit() / pixel_scale_ << ")\n";
        }
    }
}

std::string Application::keys_hint(const std::string& command) const {
    const std::string keys = shortcuts_.keys_label(command);
    return keys.empty() ? std::string() : "Tasto: " + keys + ".";
}

void Application::draw_hud() {
    const int w = camera_->viewport_width();
    const int h = camera_->viewport_height();
    const float s = kTextScale * pixel_scale_;
    const float pad = 10.0f * pixel_scale_;
    renderer_->begin_overlay(w, h);
    emblem_loads_left_ = 4;
    // The national panel slides in and out with real time, not with the campaign's.
    const Uint64 now = SDL_GetTicksNS();
    const double dt = hud_last_ticks_ == 0 ? 0.0 : static_cast<double>(now - hud_last_ticks_) / 1e9;
    hud_last_ticks_ = now;
    panel_slide_.advance(std::min(dt, 0.1), state_.open, animations_);
    ui_begin_frame();  // first: the chrome is laid out in the interface's units
    layout_frame_hud();
    if (sim_) inbox_.sync(sim_->state(), std::to_string(game_session_));
    // Below 1600 logical units one side panel at a time (tokens: one_side_panel_below): the last one opened stays.
    if (ui_ && chrome_.single_panel && state_.open && journal_open_) {
        if (!journal_was_open_) close_state_card();  // the journal is the newer one
        else journal_open_ = false;
    }
    // Phase 2.6: the journal and an army take the left side over the province panel (draw_province_panel gives way to
    // them and comes back after); below 1600 units the province panel and the national panel are not open together.
    if (ui_ && chrome_.single_panel && state_.open && province_panel_open_) {
        if (!province_was_open_) close_state_card();  // the province is the newer one
        else close_province_panel(true);  // the province stays selected on the map
    }
    journal_was_open_ = journal_open_;
    province_was_open_ = province_panel_open_;
    const bool rml = rml_active();
    // Map names keep clear of the fixed parts and of the panel (as drawn last frame).
    if (shell_.scene() == Scene::Map) {
        label_blockers_ = {hud_.top_bar, hud_.minimap_frame};
        if (!hud_.rail.empty()) label_blockers_.push_back(hud_.rail_box);
        if (card_drawn_) label_blockers_.push_back(card_box_);
        if (lens_box_.x1 > lens_box_.x0) label_blockers_.push_back(lens_box_);
    }
    editor_draw_map();
    if (!editing()) draw_sea_network();
    if (!editing()) draw_map_labels();
    if (!editing()) draw_straits();
    if (mode_ == render::MapMode::Diagnostics && !editing()) draw_diagnostic_markers();
    if (mode_ == render::MapMode::Political && !editing()) draw_capitals();
    draw_markets();  // the trade network on the economic map (phase 2.4)
    const Uint64 t_armies = SDL_GetPerformanceCounter();  // P1: the armies' CPU time (bench)
    if (!editing()) draw_armies();
    armies_cpu_ms_ = static_cast<double>(SDL_GetPerformanceCounter() - t_armies) * 1000.0 / static_cast<double>(SDL_GetPerformanceFrequency());
    draw_state_names();  // over the armies (phase 2.5)
    renderer_->flush_overlay();  // the interface covers the labels
    if (gpu_timer_) gpu_timer_->mark(render::GpuTimer::MapOverlay);  // labels, armies, markers (phase 2.8)
    draw_frame();
    // With the RmlUi prototype on, its bar and panel stand in for the native ones.
    if (!rml && (bench_skip_ & kSkipHud) == 0) draw_chrome();  // the benchmark's "map without the HUD" leaves it out  // bar, column, minimap (phase 2.5: components, drawn now under the native panels)
    const float bar = rml ? rml_bar_height() : hud_.top_bar.y1 + 2.0f * pixel_scale_;
    if (!ui_) draw_notice(bar);
    // Phase 2.8: journal, army, battle or siege in the left column, on the components (left_panels.cpp).
    debug_box_ = help_box_ = game::ScreenBox{0, 0, 0, 0};
    draw_left_column();
    draw_past_map_banner(bar);  // ED-3.7: the historical map says so, with the way back
    if (show_debug_ && !editing()) draw_debug_panel();
    if (mode_ == render::MapMode::Political && !editing() && show_legend_) draw_political_legend();
    // A thematic map is read through its legend: shown unless the player closes it (minimap button, phase 2.4).
    if (render::thematic(mode_) && !editing() && show_mode_legend_) draw_thematic_legend();
    if ((mode_ == render::MapMode::Political || mode_ == render::MapMode::Physical || render::thematic(mode_)) && !editing() && !rml) {
        const Uint64 t0 = SDL_GetPerformanceCounter();  // the panel's CPU cost (script "bench")
        draw_state_card_ui();  // phase 2.7: the national panel on the components, the only one
        panel_cpu_ms_ = static_cast<double>(SDL_GetPerformanceCounter() - t0) * 1000.0 / static_cast<double>(SDL_GetPerformanceFrequency());
    } else {
        card_drawn_ = false;
    }
    if (shell_.scene() == Scene::Map && !rml) draw_province_panel();
    if (mode_ == render::MapMode::Review && !editing() && show_mode_legend_) draw_legend(bar);
    if (mode_ == render::MapMode::Diagnostics && !editing() && show_mode_legend_) draw_diagnostic_legend(bar);
    if (mode_ == render::MapMode::Seas && !editing() && show_mode_legend_) draw_sea_legend(bar);
    if (shell_.scene() == Scene::Map && !editing() && !rml) draw_map_lens();  // after the panel: it stands beside it
    // The compass gives way to the national panel, which occupies the right side.
    const bool province_right = province_on_right_ && province_box_.x1 > province_box_.x0;
    if (!editing() && !card_drawn_ && !province_right && !(rml && state_.open)) draw_compass(static_cast<float>(w) - 86.0f * pixel_scale_, static_cast<float>(h) - 96.0f * pixel_scale_,
                                 40.0f * pixel_scale_);
    if (editing()) draw_editor_help();
    else if (show_help_) draw_help();
    if (mini_gallery_ && !editing()) draw_mini_gallery();
    editor_draw_hud(s * 0.85f, pad, bar + pad);
    {
        const Uint64 t0 = SDL_GetPerformanceCounter();
        if (shell_.scene() == Scene::Map && !shell_.pages().empty()) draw_pause();  // over the map and the whole HUD
        if (shell_.scene() == Scene::Map && ui_) {  // phase 2.13: a failed load (F9) says why; an operation in progress covers all
            draw_op_error(*ui_);
            draw_pending(*ui_);
        }
        register_native_surfaces();  // the HUD drawn this frame, as areas of the router (phase 2.4)
        if (shell_.scene() == Scene::Map && shell_.pages().empty() && !editing()) {
            draw_messages();     // phase 2.5: over the native panels
            draw_toast_area();
        }
        // The map's tooltip (province, army, ruler), with the tooltip component; the HUD's own tooltips win.
        if (!editing() && shell_.pages().empty() && !tooltip_ && cursor_on_map_ && ui_) {
            const Uint64 t_tip = SDL_GetPerformanceCounter();
            draw_map_tooltip();
            map_tooltip_ms_ = static_cast<double>(SDL_GetPerformanceCounter() - t_tip) * 1000.0 / static_cast<double>(SDL_GetPerformanceFrequency());
        }
        ui_end_frame();  // the components over the native HUD
        ui_end_cpu_ms_ = static_cast<double>(SDL_GetPerformanceCounter() - t0) * 1000.0 / static_cast<double>(SDL_GetPerformanceFrequency());
    }
    // Tooltips last: the interface's own, otherwise what is under the cursor on the map; none under the pause.
    if (!editing() && shell_.pages().empty()) {
        if (tooltip_) draw_hud_tooltip();
        else if (cursor_on_map_ && !ui_) draw_map_tooltip();  // without the components: the old native box
    }
    renderer_->end_overlay();
    if (gpu_timer_) gpu_timer_->mark(render::GpuTimer::Interface);  // the HUD, the panels, the components
}

// F3 (developer mode only, --debug): the data and sources of the view and of the selection. Phase 2.8: on the
// components, each fact on its own line, long lines wrapped (at spaces, then after / _ - . : | in ids), a scroll area
// when they do not fit; nothing cut and nothing shrunk.
void Application::draw_debug_panel() {
    if (!ui_) return;
    const double ppd = camera_->pixels_per_unit() / pixel_scale_;  // the map's zoom: the display's density, not the interface's scale
    std::vector<std::string> lines = {
        std::string("AETERNUM ") + kVersion,
        "Fonti: " + world_->source_summary,
        "Proiezione: " + (projection_->name() == "equirectangular" ? std::string("equirettangolare") : std::string(projection_->name())),
        std::string("Mappa: ") + mode_name(mode_) + " (1 Fisica, 2 Politica, 3 Province, 4 Revisione, 5 Diagnostica, 6 Mari, 7 Economia, 8 Religione, 9 Evoluzione)",
        std::string("Dettaglio: ") + std::string(map::detail_name(map::choose_detail(ppd))) + (show_modern_borders_ ? " · confini moderni: sì (riferimento)" : ""),
    };
    if (campaign_) lines.push_back("Campagna: " + campaign_->name + " [" + campaign_->status + ", non verificata]");
    if (!campaign_warning_.empty()) lines.push_back(campaign_warning_);
    if (cursor_on_map_) lines.push_back("Cursore: " + map::format_lonlat(cursor_.lon, cursor_.lat));
    // Development view of the selection: territorial rule, confidence, sources (docs/history.md).
    for (std::string& line : selection_sources()) lines.push_back(std::move(line));
    if (mode_ == render::MapMode::Diagnostics && diagnostics_ && has_selection_ && selection_.province) {
        // Findings of the selected province, worst first (at most four), whole.
        const auto found = diagnostics_->of(world_->provinces[*selection_.province].id);
        lines.push_back("Validazione di " + world_->provinces[*selection_.province].name + ": " +
                        (found.empty() ? std::string("nessuna segnalazione") : std::to_string(found.size()) + " segnalazioni"));
        for (std::size_t k = 0; k < found.size() && k < 4; ++k)
            lines.push_back(std::string(game::severity_name(found[k]->severity)) + " " + found[k]->code + ": " + found[k]->message);
    }
    ui::Context& c = *ui_;
    const ui::Theme& t = ui_theme_;
    const ui::Rect vp = c.viewport();
    const float s = c.scale(), gap = t.size("space.2");
    // Beside the left column when it is drawn, else in it; up to the national or province panel on the right.
    float x = chrome_.rail.x1 + gap;
    for (const game::ScreenBox& b : {journal_box_, army_box_, war_box_, province_on_right_ ? game::ScreenBox{0, 0, 0, 0} : province_box_})
        if (b.x1 > b.x0) x = std::max(x, b.x1 / s + gap);  // and past the province panel on the left (last frame's)
    float right = vp.w - gap;
    if (card_drawn_) right = std::min(right, card_box_.x0 / s - gap);
    if (province_on_right_ && province_box_.x1 > province_box_.x0) right = std::min(right, province_box_.x0 / s - gap);
    const float top = chrome_.top_bar.y1 + gap;
    const float bottom = x < chrome_.minimap_frame.x1 ? chrome_.minimap_frame.y0 - gap : vp.h - gap;
    const float width = std::min(640.0f, right - x);
    if (width < 200 || bottom - top < 100) return;
    const float pad = t.size("space.3"), sm = t.size("font.sm"), lh = c.line_height(ui::Face::Ui, sm);
    const float text_w = ui::scroll_view_width(width - 2 * pad);
    std::vector<std::vector<std::string>> wrapped;
    float content = 0;
    for (const std::string& l : lines) {
        wrapped.push_back(ui::wrap_lines(c, ui::Face::Ui, sm, l, text_w));
        content += lh * static_cast<float>(wrapped.back().size()) + t.size("space.1");
    }
    const float head = c.line_height(ui::Face::UiBold, t.size("font.md")) + t.size("space.2");
    const ui::Rect r{x, top, width, std::min(bottom - top, content + head + 2 * pad)};
    const ui::Layer was = c.layer();
    c.set_layer(ui::Layer::Panel);
    c.block("debug", r);
    c.fill(r, t.color("surface.primary", 0.94f), t.size("radius.panel"));
    c.frame(r, 1, t.color("line.subtle"), t.size("radius.panel"));
    ui::label(c, ui::Rect{r.x + pad, r.y + pad, r.w - 2 * pad, head - t.size("space.2")}, "Dati (F3) · modalità sviluppatore", ui::text_style(c, ui::Face::UiBold, "font.md", "text.gold"));
    debug_box_ = {r.x * s, r.y * s, (r.x + r.w) * s, (r.y + r.h) * s};
    panel_blockers_.push_back(debug_box_);
    debug_lines_ = 0;
    const ui::Rect body{r.x + pad, r.y + pad + head, r.w - 2 * pad, r.h - 2 * pad - head};
    const ui::Scroll scroll = ui::begin_scroll(c, "debug.page", body, content);
    float y = scroll.view.y - scroll.offset;
    for (const auto& block : wrapped) {
        for (const std::string& l : block) {
            if (y + lh >= scroll.view.y && y <= scroll.view.y + scroll.view.h)
                c.text(ui::Face::Ui, sm, l, scroll.view.x, c.centred_baseline(ui::Face::Ui, sm, y, lh), t.color(&block == &wrapped.front() ? "text.primary" : "text.secondary"));
            y += lh;
            ++debug_lines_;
        }
        y += t.size("space.1");
    }
    ui::end_scroll(c, scroll);
    c.set_layer(was);
}

void Application::draw_legend(float top) {
    const int w = camera_->viewport_width();
    const float s = kTextScale * hud_.scale;
    const float pad = 10.0f * hud_.scale;
    {
        // Legend: the same colours as game::review_colors.
        struct Entry {
            render::Rgba color;
            const char* label;
        };
        auto color = [](const char* status, bool automatic) {
            const game::Rgba c = game::review_color(status, automatic);
            return render::Rgba{c[0], c[1], c[2], c[3]};
        };
        const Entry entries[] = {
            {color("draft", true), "draft, automatico (bozza Voronoi)"},
            {color("draft", false), "draft, disegnato o corretto a mano"},
            {color("in_review", false), "in_review"},
            {color("verified", false), "verified (approvato per il gioco)"},
            {color("needs_revision", false), "needs_revision"},
            {color("rejected", false), "rejected"},
        };
        const float line = 12.0f * s;
        const float box_w = 24.0f * hud_.scale;
        float width = render::MapRenderer::measure_text({"Stato dei confini"}, s)[0];
        for (const Entry& e : entries) width = std::max(width, render::MapRenderer::measure_text({e.label}, s)[0] + box_w + pad);
        const float x = static_cast<float>(w) - width - 2 * pad - 12.0f * hud_.scale;
        const float y = top + 2 * pad;
        renderer_->overlay_rect(x - pad, y - pad, width + 2 * pad, line * 7 + 2 * pad, kPanel);
        panel_blockers_.push_back({x - pad, y - pad, x + width + pad, y + line * 7 + pad});
        renderer_->overlay_text(x, y, {"Stato dei confini"}, s, kText);
        for (std::size_t i = 0; i < std::size(entries); ++i) {
            const float row = y + line * static_cast<float>(i + 1);
            renderer_->overlay_rect(x, row + 2.0f * hud_.scale, box_w, line - 6.0f * hud_.scale, entries[i].color);
            renderer_->overlay_text(x + box_w + pad, row, {entries[i].label}, s, kTextDim);
        }
    }
}

void Application::load_diagnostics() {
    const std::filesystem::path path = options_.root / "build" / "reports" / "provinces" / "diagnostics.geojson";
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        diagnostics_.reset();
        diagnostics_status_ = "nessun rapporto: eseguire scripts/provinces.ps1 validate";
        return;
    }
    std::ostringstream text;
    text << in.rdbuf();
    std::string error;
    diagnostics_ = game::parse_diagnostics(text.str(), error);
    diagnostics_status_ = diagnostics_ ? "build/reports/provinces/diagnostics.geojson" : "rapporto illeggibile: " + error;
}

void Application::draw_diagnostic_markers() {
    if (!diagnostics_) return;
    const int w = camera_->viewport_width();
    const int h = camera_->viewport_height();
    const double ppd = camera_->pixels_per_unit() / pixel_scale_;
    // Markers grow a little with the zoom; at world scale the province
    // colours carry the information and only errors are marked.
    const float r = static_cast<float>(std::clamp(ppd * 0.6, 3.0, 7.0)) * pixel_scale_;
    for (int pass = 0; pass < 3; ++pass) {  // reviews below warnings below errors
        const auto severity = static_cast<game::Severity>(pass);
        if (ppd < 6.0 && severity != game::Severity::Error) continue;
        const game::Rgba c = game::severity_color(severity);
        const render::Rgba fill{c[0], c[1], c[2], 235};
        const render::Rgba rim{40, 30, 20, 220};
        for (const game::Finding& f : diagnostics_->findings) {
            if (f.severity != severity) continue;
            for (const double shift : {-360.0, 0.0, 360.0}) {
                const geo::Vec2 q = to_screen(geo::LonLat{f.at.lon + shift, f.at.lat});
                const float x = static_cast<float>(q.x), y = static_cast<float>(q.y);
                if (x < -r || y < -r || x > static_cast<float>(w) + r || y > static_cast<float>(h) + r) continue;
                // Diamond: errors and warnings point up, reviews are hollow-looking (smaller core).
                const float o = r + 1.5f * pixel_scale_;
                renderer_->overlay_triangle(x, y - o, x + o, y, x - o, y, rim);
                renderer_->overlay_triangle(x, y + o, x + o, y, x - o, y, rim);
                renderer_->overlay_triangle(x, y - r, x + r, y, x - r, y, fill);
                renderer_->overlay_triangle(x, y + r, x + r, y, x - r, y, fill);
            }
        }
    }
}

void Application::draw_diagnostic_legend(float top) {
    const int w = camera_->viewport_width();
    const float s = kTextScale * hud_.scale;
    const float pad = 10.0f * hud_.scale;
    const float line = 12.0f * s;
    const float box_w = 24.0f * hud_.scale;
    std::vector<std::pair<render::Rgba, std::string>> entries;
    if (diagnostics_) {
        auto color = [](game::Severity v) {
            const game::Rgba c = game::severity_color(v);
            return render::Rgba{c[0], c[1], c[2], 255};
        };
        entries = {{color(game::Severity::Error), "errori bloccanti: " + std::to_string(diagnostics_->errors)},
                   {color(game::Severity::Warning), "avvisi: " + std::to_string(diagnostics_->warnings)},
                   {color(game::Severity::Review), "da rivedere: " + std::to_string(diagnostics_->reviews)},
                   {render::Rgba{226, 221, 204, 255}, "nessuna segnalazione"}};
    }
    const std::vector<std::string> head = {"Diagnostica topologica", diagnostics_status_,
                                           "sola lettura: i dati non vengono modificati"};
    float width = render::MapRenderer::measure_text(head, s)[0];
    for (const auto& e : entries) width = std::max(width, render::MapRenderer::measure_text({e.second}, s)[0] + box_w + pad);
    const float x = static_cast<float>(w) - width - 2 * pad - 12.0f * hud_.scale;
    const float y = top + 2 * pad;
    const float rows = static_cast<float>(head.size() + entries.size());
    renderer_->overlay_rect(x - pad, y - pad, width + 2 * pad, line * rows + 2 * pad, kPanel);
    panel_blockers_.push_back({x - pad, y - pad, x + width + pad, y + line * rows + pad});
    renderer_->overlay_text(x, y, {head[0]}, s, kText);
    renderer_->overlay_text(x, y + line, {head[1], head[2]}, s, kTextDim);
    for (std::size_t i = 0; i < entries.size(); ++i) {
        const float row = y + line * static_cast<float>(head.size() + i);
        renderer_->overlay_rect(x, row + 2.0f * hud_.scale, box_w, line - 6.0f * hud_.scale, entries[i].first);
        renderer_->overlay_text(x + box_w + pad, row, {entries[i].second}, s, kTextDim);
    }
}

// F1: the commands, in groups, read from the command table (app/commands.cpp, help_groups): what the help says is what
// the keys do; the developer tools only in developer mode. Phase 2.8: on the components, bottom right between the
// minimap and the national panel; F1, its × or Esc close it.
void Application::draw_help() {
    if (!ui_) return;
    ui::Context& c = *ui_;
    const ui::Theme& t = ui_theme_;
    const ui::Rect vp = c.viewport();
    const float s = c.scale(), gap = t.size("space.2"), pad = t.size("space.4");
    float right = vp.w - gap;
    if (card_drawn_) right = std::min(right, card_box_.x0 / s - gap);
    if (province_on_right_ && province_box_.x1 > province_box_.x0) right = std::min(right, province_box_.x0 / s - gap);
    const float left = chrome_.minimap_frame.x1 + gap;
    const float width = std::min(760.0f, right - left);
    if (width < 240) return;
    const std::vector<HelpGroup> groups = help_groups(shortcuts_, options_.developer);
    const float sm = t.size("font.sm"), lh = c.line_height(ui::Face::Ui, sm) + t.size("space.1");
    const float head_lh = c.line_height(ui::Face::UiBold, sm) + t.size("space.2");
    const int columns = width >= 560 ? 2 : 1;
    const float col_w = (ui::scroll_view_width(width - 2 * pad) - gap * static_cast<float>(columns - 1)) / static_cast<float>(columns);
    const float key_w = std::min(col_w * 0.42f, 150.0f);
    // Each item: its keys in a cap, the label beside them (wrapped).
    const auto item_h = [&](const HelpItem& item) {
        return lh * static_cast<float>(std::max(c.wrap(ui::Face::Ui, sm, item.label, col_w - key_w - gap).size(), c.wrap(ui::Face::UiBold, sm, item.keys, key_w - gap - 2 * t.size("space.2")).size()));
    };
    std::vector<float> group_h;
    float total = 0;
    for (const HelpGroup& g : groups) {
        float h = head_lh + t.size("space.2");
        for (const HelpItem& item : g.items) h += item_h(item);
        group_h.push_back(h);
        total += h;
    }
    // Groups fill the first column to about half, then the second.
    std::vector<int> column_of(groups.size(), 0);
    float col_height[2] = {0, 0};
    for (std::size_t i = 0; i < groups.size(); ++i) {
        const int col = columns == 2 && col_height[0] + group_h[i] * 0.5f > total * 0.5f ? 1 : 0;
        column_of[i] = col;
        col_height[col] += group_h[i];
    }
    const float content = std::max(col_height[0], col_height[1]);
    const float title_h = c.line_height(ui::Face::Historic, t.size("font.xl"), "title");
    const float max_h = vp.h - chrome_.top_bar.y1 - 2 * gap;
    const float h = std::min(max_h, content + title_h + 2 * pad + t.size("space.2"));
    const ui::Rect r{right - width, vp.h - gap - h, width, h};
    const ui::Layer was = c.layer();
    c.set_layer(ui::Layer::Panel);
    ui::Rect inner = ui::panel(c, "help", r);
    help_box_ = {r.x * s, r.y * s, (r.x + r.w) * s, (r.y + r.h) * s};
    panel_blockers_.push_back(help_box_);
    {
        const ui::Rect band = ui::take_top(inner, title_h, t.size("space.2"));
        const float button = t.size("control.compact");
        char fps[32];
        std::snprintf(fps, sizeof fps, "%.0f fps", fps_);
        ui::label(c, ui::Rect{band.x, band.y, band.w - button - gap, band.h}, "Comandi", ui::TextStyle{ui::Face::Historic, t.size("font.xl"), t.color("text.gold"), ui::Align::Start, false});
        const float fw = c.text_width(ui::Face::Ui, t.size("font.xs"), fps);
        c.text(ui::Face::Ui, t.size("font.xs"), fps, band.x + band.w - button - gap - fw, c.centred_baseline(ui::Face::Ui, t.size("font.xs"), band.y, band.h), t.color("text.secondary"));
        ui::ButtonOptions o = ui::ButtonOptions::of(ui::ButtonStyle::Quiet);
        o.command = "ui.help";
        o.description = "Chiude l'aiuto (F1 o Esc).";
        if (ui::icon_button(c, "help.close", "action.close", ui::Rect{band.x + band.w - button, band.y + (band.h - button) * 0.5f, button, button}, o)) show_help_ = false;
    }
    const ui::Scroll scroll = ui::begin_scroll(c, "help.page", inner, content);
    float y_of[2] = {scroll.view.y - scroll.offset, scroll.view.y - scroll.offset};
    help_items_ = 0;
    for (std::size_t i = 0; i < groups.size(); ++i) {
        const int col = column_of[i];
        const float x = scroll.view.x + static_cast<float>(col) * (col_w + gap);
        float& y = y_of[col];
        ui::label(c, ui::Rect{x, y, col_w, head_lh - t.size("space.1")}, groups[i].title, ui::text_style(c, ui::Face::UiBold, "font.sm", "text.gold"));
        c.fill(ui::Rect{x, y + head_lh - t.size("space.1"), col_w, 1}, t.color("line.subtle"));
        y += head_lh + t.size("space.2");
        for (std::size_t k = 0; k < groups[i].items.size(); ++k) {
            const HelpItem& item = groups[i].items[k];
            const float ih = item_h(item);
            if (y + ih >= scroll.view.y && y <= scroll.view.y + scroll.view.h) {
                float ky = y;
                for (const std::string& l : c.wrap(ui::Face::UiBold, sm, item.keys, key_w - gap - 2 * t.size("space.2"))) {
                    const float kw = c.text_width(ui::Face::UiBold, sm, l) + t.size("space.2") * 2;
                    const ui::Rect cap{x, ky + 1, kw, lh - t.size("space.1") - 1};
                    c.fill(cap, t.color("surface.sunken"), t.size("radius.control"));
                    c.frame(cap, 1, t.color("line.subtle"), t.size("radius.control"));
                    c.text(ui::Face::UiBold, sm, l, cap.x + t.size("space.2"), c.centred_baseline(ui::Face::UiBold, sm, cap.y, cap.h), t.color("text.primary"));
                    ky += lh;
                }
                float ly = y;
                for (const std::string& l : c.wrap(ui::Face::Ui, sm, item.label, col_w - key_w - gap)) {
                    c.text(ui::Face::Ui, sm, l, x + key_w, c.centred_baseline(ui::Face::Ui, sm, ly, lh - t.size("space.1")), t.color("text.primary"));
                    ly += lh;
                }
                if (!item.description.empty()) {  // what it does, on hover
                    const std::string id = "help.item." + std::to_string(i) + "." + std::to_string(k);
                    (void)c.interact(id, ui::Rect{x, y, col_w, ih}, true, false);
                    ui::TooltipContent tip;
                    tip.title = item.label;
                    tip.text = item.description;
                    c.tooltip(id, std::move(tip));
                }
            }
            y += ih;
            ++help_items_;
        }
    }
    ui::end_scroll(c, scroll);
    c.set_layer(was);
}

// The editor's own keys (developer mode): the editor draws natively and does not pass through the router.
void Application::draw_editor_help() {
    const int w = camera_->viewport_width();
    const int h = camera_->viewport_height();
    const float s = kTextScale * hud_.scale;
    const float pad = 10.0f * hud_.scale;
    char fps[32];
    std::snprintf(fps, sizeof fps, "%.0f fps", fps_);
    const std::vector<std::string> help = {"Trascina un vertice: sposta (Alt: solo questa provincia)   Ctrl+clic: aggiungi   Canc: elimina",
                                           "Ctrl+Z/Y: annulla/ripeti   Ctrl+S: salva   Ctrl+R: ricarica   U: sblocca verificata   E/Esc: esci",
                                           "L: riferimento   T: adotta riferimento   G: rigenera bozze   V: valida   N: nuova provincia   P: nuova parte",
                                           "X: elimina parte   Q: aggancio   Trascina la mappa: sposta   Rotella: zoom   " + std::string(fps)};
    const auto help_size = render::MapRenderer::measure_text(help, s * 0.75f);
    const float inset = 12.0f * hud_.scale;
    const float help_x = static_cast<float>(w) - help_size[0] - 2 * pad - inset;
    const float help_y = static_cast<float>(h) - help_size[1] - 2 * pad - inset;
    renderer_->overlay_rect(help_x, help_y, help_size[0] + 2 * pad, help_size[1] + 2 * pad, render::Rgba{20, 18, 14, 170});
    renderer_->overlay_text(help_x + pad, help_y + pad, help, s * 0.75f, kTextDim);
}

void Application::sync_heraldry() {
    if (!sim_ || sim_->state().heraldry.revision == heraldry_revision_) return;
    heraldry_revision_ = sim_->state().heraldry.revision;
    refresh_state_symbols();
    ++card_revision_;  // the national panel's "Simbolo" shows the new version
}

void Application::frame() {
    sync_heraldry();    // ED-3.4: a new heraldic version anywhere refreshes the symbols shown
    poll_write_job();   // phase 2.13: a save written on another thread is reported when it ends
    poll_load_job();    // phase 2.14: a load read on another thread takes the game's place when it is ready
    if (poll_scan_job()) refresh_saves();  // phase 4.4: the files the catalog read on another thread
    poll_recovery();    // phase 4.4: the previous session's check, when it ends
    perform_pending();  // phase 2.13: a load or save asked for and shown as "in corso" is done now, outside the drawing
    if (shell_.scene() == Scene::Menu) {
        draw_menu();
        return;
    }
    if (shell_.scene() == Scene::Start) {
        draw_start();
        return;
    }
    const double ppd = camera_->pixels_per_unit() / pixel_scale_;
    render::FrameOptions options;
    options.mode = mode_;
    options.detail = map::choose_detail(ppd);
    options.show_rivers = show_rivers_;
    options.show_modern_borders = show_modern_borders_;
    options.show_occupation = show_occupation_;
    // Line widths and the occupation hatch in logical pixels: the same look at any display density (phase 2.4).
    options.line_scale = pixel_scale_;
    options.hatch_spacing = 9.0f * pixel_scale_;
    options.wide_lines = wide_lines_;
    // While editing, the live outlines replace the (last imported) selection highlight.
    if (has_selection_ && selection_.kind != game::PickKind::None && !editing()) {
        options.selection = render::Selection{selection_.layer, selection_.feature};
    }
    // Phase 2.6: the selected province's neighbours outlined lightly; a province of the state played selected in gold.
    neighbour_features_.clear();
    if (has_selection_ && province_selected_ && world_ && !editing()) {
        const world::ProvinceRecord& p = world_->provinces[*province_selected_];
        for (const std::uint32_t n : p.neighbors)
            if (n < world_->provinces.size()) neighbour_features_.push_back(world_->provinces[n].feature);
        options.neighbours = &neighbour_features_;
        const world::ProvinceState* st = campaign_ ? campaign_->state(p.id) : nullptr;
        options.selection_own = sim_ && st && !sim_->state().player.empty() && st->owner == sim_->state().player;
    }
    options.show_province_borders = show_province_borders_;
    // Sea zones are large: hovering highlights them only on the sea map.
    const bool hover_sea_zone = hover_.kind == game::PickKind::SeaZone && mode_ != render::MapMode::Seas;
    if (cursor_on_map_ && hover_.kind != game::PickKind::None && hover_.kind != game::PickKind::Sea && !hover_sea_zone && !editing()) {
        options.hover = render::Selection{hover_.layer, hover_.feature};
    }
    if (gpu_timer_) gpu_timer_->begin_frame();  // phase 2.8: the GPU's time, read a few frames later (never waits)
    refresh_offscreen_maps();  // minimap and the panel's header, only when they changed
    if (gpu_timer_) gpu_timer_->mark(render::GpuTimer::Offscreen);
    const Uint64 t_map = SDL_GetPerformanceCounter();
    renderer_->render(*camera_, options);
    if (gpu_timer_) gpu_timer_->mark(render::GpuTimer::Map);
    map_cpu_ms_ = static_cast<double>(SDL_GetPerformanceCounter() - t_map) * 1000.0 / static_cast<double>(SDL_GetPerformanceFrequency());
    draw_hud();
    rml_frame();  // RmlUi prototype, last: over the map and the native HUD
    if (gpu_timer_) gpu_timer_->end_frame();
}

bool Application::save_screenshot(const std::filesystem::path& path) {
    render::OffscreenTarget target;
    if (const std::string error = target.create(camera_->viewport_width(), camera_->viewport_height(), 4); !error.empty()) {
        std::cerr << error << "\n";
        return false;
    }
    // Settle first: labels avoid the panels of the previous frame, and emblems
    // decoded a few per frame must all be there.
    if (shell_.scene() == Scene::Menu) menu_anim_.finish();
    panel_slide_.advance(0, state_.open, false);  // the national panel where it comes to rest
    int settle = 0;
    do {
        emblems_pending_ = false;
        frame();
    } while (emblems_pending_ && ++settle < 60);
    target.bind();
    frame();
    std::vector<std::uint8_t> pixels = target.read_rgba();
    // The window is opaque: blending lowers the alpha of the framebuffer, which the
    // screen ignores but a BMP would keep. Save what the player sees.
    for (std::size_t i = 3; i < pixels.size(); i += 4) pixels[i] = 255;
    render::OffscreenTarget::unbind();
    SDL_Surface* surface = SDL_CreateSurfaceFrom(target.width(), target.height(), SDL_PIXELFORMAT_ABGR8888,
                                                 pixels.data(), target.width() * 4);
    const bool ok = surface != nullptr && SDL_SaveBMP(surface, path.string().c_str());
    if (!ok) std::cerr << "cannot save " << path.generic_string() << ": " << SDL_GetError() << "\n";
    SDL_DestroySurface(surface);
    return ok;
}

int Application::run() {
    if (!init()) return 1;
    bool script_ok = true;
    if (!options_.editor_script.empty()) script_ok = run_editor_script(options_.editor_script);
    if (!script_ok && options_.screenshot.empty()) return 1;
    if (!options_.screenshot.empty()) {
        // Pump events once so the (hidden) window reports its real size.
        SDL_Event event;
        while (SDL_PollEvent(&event)) handle(event);
        return save_screenshot(options_.screenshot) && script_ok ? 0 : 1;
    }
    int frames = 0;
    double cpu_seconds = 0.0;  // time spent building and submitting frames (excludes vsync wait)
    Uint64 last = SDL_GetTicksNS();
    const Uint64 started = last;
    while (running_) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) handle(event);
        if (shell_.quit_requested()) running_ = false;  // "Esci" confirmed: leave the loop, the destructor releases everything
        if (!running_) break;
        const Uint64 before = SDL_GetTicksNS();
        frame();
        cpu_seconds += static_cast<double>(SDL_GetTicksNS() - before) / 1e9;
        SDL_GL_SwapWindow(window_);
        const Uint64 now = SDL_GetTicksNS();
        const double dt = static_cast<double>(now - last) / 1e9;
        last = now;
        // The calendar does not run behind the menu nor during the pause. The clock turns real time into
        // whole days; the world changes only through the simulation's rules.
        step_simulation(dt);
        if (dt > 0) fps_ = fps_ * 0.9 + (1.0 / dt) * 0.1;
        if (options_.frames > 0 && ++frames >= options_.frames) running_ = false;
    }
    if (options_.frames > 0 && frames > 0) {
        const double wall = static_cast<double>(SDL_GetTicksNS() - started) / 1e9;
        if (sim_)
            std::printf("campaign: %s after %llu simulated days (clock %s, speed %d)\n", sim::format_iso(sim_->state().date()).c_str(),
                        static_cast<unsigned long long>(sim_->state().days_run), clock_.paused() ? "paused" : "running", clock_.speed());
        std::printf("frames: %d, average frame %.2f ms (%.1f fps), draw submission %.2f ms\n", frames,
                    wall / frames * 1000.0, frames / wall, cpu_seconds / frames * 1000.0);
    }
    if (const gl::GLenum error = gl::GetError(); error != gl::kNoError) {
        std::cerr << "OpenGL error " << error << " at exit\n";
        return 1;
    }
    if (shell_.quit_requested()) std::cout << "AETERNUM: exit from the main menu" << std::endl;
    return 0;
}

}  // namespace aeternum::app
