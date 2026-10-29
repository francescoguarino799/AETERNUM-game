#include "app/application.hpp"

#include <cmath>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <iostream>
#include <sstream>

#include "app/version.hpp"
#include "sim/ai.hpp"
#include "sim/economy.hpp"
#include "sim/journal.hpp"
#include "game/seas.hpp"
#include "geodata/raster.hpp"
#include "map/lod.hpp"
#include "map/text.hpp"
#include "provinces/sha256.hpp"
#include "render/offscreen.hpp"
#include "world/world_map_io.hpp"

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

std::vector<std::string> fold(const std::vector<std::string>& lines) {
    std::vector<std::string> out;
    out.reserve(lines.size());
    for (const std::string& line : lines) out.push_back(map::ascii_fold(line));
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
    // GL objects go while the context still exists: RmlUi, emblems, menu background, fonts, renderer.
    rml_stop();
    render::MapRenderer::destroy_texture(army_atlas_texture_);
    render::MapRenderer::destroy_texture(minimap_texture_);
    minis_.reset();  // meshes and shaders of the miniatures
    render::MapRenderer::destroy_texture(card_map_texture_);
    for (const auto& [file, t] : emblem_textures_) render::MapRenderer::destroy_texture(t.texture);
    render::MapRenderer::destroy_texture(menu_background_);
    logo_font_.reset();
    renderer_.reset();  // GL objects go before the context
    map_font_.reset();
    ui_font_.reset();
    if (context_ != nullptr) SDL_GL_DestroyContext(context_);
    if (menu_.quit) std::cout << "AETERNUM: textures, fonts, renderer and OpenGL context released" << std::endl;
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
    {
        geo::IssueLog time_log;
        if (auto time = sim::load_time_config(options_.root / "data/rules/time.json", time_log)) clock_ = sim::SimulationClock(*time);
        for (const geo::Issue& issue : time_log.items()) std::cerr << "time: " << issue.message << " (prototype speeds used)\n";
    }
    {
        geo::IssueLog rules_log;
        economy_rules_ = sim::load_economy_rules(options_.root / "data/rules/economy.json", rules_log);
        for (const geo::Issue& issue : rules_log.items()) std::cerr << "economy: " << issue.message << "\n";
        geo::IssueLog currency_log;  // without the rules every treasury stays in ducati di conto
        currency_rules_ = sim::load_currency_rules(options_.root / "data/rules/currencies.json", currency_log);
        for (const geo::Issue& issue : currency_log.items()) std::cerr << "currencies: " << issue.message << "\n";
        geo::IssueLog goods_log;  // without the rules there are no goods nor markets
        goods_rules_ = sim::load_goods_rules(options_.root / "data/rules/goods.json", goods_log);
        for (const geo::Issue& issue : goods_log.items()) std::cerr << "goods: " << issue.message << "\n";
        geo::IssueLog trade_log;  // without the rules every market trades alone
        trade_rules_ = sim::load_trade_rules(options_.root / "data/rules/trade.json", trade_log);
        for (const geo::Issue& issue : trade_log.items()) std::cerr << "trade: " << issue.message << "\n";
        geo::IssueLog merchant_log;  // without the rules the trade between markets stays automatic (phase 3)
        merchant_rules_ = sim::load_merchant_rules(options_.root / "data/rules/merchants.json", merchant_log);
        for (const geo::Issue& issue : merchant_log.items()) std::cerr << "merchants: " << issue.message << "\n";
        geo::IssueLog policy_log;  // without the rules no duties, concessions or trade treaties
        policy_rules_ = sim::load_policy_rules(options_.root / "data/rules/trade_policy.json", policy_log);
        for (const geo::Issue& issue : policy_log.items()) std::cerr << "trade policy: " << issue.message << "\n";
        geo::IssueLog crisis_log;  // without the rules no crisis is recognised (the imbalances stay)
        crisis_rules_ = sim::load_crisis_rules(options_.root / "data/rules/crises.json", crisis_log);
        for (const geo::Issue& issue : crisis_log.items()) std::cerr << "crises: " << issue.message << "\n";
    }
    {
        geo::IssueLog theme_log;  // thematic maps (docs/cartography.md): without the rules they stay closed
        theme_rules_ = game::load_theme_rules(options_.root / "data/rules/map_modes.json", theme_log);
        for (const geo::Issue& issue : theme_log.items()) std::cerr << "map modes: " << issue.message << "\n";
    }
    {
        // Armies (docs/military.md): the rules, and the land graph built once from the map.
        geo::IssueLog military_log;
        military_rules_ = sim::load_military_rules(options_.root / "data/rules/military.json", military_log, economy_rules_ ? &*economy_rules_ : nullptr);
        for (const geo::Issue& issue : military_log.items()) std::cerr << "military: " << issue.message << "\n";
        movement_graph_ = std::make_shared<sim::MovementGraph>(sim::MovementGraph::from_world(*world_));
        std::cout << "movement graph: " << movement_graph_->vertex_count() << " land provinces, " << movement_graph_->edge_count() << " land links\n";
    }
    {
        geo::IssueLog diplomacy_log;  // docs/diplomacy.md
        diplomacy_rules_ = sim::load_diplomacy_rules(options_.root / "data/rules/diplomacy.json", diplomacy_log);
        // Courts (docs/dynasties.md): their traits push the diplomatic AI.
        if (auto dyn = sim::load_dynasty_rules(options_.root / "data/rules/dynasty.json", options_.root / "data/rules/names.json", diplomacy_log)) {
            dynasty_rules_ = std::make_shared<const sim::DynastyRules>(std::move(*dyn));
            if (diplomacy_rules_) diplomacy_rules_->dynasty = dynasty_rules_;
            // Internal politics (docs/politics/README.md): without its rules the states have no institutions.
            geo::IssueLog politics_log;
            politics_rules_ = sim::load_politics_rules(options_.root / "data/rules/politics.json", options_.root / "data/rules/political_names.json", politics_log);
            for (const geo::Issue& issue : politics_log.items()) std::cerr << "politics: " << issue.message << "\n";
        }
        // Court events in Lua (docs/scripting.md): read once; a broken script is said and skipped.
        std::string script_error;
        if (auto events = sim::CourtEvents::load(options_.root / "data/scripts/court.lua", script_error))
            court_events_ = std::make_shared<sim::CourtEvents>(std::move(*events));
        else
            std::cerr << "court events: " << script_error << " (no court events)\n";
        for (const geo::Issue& issue : diplomacy_log.items()) std::cerr << "diplomacy: " << issue.message << "\n";
    }
    // The map still works without a valid campaign: show it unowned.
    if (std::string campaign_error; !load_campaign_data(options_.campaign, campaign_error))
        campaign_warning_ = "Campagna non caricata: " + campaign_error;
    query_ = std::make_unique<game::MapQuery>(*world_);
    // Heraldry is not critical: without the registry every state shows the placeholder.
    geo::IssueLog heraldry_log;
    heraldry_ = heraldry::load_registry(options_.root / "data/heraldry/heraldry.json", heraldry_log);
    for (const geo::Issue& issue : heraldry_log.items()) std::cerr << "heraldry: " << issue.message << "\n";
    if (heraldry_) std::cout << "heraldry: " << heraldry_->records.size() << " records\n";
    show_emblems_ = options_.emblems;
    return true;
}

