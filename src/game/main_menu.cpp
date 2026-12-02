#include "game/main_menu.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <map>
#include <sstream>

#include <nlohmann/json.hpp>

#include "game/start_screen.hpp"
#include "provinces/sha256.hpp"
#include "world/campaign.hpp"

namespace aeternum::game {

namespace {

// Phase 2.13: the order of the brief (new, load, continue, scenarios, options, quit), with the encyclopedia and the
// credits of phase 2.3 kept before the last entry.
constexpr std::array<MenuEntry, kMenuEntries> kEntries{{
    {"menu.new", "Nuova partita", "game.new", "Scegli lo scenario, poi la nazione, poi gioca.", MenuAction::NewGame},
    {"menu.load", "Carica partita", "game.load", "Tutti i salvataggi, con ricerca, ordine e filtri.", MenuAction::Load},
    {"menu.continue", "Continua", "game.continue", "Riprende il salvataggio valido più recente.", MenuAction::Continue},
    {"menu.scenarios", "Scenari", "game.scenarios", "Gli scenari disponibili, con i loro dati e la mappa.", MenuAction::Scenarios},
    {"menu.options", "Opzioni", "app.options", "Schermo, interfaccia e salvataggio automatico.", MenuAction::Options},
    {"menu.encyclopedia", "Enciclopedia", "app.encyclopedia", "Gli Stati dello scenario e le fonti dei dati.", MenuAction::Encyclopedia},
    {"menu.credits", "Crediti", "app.credits", "Licenze, dati e immagini di terzi.", MenuAction::Credits},
    {"menu.quit", "Esci", "app.quit", "Chiude AETERNUM, dopo una conferma.", MenuAction::Quit},
}};

constexpr std::array<PauseEntry, kPauseEntries> kPause{{
    {"pause.resume", "Riprendi", "game.resume", "Torna alla mappa: il tempo riparte da dove si era fermato.", PauseAction::Resume},
    {"pause.save", "Salva", "game.save", "Salva con un nome, o sostituisci un salvataggio (dopo una conferma).", PauseAction::Save},
    {"pause.load", "Carica", "game.load", "Apri un salvataggio: la partita in corso viene sostituita, dopo una conferma.", PauseAction::Load},
    {"pause.options", "Opzioni", "app.options", "Schermo, interfaccia e salvataggio automatico.", PauseAction::Options},
    {"pause.abandon", "Abbandona", "game.abandon", "Torna al menu principale, dopo una conferma. I salvataggi restano.", PauseAction::Abandon},
}};

std::string strip_links(std::string cell) {
    // [text](url) -> text ; `code` -> code ; **bold** -> bold
    std::string out;
    for (std::size_t i = 0; i < cell.size(); ++i) {
        if (cell[i] == '[') {
            const auto close = cell.find("](", i);
            const auto end = close == std::string::npos ? std::string::npos : cell.find(')', close);
            if (end != std::string::npos) {
                out += cell.substr(i + 1, close - i - 1);
                i = end;
                continue;
            }
        }
        if (cell[i] != '`' && cell[i] != '*') out += cell[i];  // code and emphasis marks
    }
    const auto a = out.find_first_not_of(' '), b = out.find_last_not_of(' ');
    return a == std::string::npos ? std::string{} : out.substr(a, b - a + 1);
}

}  // namespace

const std::array<MenuEntry, kMenuEntries>& main_menu_entries() { return kEntries; }
const std::array<PauseEntry, kPauseEntries>& pause_menu_entries() { return kPause; }

MenuColumnLayout layout_menu_column(float width, float height, std::size_t entries, float title_width) {
    MenuColumnLayout l;
    // Margins of the design system: 48 units on a comfortable window, 32 on a small one.
    const float pad_x = width >= 1200 ? 48.0f : 32.0f, pad_y = height >= 700 ? 48.0f : 32.0f;
    // A share of the window, never narrower than the title with its margins (nor wider than the window).
    const float column_w = std::min(std::max(std::clamp(width * 0.27f, kMenuColumnMin, kMenuColumnMax), pad_x + title_width + 32.0f), width);
    l.column = {0, 0, column_w, height};
    const float inner_x0 = pad_x, inner_x1 = column_w - 32.0f;

    // Title (IM FELL, display size; one step down in a short window), then the line under it.
    l.title_size = height >= 600 ? 48.0f : 40.0f;
    const float title_h = l.title_size * 1.15f;
    l.title = {inner_x0, pad_y, inner_x1, pad_y + title_h};
    l.subtitle = height >= 520;
    float y = l.title.y1;
    if (l.subtitle) {
        l.subtitle_box = {inner_x0, y + 4.0f, inner_x1, y + 4.0f + 22.0f};
        y = l.subtitle_box.y1;
    }

    // Footer at the bottom of the column.
    l.footer = {inner_x0, height - pad_y - 40.0f, inner_x1, height - pad_y};

    // Entries: prominent controls when the window allows, standard or compact otherwise; a third of the way down when
    // there is room (the title stands alone above them), right under the title when there is not.
    const float n = static_cast<float>(entries);
    const float top_min = y + 32.0f;
    for (const float h : {46.0f, 38.0f, 30.0f}) {
        l.entry_height = h;
        const float block = n * (h + 4.0f) - (entries > 0 ? 4.0f : 0.0f);
        const float top_max = l.footer.y0 - 24.0f - block;
        if (top_max >= top_min || h == 30.0f) {
            const float top = std::max(top_min, std::min(std::max(top_min, height * 0.38f), top_max));
            l.entries.clear();
            for (std::size_t i = 0; i < entries; ++i) {
                const float ey = top + static_cast<float>(i) * (h + 4.0f);
                l.entries.push_back({inner_x0 - 12.0f, ey, inner_x1 + 12.0f, ey + h});
            }
            break;
        }
    }

    // The page beside the column, as wide as useful; over the column when the window is too narrow for both.
    const float px0 = column_w + 32.0f;
    const float pw = std::min(width - px0 - pad_x, kMenuPageMax);
    if (pw >= kMenuPageMin) {
        l.page = {px0, pad_y, px0 + pw, height - pad_y};
    } else {
        l.page_covers_column = true;
        l.page = {16.0f, 16.0f, std::max(16.0f, width - 16.0f), std::max(16.0f, height - 16.0f)};
    }
    return l;
}

void MenuAnimation::advance(double seconds) {
    if (seconds < 0) seconds = 0;
    time += seconds;
    const float t = static_cast<float>(std::min(time / kIntroSeconds, 1.0));
    intro = t * t * (3 - 2 * t);
}

float MenuAnimation::arrival(std::size_t index) const {
    const double t = std::clamp((time - kEntryDelay * static_cast<double>(index)) / kEntrySeconds, 0.0, 1.0);
    return static_cast<float>(1.0 - (1.0 - t) * (1.0 - t));  // eases out: fast start, soft landing
}

void MenuAnimation::finish() {
    time = std::max(time, std::max(kIntroSeconds, kSettledSeconds));
    intro = 1;
}

std::vector<ProjectLink> load_project_links(const std::filesystem::path& path, geo::IssueLog& log) {
    std::vector<ProjectLink> out;
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        log.warn("links.missing", path.generic_string() + ": not found, no links shown");
        return out;
    }
    const auto j = nlohmann::json::parse(in, nullptr, false);
    if (j.is_discarded() || !j.is_object()) {
        log.error("links.json", path.generic_string() + ": not a JSON object");
        return out;
    }
    const std::pair<const char*, const char*> known[] = {{"discord", "Discord"}, {"github", "GitHub"}, {"website", "Sito ufficiale"}};
    for (const auto& [id, label] : known) {
        const std::string url = j.contains(id) && j[id].is_string() ? j[id].get<std::string>() : std::string{};
        if (url.empty()) continue;
        if (url.rfind("https://", 0) != 0 && url.rfind("http://", 0) != 0) {
            log.warn("links.url", std::string(id) + ": '" + url + "' is not an http(s) address, ignored");
            continue;
        }
        out.push_back({id, label, url});
    }
    return out;
}