// The one way a campaign enters the game: at start (--campaign) and from
// "Nuova partita" in the menu. On failure the loaded campaign is kept.
void Application::reset_campaign() {
    game_started_ = false;
    campaign_ = nullptr;
    sim_.reset();
    notice_queue_.clear();  // the warnings of the previous campaign are not this one's
    journal_open_ = false;
    selected_army_ = 0;
    clear_route_preview();
}

bool Application::save_game(const std::string& file_name, const std::string& label, std::string& error) {
    if (!sim_) {
        error = "nessuna partita in corso";
        return false;
    }
    sim::SaveMeta meta;
    meta.game_version = kVersion;
    meta.label = label;
    std::ifstream in(options_.root / "data/campaigns" / sim_->state().scenario / "campaign.json", std::ios::binary);
    std::ostringstream text;
    text << in.rdbuf();
    meta.scenario_sha256 = provinces::sha256_hex(text.str());
    const bool ok = sim::write_save(*sim_, meta, saves_dir_ / file_name, error);
    if (ok) std::cout << "saved " << (saves_dir_ / file_name).generic_string() << " (" << sim::format_iso(sim_->state().date()) << ")\n";
    return ok;
}

bool Application::load_game(const std::filesystem::path& file, std::string& error) {
    std::vector<std::string> warnings;
    sim::SaveMeta meta;
    auto loaded = sim::load_save(file, options_.root, error, warnings, &meta);
    if (!loaded) return false;
    std::ifstream in(options_.root / "data/campaigns" / meta.scenario / "campaign.json", std::ios::binary);
    std::ostringstream text;
    text << in.rdbuf();
    if (!meta.scenario_sha256.empty() && provinces::sha256_hex(text.str()) != meta.scenario_sha256)
        warnings.push_back("lo scenario è cambiato dopo il salvataggio");
    reset_campaign();
    sim_.emplace(std::move(*loaded));
    sim::install_core_rules(*sim_);  // the same rules as a new game; its events are in the save
    install_systems();  // as a new game; the saved economy, armies and diplomacy are kept
    campaign_ = &sim_->state().campaign;
    options_.campaign = meta.scenario;
    autosave_mark_ = sim_->state().months_run;
    has_selection_ = false;
    close_state_card();
    apply_mode(render::MapMode::Political);
    scene_ = Scene::Map;
    game_started_ = true;
    menu_.screen = game::MenuScreen::Main;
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
    std::string note = "Partita caricata: " + file.filename().string() + ", " + sim::format_it(sim_->state().date());
    for (const std::string& w : warnings) note += " — " + w;
    notify(note);
    std::cout << "loaded " << file.generic_string() << (warnings.empty() ? "" : " with warnings") << "\n";
    for (const std::string& w : warnings) std::cout << "  " << w << "\n";
    return true;
}

// The systems of a campaign after its core rules, for a new game and a loaded one:
// economy and its AI, armies and their AI (docs/military.md), diplomacy and its AI
// (docs/diplomacy.md). Installing reads nothing from the save: it only adds the rules.
void Application::install_systems() {
    if (economy_rules_) {
        sim::install_economy(*sim_, *economy_rules_, &*world_);
        if (currency_rules_) sim::install_currencies(*sim_, *currency_rules_);  // after the economy: converts its treasuries
        const bool merchants = goods_rules_ && trade_rules_ && merchant_rules_;
        if (goods_rules_)  // after the accounts of the month
            sim::install_goods(*sim_, *goods_rules_, &*world_, trade_rules_ ? &*trade_rules_ : nullptr, merchants ? &*merchant_rules_ : nullptr,
                               merchants && policy_rules_ ? &*policy_rules_ : nullptr);
        if (merchants) sim::install_merchants(*sim_, *merchant_rules_, *goods_rules_, *trade_rules_);
        if (merchants && policy_rules_) sim::install_policy(*sim_, *policy_rules_, *goods_rules_);
        if (goods_rules_ && crisis_rules_) sim::install_crises(*sim_, *crisis_rules_, *goods_rules_);
        sim::install_economic_ai(*sim_, *economy_rules_);
    }
    if (military_rules_ && movement_graph_) {
        sim::install_military(*sim_, *military_rules_, movement_graph_);
        if (economy_rules_) sim::install_military_ai(*sim_, *economy_rules_, *military_rules_, movement_graph_);
        if (dynasty_rules_) sim::install_dynasties(*sim_, *dynasty_rules_);
        if (dynasty_rules_ && politics_rules_) sim::install_politics(*sim_, *politics_rules_, *dynasty_rules_);
        if (diplomacy_rules_) {
            sim::install_diplomacy(*sim_, *diplomacy_rules_);
            sim::install_diplomatic_ai(*sim_, *diplomacy_rules_, *military_rules_, movement_graph_);
            if (court_events_)
                sim::install_court_events(*sim_, court_events_, std::make_shared<const sim::DiplomacyRules>(*diplomacy_rules_), dynasty_rules_);
        }
    }
}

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

void Application::maybe_autosave() {
    static constexpr int kMonths[] = {0, 1, 6, 12};
    const int every = kMonths[autosave_index_];
    if (!sim_ || every == 0 || sim_->state().months_run < autosave_mark_ + static_cast<std::uint64_t>(every)) return;
    autosave_mark_ = sim_->state().months_run;
    if (std::string error; save_game("autosave.json", "automatico", error)) notify("Salvataggio automatico: " + sim::format_it(sim_->state().date()));
    else notify("Salvataggio automatico non riuscito: " + error);
}

void Application::notify(const std::string& text) {
    map_notice_ = text;
    map_notice_until_ = SDL_GetTicksNS() + 5'000'000'000ull;
}

void Application::queue_notices(std::size_t log_from) {
    // Only warnings pop up; everything else waits in the journal (J). At high speed
    // a burst keeps the newest few rather than a queue that never ends.
    for (const sim::Notice& n : sim::notices(sim_->state(), log_from))
        if (n.warning) notice_queue_.push_back(sim::format_it(sim::from_serial(n.day)) + ": " + n.text);
    if (notice_queue_.size() > 4) notice_queue_.erase(notice_queue_.begin(), notice_queue_.end() - 4);
}

float Application::draw_journal(float top) {
    const float ps = pixel_scale_, size = 15.0f * ps, line = 21.0f * ps, pad = 14.0f * ps;
    const std::vector<sim::Notice> recent = sim::recent_notices(sim_->state(), 14);
    const float x = hud_.left_column, y = top + 12.0f * ps, w = std::min(620.0f * ps, hud_.panel.x0 - hud_.left_column - 20.0f * ps);
    const float h = pad * 2 + line * static_cast<float>(std::max<std::size_t>(recent.size(), 1) + 1);
    draw_ornate_frame({x, y, x + w, y + h}, render::Rgba{20, 16, 11, 246}, hud_.scale);
    float baseline = y + pad + 15.0f * ps;
    ui_text("Registro della campagna  (J: chiudi)", x + pad, baseline, 17.0f * ps, render::Rgba{214, 186, 120, 255});
    if (recent.empty()) ui_text("Ancora nessun avvenimento.", x + pad, baseline + line, size, render::Rgba{170, 158, 128, 255});
    const float max_w = w - 2 * pad;
    for (const sim::Notice& n : recent) {
        baseline += line;
        std::string text = sim::format_it(sim::from_serial(n.day)) + "  " + n.text;
        if (ui_width(text, size) > max_w) {
            while (text.size() > 4 && ui_width(text + "...", size) > max_w) {
                text.pop_back();
                while (!text.empty() && (static_cast<unsigned char>(text.back()) & 0xC0) == 0x80) text.pop_back();  // whole UTF-8 letters
            }
            text += "...";
        }
        const render::Rgba color = n.warning ? render::Rgba{224, 132, 104, 255} : n.own ? render::Rgba{236, 224, 196, 255} : render::Rgba{170, 158, 128, 255};
        ui_text(text, x + pad, baseline, size, color);
    }
    return y + h;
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
}