std::vector<CreditRow> parse_markdown_tables(std::string_view markdown) {
    std::vector<CreditRow> rows;
    std::string section;
    bool header_seen = false;
    std::istringstream in{std::string(markdown)};
    for (std::string line; std::getline(in, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.rfind("#", 0) == 0) {
            section = strip_links(line.substr(line.find_first_not_of("# ")));
            header_seen = false;
            continue;
        }
        if (line.rfind("|", 0) != 0) {
            header_seen = false;
            continue;
        }
        if (line.find("---") != std::string::npos) continue;  // separator row
        std::vector<std::string> cells;
        std::size_t pos = 1;
        while (pos < line.size()) {
            const auto next = line.find('|', pos);
            if (next == std::string::npos) break;
            cells.push_back(strip_links(line.substr(pos, next - pos)));
            pos = next + 1;
        }
        if (!header_seen) {  // the first row of a table names the columns
            header_seen = true;
            continue;
        }
        rows.push_back({section, std::move(cells)});
    }
    return rows;
}

std::vector<ScenarioInfo> list_scenarios(const std::filesystem::path& root, geo::IssueLog& log) {
    std::vector<ScenarioInfo> out;
    // The end of a campaign is a rule of the calendar, the same for every scenario (data/rules/time.json).
    std::string end_date;
    {
        std::ifstream in(root / "data/rules/time.json", std::ios::binary);
        const nlohmann::json j = nlohmann::json::parse(in, nullptr, false);
        if (j.is_object()) end_date = j.value("end_date", std::string());
    }
    std::error_code ec;
    for (std::filesystem::directory_iterator it(root / "data/campaigns", ec), end; !ec && it != end; it.increment(ec)) {
        const auto file = it->path() / "campaign.json";
        if (!std::filesystem::exists(file)) continue;
        ScenarioInfo info;
        info.id = it->path().filename().string();  // the folder name is the id --campaign and the loader use
        info.end_date = end_date;
        std::string text;
        {
            std::ifstream in(file, std::ios::binary);
            std::ostringstream s;
            s << in.rdbuf();
            text = s.str();
        }
        info.data_version = provinces::sha256_hex(text).substr(0, 12);
        geo::IssueLog local;
        const auto c = world::parse_campaign(text, file.generic_string(), local);
        if (!c || local.has_errors()) {
            log.warn("scenario.unreadable", file.generic_string() + ": listed as unavailable");
            info.name = info.id;
            info.available = false;
            info.unavailable_reason = "il file dello scenario non si carica";
            out.push_back(std::move(info));
            continue;
        }
        info.name = c->name;
        info.start_date = c->start_date;
        info.status = c->status;
        info.nations = c->nations.size();
        info.description = c->description;
        for (const auto& [id, p] : c->provinces)
            if (!p.owner.empty()) ++info.provinces;
        info.playable = NationCatalog::build(*c).playable_count();
        std::map<std::string, std::size_t> regions;
        for (const world::Nation& n : c->nations) {
            if (n.region.empty()) ++info.without_region;
            else ++regions[n.region.substr(0, n.region.find('/'))];
        }
        info.regions.assign(regions.begin(), regions.end());
        std::sort(info.regions.begin(), info.regions.end(), [](const auto& a, const auto& b) { return a.second != b.second ? a.second > b.second : a.first < b.first; });
        const nlohmann::json j = nlohmann::json::parse(text, nullptr, false);
        if (j.is_object()) info.source_dataset = j.value("source_dataset", std::string());
        out.push_back(std::move(info));
    }
    std::sort(out.begin(), out.end(), [](const ScenarioInfo& a, const ScenarioInfo& b) {
        if (a.available != b.available) return a.available;
        return a.nations != b.nations ? a.nations > b.nations : a.id < b.id;  // the full world first
    });
    return out;
}

std::string scenario_status_label(std::string_view status) {
    if (status == "draft") return "bozza";
    if (status == "demo") return "dimostrativo";
    if (status == "reviewed") return "rivisto";
    return std::string(status);
}

std::string scenario_region_label(const ScenarioInfo& s) {
    if (s.regions.empty()) return "non indicata nei dati";
    if (s.regions.size() == 1) return region_label(s.regions.front().first);
    std::string out = std::to_string(s.regions.size()) + " macroregioni: ";
    for (std::size_t i = 0; i < s.regions.size(); ++i) out += (i ? ", " : "") + region_label(s.regions[i].first) + " " + std::to_string(s.regions[i].second);
    return out;
}

}  // namespace aeternum::game