bool Application::load_campaign_data(const std::string& id, std::string& error) {
    geo::IssueLog log;
    auto campaign = world::load_campaign(options_.root / "data/campaigns" / id / "campaign.json", log);
    if (campaign) world::validate_campaign(*campaign, *world_, log);
    if (!campaign || log.has_errors()) {
        error = log.items().empty() ? "campaign " + id + " not found" : log.items().front().message;
        for (const geo::Issue& issue : log.items()) std::cerr << "campaign: " << issue.message << "\n";
        return false;
    }
    // A new simulation every time: a new game starts from the scenario, not from the last state.
    sim::Setup setup;
    setup.scenario = id;
    setup.seed = options_.seed;
    setup.end = clock_.config().end_date;  // data/rules/time.json
    sim_.emplace(std::move(*campaign), setup);
    notice_queue_.clear();
    selected_army_ = 0;
    clear_route_preview();
    sim::install_core_rules(*sim_);
    const sim::DataEvents events = sim::schedule_documented_events(*sim_);
    install_systems();
    campaign_ = &sim_->state().campaign;
    autosave_mark_ = 0;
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
    const auto image = heraldry::decode_image(options_.root / file, error);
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
    if (const std::string missing = gl::load(&gl_proc); !missing.empty()) {
        fail("OpenGL function not available: " + missing);
        return false;
    }
    std::cout << "OpenGL " << reinterpret_cast<const char*>(gl::GetString(gl::kVersion)) << " | "
              << reinterpret_cast<const char*>(gl::GetString(gl::kRenderer)) << "\n";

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
    vsync_ = options_.vsync;
    load_menu_assets();
    if (!options_.saves.empty()) {
        saves_dir_ = options_.saves;
    } else if (char* pref = SDL_GetPrefPath("AETERNUM", "AETERNUM")) {
        saves_dir_ = std::filesystem::path(pref) / "saves";
        SDL_free(pref);
    } else {
        saves_dir_ = options_.root / "saves";
    }
    std::cout << "saves: " << saves_dir_.generic_string() << "\n";
    scene_ = options_.skip_menu ? Scene::Map : Scene::Menu;
    game_started_ = options_.skip_menu && sim_.has_value();
    if (scene_ == Scene::Menu) open_menu();
    if (options_.select) select_at(*options_.select);
    if (!options_.edit_province.empty()) start_editor(options_.edit_province);
    if (options_.rmlui) {
        // A test mode: the game goes on without it when it cannot start.
        if (std::string error; !rml_start(error)) std::cerr << "AETERNUM: " << error << "\n";
    }
    return true;
}

void Application::load_terrain() {
    const std::filesystem::path dir = geodata::terrain_dir(options_.root);
    std::string error;
    const auto land = geodata::read_image_file(dir / "land.aetimg", error);
    const auto sea = land ? geodata::read_image_file(dir / "sea.aetimg", error) : std::nullopt;
    if (!land || !sea || land->channels != 4 || sea->channels != 3 || land->width != sea->width || land->height != sea->height) {
        std::cout << "terrain: not loaded (" << (error.empty() ? "images of different sizes or channels" : error)
                  << "); run aeternum_import terrain. The map is drawn without relief images.\n";
        return;
    }
    const double lon_scale = projection_->forward({1.0, 0.0}).x - projection_->forward({0.0, 0.0}).x;
    if (!renderer_->set_terrain(land->width, land->height, land->pixels.data(), sea->pixels.data(), lon_scale))
        std::cout << "terrain: the GPU cannot hold " << land->width << "x" << land->height << " images; the map is drawn without them\n";
    else
        std::cout << "terrain: " << land->width << "x" << land->height << " Natural Earth images loaded\n";
}

void Application::apply_mode(render::MapMode mode) {
    mode_ = mode;
    const world::Campaign* campaign = campaign_ ? &*campaign_ : nullptr;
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
    renderer_->set_province_occupiers(to_render(game::occupation_colors(*world_, campaign)));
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
    selection_ = query_->pick(point);
    selection_point_ = point;
    has_selection_ = true;
    // The national panel follows the click; the camera is never moved by it. A click
    // on another province of the state already shown opens that province's tab.
    const game::StateSelection picked = game::select_state(campaign_ ? &*campaign_ : nullptr, *world_, selection_);
    const bool same_state = picked.open && state_.open && !picked.owner.empty() && picked.owner == state_.owner;
    state_ = picked;
    card_scroll_ = 0;
    // On a thematic map the click asks about the province: its tab opens with what the map shows.
    card_tab_request_ = same_state || render::thematic(mode_) ? "Provincia" : "Panoramica";
    update_state_highlight();
}

void Application::handle(const SDL_Event& event) {
    if (scene_ == Scene::Menu) {
        // Quit and resize behave as on the map; everything else belongs to the menu.
        if (event.type != SDL_EVENT_QUIT && event.type != SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED) {
            menu_handle(event);
            return;
        }
    } else if (scene_ == Scene::Start) {
        // The start screen has its own panels and its own map clicks (start_ui.cpp).
        if (event.type != SDL_EVENT_QUIT && event.type != SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED) {
            start_handle(event);
            return;
        }
    } else if (event.type == SDL_EVENT_KEY_DOWN && event.key.key == SDLK_F10 && !editing()) {
        open_menu();
        return;
    }
    if (editor_handle(event)) return;
    // RmlUi prototype: an event the UI used (a press on a button, the wheel over a
    // panel) does not reach the map; a press that started a map drag ends it.
    if (rml_handle(event)) {
        if (event.type == SDL_EVENT_MOUSE_BUTTON_UP) dragging_ = false;
        return;
    }
    switch (event.type) {
        case SDL_EVENT_QUIT:
            running_ = false;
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
            const bool on_ui = on_state_card(event.button.x, event.button.y) || over_hud(px, py);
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
            if (event.button.button == SDL_BUTTON_LEFT && !drag_moved_ && state_card_click(event.button.x, event.button.y)) {
                dragging_ = false;
                break;
            }
            if (event.button.button == SDL_BUTTON_LEFT && !drag_moved_ && show_debug_ && (SDL_GetModState() & SDL_KMOD_SHIFT) != 0) {
                // Development tool (F3 open): Shift+click gives the province to the state of the open card.
                const game::PickResult hit = query_->pick(to_lonlat(event.button.x, event.button.y));
                if (hit.province && state_.open && !state_.owner.empty()) change_owner(world_->provinces[*hit.province].id, state_.owner);
                dragging_ = false;
                break;
            }
            // Armies (docs/military.md): a left click on a marker selects the army,
            // a right click on the map shows the route of an order, again to confirm.
            if (event.button.button == SDL_BUTTON_LEFT && !drag_moved_ && army_panel_click(event.button.x, event.button.y)) {
                dragging_ = false;
                break;
            }
            if (event.button.button == SDL_BUTTON_LEFT && !drag_moved_ && army_click(event.button.x, event.button.y)) {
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
            cursor_on_map_ = !rml_over_ui() && !over_hud(mouse_x_, mouse_y_) && !on_state_card(event.motion.x, event.motion.y);
            hover_ = query_->pick(cursor_);
            break;
        case SDL_EVENT_MOUSE_WHEEL:
            if (on_state_card(event.wheel.mouse_x, event.wheel.mouse_y)) {
                card_scroll_ -= event.wheel.y * 48.0f * hud_.scale;  // the panel's page scrolls; the map stays
            } else if (over_hud(event.wheel.mouse_x * pixel_scale_, event.wheel.mouse_y * pixel_scale_)) {
                // the bars do not zoom the map under them
            } else if (event.wheel.y != 0.0f) {
                camera_->zoom_at(geo::Vec2{event.wheel.mouse_x * pixel_scale_, event.wheel.mouse_y * pixel_scale_},
                                 std::pow(1.2, static_cast<double>(event.wheel.y)));
            }
            break;
        case SDL_EVENT_KEY_DOWN: {
            const double step = 80.0 * pixel_scale_;
            const geo::Vec2 centre{camera_->viewport_width() * 0.5, camera_->viewport_height() * 0.5};
            switch (event.key.key) {
                case SDLK_1: apply_mode(render::MapMode::Physical); break;
                case SDLK_2: apply_mode(render::MapMode::Political); break;
                case SDLK_3: apply_mode(render::MapMode::Provinces); break;
                case SDLK_4: apply_mode(render::MapMode::Review); break;
                case SDLK_5: apply_mode(render::MapMode::Diagnostics); break;
                case SDLK_6: apply_mode(render::MapMode::Seas); break;
                case SDLK_7: apply_mode(render::MapMode::Economy); break;
                case SDLK_8: apply_mode(render::MapMode::Religion); break;
                case SDLK_9: apply_mode(render::MapMode::Evolution); break;
                case SDLK_K: show_straits_ = !show_straits_; break;
                case SDLK_C: show_emblems_ = !show_emblems_; break;
                case SDLK_B: show_modern_borders_ = !show_modern_borders_; break;
                case SDLK_R: show_rivers_ = !show_rivers_; break;
                case SDLK_H: camera_->fit_world(); break;
                case SDLK_J: journal_open_ = !journal_open_; break;
                case SDLK_RETURN: case SDLK_KP_ENTER: confirm_route(); break;
                case SDLK_BACKSPACE:  // stop the selected army of the player
                    if (selected_army_ != 0) run_army_action("stop");
                    break;
                case SDLK_DELETE:  // disband it: no more upkeep
                    if (selected_army_ != 0) run_army_action("disband");
                    break;
                case SDLK_ESCAPE:
                    // First Esc closes what is open on the map; with nothing open, the menu.
                    if (!route_preview_to_.empty()) {
                        clear_route_preview();
                    } else if (selected_army_ != 0) {
                        selected_army_ = 0;
                    } else if (journal_open_) {
                        journal_open_ = false;
                    } else if (has_selection_ || state_.open) {
                        has_selection_ = false;
                        close_state_card();
                    } else {
                        open_menu();
                    }
                    break;
                case SDLK_SPACE: clock_.toggle_pause(); break;
                case SDLK_PAGEUP: clock_.faster(); break;
                case SDLK_PAGEDOWN: clock_.slower(); break;
                case SDLK_F3: show_debug_ = !show_debug_; break;
                case SDLK_F1: show_help_ = !show_help_; break;
                case SDLK_F8: mini_gallery_ = !mini_gallery_; break;  // the miniatures side by side
                case SDLK_F7: {  // RmlUi prototype on and off (docs/rmlui-evaluation.md)
                    std::string error;
                    if (rml_) rml_stop();
                    else if (!rml_start(error)) notify(error);
                    break;
                }
                case SDLK_F5: {  // manual save, named by the real time
                    const std::time_t t = std::time(nullptr);
                    char name[64];
                    std::strftime(name, sizeof name, "partita-%Y%m%d-%H%M%S.json", std::localtime(&t));
                    if (std::string error; save_game(name, "manuale", error)) notify(std::string("Partita salvata: ") + name);
                    else notify("Salvataggio non riuscito: " + error);
                    break;
                }
                case SDLK_E:
                    if (has_selection_ && selection_.province) {
                        start_editor(world_->provinces[*selection_.province].id);
                    } else {
                        std::cout << "editor: select a province first, then press E\n";
                    }
                    break;
                case SDLK_LEFT: case SDLK_A: camera_->pan_pixels(step, 0); break;
                case SDLK_RIGHT: case SDLK_D: camera_->pan_pixels(-step, 0); break;
                case SDLK_UP: case SDLK_W: camera_->pan_pixels(0, step); break;
                case SDLK_DOWN: case SDLK_S: camera_->pan_pixels(0, -step); break;
                case SDLK_EQUALS: case SDLK_PLUS: case SDLK_KP_PLUS: camera_->zoom_at(centre, 1.25); break;
                case SDLK_MINUS: case SDLK_KP_MINUS: camera_->zoom_at(centre, 0.8); break;
                case SDLK_F12: {
                    std::error_code ec;
                    std::filesystem::create_directories(options_.root / "screenshots", ec);
                    const auto path = options_.root / "screenshots" / ("aeternum_" + std::to_string(SDL_GetTicks()) + ".bmp");
                    if (save_screenshot(path)) {
                        const geo::LonLat c = projection_->inverse(camera_->center());
                        std::cout << "saved " << path.generic_string() << " (view " << c.lon << "," << c.lat << ","
                                  << camera_->pixels_per_unit() / pixel_scale_ << ")\n";
                    }
                    break;
                }
                default: break;
            }
            break;
        }
        default:
            break;
    }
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
    layout_frame_hud();
    const bool rml = rml_active();
    // Map names keep clear of the fixed parts and of the panel (as drawn last frame).
    if (scene_ == Scene::Map) {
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
    if (!editing()) draw_armies();
    renderer_->flush_overlay();  // the interface covers the labels
    draw_frame();
    // With the RmlUi prototype on, its bar and panel stand in for the native ones.
    if (!rml) draw_strategic_bar();
    const float bar = rml ? rml_bar_height() : hud_.top_bar.y1 + 2.0f * pixel_scale_;
    draw_notice(bar);
    if (!editing()) {
        draw_rail();
        draw_minimap();
    }
    // The army panel stands in the left column, under the journal when it is open.
    float left_column = bar + 14.0f * pixel_scale_;
    if (journal_open_ && sim_ && !editing()) left_column = draw_journal(bar) + 12.0f * pixel_scale_;
    if (!editing()) draw_army_panel(left_column);
    if (show_debug_) draw_debug_panel(bar);
    if (mode_ == render::MapMode::Political && !editing() && show_legend_) draw_political_legend();
    if (render::thematic(mode_) && !editing()) draw_thematic_legend();  // a thematic map is read through its legend: always shown
    if ((mode_ == render::MapMode::Political || mode_ == render::MapMode::Physical || render::thematic(mode_)) && !editing() && !rml) {
        draw_state_card(bar);
    } else {
        card_drawn_ = false;
        card_tab_boxes_.clear();
        card_action_boxes_.clear();
        card_relation_boxes_.clear();
    }
    if (mode_ == render::MapMode::Review && !editing()) draw_legend(bar);
    if (mode_ == render::MapMode::Diagnostics && !editing()) draw_diagnostic_legend(bar);
    if (mode_ == render::MapMode::Seas && !editing()) draw_sea_legend(bar);
    if (scene_ == Scene::Map && !editing() && !rml) draw_map_lens();  // after the panel: it stands beside it
    // The compass gives way to the national panel, which occupies the right side.
    if (!editing() && !card_drawn_ && !(rml && state_.open)) draw_compass(static_cast<float>(w) - 86.0f * pixel_scale_, static_cast<float>(h) - 96.0f * pixel_scale_,
                                 40.0f * pixel_scale_);
    if (show_help_ || editing()) draw_help();
    if (mini_gallery_ && !editing()) draw_mini_gallery();
    editor_draw_hud(s * 0.85f, pad, bar + pad);
    // Tooltips last: the interface's own, otherwise what is under the cursor on the map.
    if (!editing()) {
        if (tooltip_) draw_hud_tooltip();
        else if (cursor_on_map_) draw_map_tooltip();
    }
    renderer_->end_overlay();
}

void Application::draw_debug_panel(float top) {
    const float s = kTextScale * pixel_scale_;
    const float pad = 10.0f * pixel_scale_;
    const double ppd = camera_->pixels_per_unit() / pixel_scale_;
    std::vector<std::string> header = {
        std::string("AETERNUM ") + kVersion + "  |  " + world_->source_summary + "  |  proiezione " +
            (projection_->name() == "equirectangular" ? std::string("equirettangolare") : std::string(projection_->name())),
        std::string("Mappa: ") + mode_name(mode_) + "  (1 Fisica, 2 Politica, 3 Province, 4 Revisione, 5 Diagnostica, 6 Mari, 7 Economia, 8 Religione, 9 Evoluzione)   Dettaglio: " +
            std::string(map::detail_name(map::choose_detail(ppd))) +
            (show_modern_borders_ ? "   Confini moderni: SI (riferimento)" : ""),
    };
    if (campaign_) header.push_back("Campagna: " + campaign_->name + " [" + campaign_->status + ", non verificata]");
    if (!campaign_warning_.empty()) header.push_back(campaign_warning_);
    if (cursor_on_map_) header.push_back("Cursore: " + map::format_lonlat(cursor_.lon, cursor_.lat));
    // Development view of the selection: territorial rule, confidence, sources (docs/history.md).
    for (std::string& line : selection_sources()) header.push_back(std::move(line));
    if (mode_ == render::MapMode::Diagnostics && diagnostics_ && has_selection_ && selection_.province) {
        // Findings of the selected province, worst first (at most four).
        const auto found = diagnostics_->of(world_->provinces[*selection_.province].id);
        header.push_back("Validazione di " + world_->provinces[*selection_.province].name + ": " +
                         (found.empty() ? std::string("nessuna segnalazione") : std::to_string(found.size()) + " segnalazioni"));
        for (std::size_t k = 0; k < found.size() && k < 4; ++k) {
            std::string text = std::string(game::severity_name(found[k]->severity)) + "  " + found[k]->code + ": " + found[k]->message;
            if (text.size() > 96) text = text.substr(0, 93) + "...";
            header.push_back(std::move(text));
        }
    }
    header = fold(header);
    const auto header_size = render::MapRenderer::measure_text(header, s);
    renderer_->overlay_rect(12.0f * pixel_scale_, top + 4.0f * pixel_scale_, header_size[0] + 2 * pad, header_size[1] + 2 * pad, kPanel);
    renderer_->overlay_text(12.0f * pixel_scale_ + pad, top + 4.0f * pixel_scale_ + pad, header, s, kText);
}

void Application::draw_legend(float top) {
    const int w = camera_->viewport_width();
    const float s = kTextScale * pixel_scale_;
    const float pad = 10.0f * pixel_scale_;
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
        const float box_w = 24.0f * pixel_scale_;
        float width = render::MapRenderer::measure_text({"Stato dei confini"}, s)[0];
        for (const Entry& e : entries) width = std::max(width, render::MapRenderer::measure_text({e.label}, s)[0] + box_w + pad);
        const float x = static_cast<float>(w) - width - 2 * pad - 12.0f * pixel_scale_;
        const float y = top + 2 * pad;
        renderer_->overlay_rect(x - pad, y - pad, width + 2 * pad, line * 7 + 2 * pad, kPanel);
        renderer_->overlay_text(x, y, {"Stato dei confini"}, s, kText);
        for (std::size_t i = 0; i < std::size(entries); ++i) {
            const float row = y + line * static_cast<float>(i + 1);
            renderer_->overlay_rect(x, row + 2.0f * pixel_scale_, box_w, line - 6.0f * pixel_scale_, entries[i].color);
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
    const float s = kTextScale * pixel_scale_;
    const float pad = 10.0f * pixel_scale_;
    const float line = 12.0f * s;
    const float box_w = 24.0f * pixel_scale_;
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
    const float x = static_cast<float>(w) - width - 2 * pad - 12.0f * pixel_scale_;
    const float y = top + 2 * pad;
    const float rows = static_cast<float>(head.size() + entries.size());
    renderer_->overlay_rect(x - pad, y - pad, width + 2 * pad, line * rows + 2 * pad, kPanel);
    renderer_->overlay_text(x, y, {head[0]}, s, kText);
    renderer_->overlay_text(x, y + line, {head[1], head[2]}, s, kTextDim);
    for (std::size_t i = 0; i < entries.size(); ++i) {
        const float row = y + line * static_cast<float>(head.size() + i);
        renderer_->overlay_rect(x, row + 2.0f * pixel_scale_, box_w, line - 6.0f * pixel_scale_, entries[i].first);
        renderer_->overlay_text(x + box_w + pad, row, {entries[i].second}, s, kTextDim);
    }
}

void Application::draw_help() {
    const int w = camera_->viewport_width();
    const int h = camera_->viewport_height();
    const float s = kTextScale * pixel_scale_;
    const float pad = 10.0f * pixel_scale_;
    char fps[32];
    std::snprintf(fps, sizeof fps, "%.0f fps", fps_);
    const std::vector<std::string> help =
        editing() ? std::vector<std::string>{
                        "Trascina un vertice: sposta (Alt: solo questa provincia)   Ctrl+clic: aggiungi   Canc: elimina",
                        "Ctrl+Z/Y: annulla/ripeti   Ctrl+S: salva   Ctrl+R: ricarica   U: sblocca verificata   E/Esc: esci",
                        "L: riferimento   T: adotta riferimento   G: rigenera bozze   V: valida   N: nuova provincia   P: nuova parte",
                        "X: elimina parte   Q: aggancio   Trascina la mappa: sposta   Rotella: zoom   " + std::string(fps)}
                  : std::vector<std::string>{
                        "Trascina: sposta   Rotella/+-: zoom   Clic: seleziona (scheda dello Stato)   Esc: chiudi   1-6: mappe   K: stretti   C: stemmi   E: editor   F5: salva   Esc/F10: menu",
                        "Spazio: pausa   PagSu/PagGiù: velocità   J: registro   Esercito: clic per sceglierlo, clic destro per l'ordine   B: confini moderni   R: fiumi   H: mondo   F3: dati   F12: screenshot   " +
                            std::string(fps)};
    // Bottom-right, so it never collides with the header or the selection panel.
    const auto help_size = render::MapRenderer::measure_text(help, s * 0.75f);
    const float inset = 12.0f * pixel_scale_;
    if (ui_font_ && ui_font_->loaded() && !editing()) {
        const float size = 14.0f * pixel_scale_, line = 18.0f * pixel_scale_;
        float width = 0;
        for (const std::string& l : help) width = std::max(width, ui_width(l, size));
        const float hx = static_cast<float>(w) - width - 2 * pad - inset;
        const float hy = static_cast<float>(h) - line * static_cast<float>(help.size()) - 2 * pad - inset;
        renderer_->overlay_rect(hx, hy, width + 2 * pad, line * static_cast<float>(help.size()) + 2 * pad, render::Rgba{24, 20, 16, 200});
        for (std::size_t i = 0; i < help.size(); ++i) {
            ui_text(help[i], hx + pad, hy + pad + line * static_cast<float>(i) + size * 0.85f, size, render::Rgba{200, 188, 156, 255});
        }
        return;
    }
    const float help_x = static_cast<float>(w) - help_size[0] - 2 * pad - inset;
    const float help_y = static_cast<float>(h) - help_size[1] - 2 * pad - inset;
    renderer_->overlay_rect(help_x, help_y, help_size[0] + 2 * pad, help_size[1] + 2 * pad, render::Rgba{20, 18, 14, 170});
    renderer_->overlay_text(help_x + pad, help_y + pad, help, s * 0.75f, kTextDim);
}

void Application::frame() {
    if (scene_ == Scene::Menu) {
        draw_menu();
        return;
    }
    if (scene_ == Scene::Start) {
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
    // While editing, the live outlines replace the (last imported) selection highlight.
    if (has_selection_ && selection_.kind != game::PickKind::None && !editing()) {
        options.selection = render::Selection{selection_.layer, selection_.feature};
    }
    // Sea zones are large: hovering highlights them only on the sea map.
    const bool hover_sea_zone = hover_.kind == game::PickKind::SeaZone && mode_ != render::MapMode::Seas;
    if (cursor_on_map_ && hover_.kind != game::PickKind::None && hover_.kind != game::PickKind::Sea && !hover_sea_zone && !editing()) {
        options.hover = render::Selection{hover_.layer, hover_.feature};
    }
    refresh_offscreen_maps();  // minimap and the panel's header, only when they changed
    renderer_->render(*camera_, options);
    draw_hud();
    rml_frame();  // RmlUi prototype, last: over the map and the native HUD
}

bool Application::save_screenshot(const std::filesystem::path& path) {
    render::OffscreenTarget target;
    if (const std::string error = target.create(camera_->viewport_width(), camera_->viewport_height(), 4); !error.empty()) {
        std::cerr << error << "\n";
        return false;
    }
    // Settle first: labels avoid the panels of the previous frame, and emblems
    // decoded a few per frame must all be there.
    if (scene_ == Scene::Menu) menu_anim_.finish(menu_.focus, menu_.screen != game::MenuScreen::Main);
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
        if (menu_.quit) running_ = false;  // "Esci" confirmed: leave the loop, the destructor releases everything
        if (!running_) break;
        const Uint64 before = SDL_GetTicksNS();
        frame();
        cpu_seconds += static_cast<double>(SDL_GetTicksNS() - before) / 1e9;
        SDL_GL_SwapWindow(window_);
        const Uint64 now = SDL_GetTicksNS();
        const double dt = static_cast<double>(now - last) / 1e9;
        last = now;
        // The calendar does not run behind the menu. The clock turns real time into
        // whole days; the world changes only through the simulation's rules.
        if (scene_ == Scene::Map && sim_) {
            const int days = clock_.due(dt);
            if (days > 0) {
                const std::size_t log_from = sim_->state().log.size();
                apply_report(sim_->run(days));
                queue_notices(log_from);
                maybe_autosave();
            }
        }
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
    if (menu_.quit) std::cout << "AETERNUM: exit from the main menu" << std::endl;
    return 0;
}

}  // namespace aeternum::app
