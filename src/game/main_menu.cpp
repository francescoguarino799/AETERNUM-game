#include "game/main_menu.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>

#include <nlohmann/json.hpp>

#include "world/campaign.hpp"

namespace aeternum::game {

namespace {

constexpr std::array<MenuEntry, kMenuEntries> kEntries{{
    {"Nuova Partita", MenuIcon::Fleur, MenuScreen::NewGame},
    {"Carica Partita", MenuIcon::Books, MenuScreen::LoadGame},
    {"Multigiocatore", MenuIcon::Swords, MenuScreen::Multiplayer},
    {"Opzioni", MenuIcon::Gear, MenuScreen::Options},
    {"Enciclopedia", MenuIcon::OpenBook, MenuScreen::Encyclopedia},
    {"Mod", MenuIcon::Puzzle, MenuScreen::Mods},
    {"Crediti", MenuIcon::Laurel, MenuScreen::Credits},
    {"Esci", MenuIcon::Door, MenuScreen::QuitConfirm},
}};

// Design grid (1920x1080), measured on the reference picture of phase 2.9.
constexpr float kMarginX = 72, kLogoTop = 34, kLogoHeight = 290, kLogoWidth = 560;
constexpr float kButtonsTop = 352, kButtonWidth = 404, kButtonHeight = 60, kButtonPitch = 70;
constexpr float kLabelSize = 27, kIconSize = 30, kFooterSize = 15;

float ease(float current, float target, double seconds, double rate) {
    return target + (current - target) * static_cast<float>(std::exp(-rate * seconds));
}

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

std::string_view screen_title(MenuScreen screen) {
    switch (screen) {
        case MenuScreen::Main: return "Menu principale";
        case MenuScreen::NewGame: return "Nuova partita";
        case MenuScreen::LoadGame: return "Carica partita";
        case MenuScreen::Multiplayer: return "Multigiocatore";
        case MenuScreen::Options: return "Opzioni";
        case MenuScreen::Encyclopedia: return "Enciclopedia";
        case MenuScreen::Mods: return "Mod";
        case MenuScreen::Credits: return "Crediti";
        case MenuScreen::QuitConfirm: return "Uscire da AETERNUM?";
    }
    return "";
}

MainMenuLayout layout_main_menu(float width, float height, int image_width, int image_height, std::size_t link_count) {
    MainMenuLayout l;
    // Readability first: below about 0.6 (e.g. 1152x648) the menu stops shrinking.
    l.scale = std::max(std::min(width / 1920.0f, height / 1080.0f), kMinMenuLabel / kLabelSize);
    const float s = l.scale;
    const float x0 = kMarginX * s;
    l.logo = {x0 - 24 * s, kLogoTop * s, x0 - 24 * s + kLogoWidth * s, (kLogoTop + kLogoHeight) * s};
    l.logo_text_size = 92 * s;
    l.compass_x = (l.logo.x0 + l.logo.x1) * 0.5f;
    l.compass_y = l.logo.y0 + 132 * s;
    l.compass_radius = 118 * s;
    // Buttons below the logo; if the window is very short, they move up under it
    // rather than leaving the screen.
    float top = kButtonsTop * s;
    const float needed = top + (kButtonPitch * (kMenuEntries - 1) + kButtonHeight) * s + 70 * s;
    if (needed > height) top = std::max(l.logo.y1 - 40 * s, top - (needed - height));
    for (std::size_t i = 0; i < kMenuEntries; ++i) {
        const float y = top + kButtonPitch * s * static_cast<float>(i);
        l.buttons.push_back({x0, y, x0 + kButtonWidth * s, y + kButtonHeight * s});
    }
    l.label_size = std::max(kLabelSize * s, kMinMenuLabel);
    l.icon_size = kIconSize * s;
    l.footer_size = std::max(kFooterSize * s, 12.0f);
    l.footer_x = x0 - 30 * s;
    l.footer_y = height - 50 * s;

    if (image_width > 0 && image_height > 0) {
        const float w = height * static_cast<float>(image_width) / static_cast<float>(image_height);
        l.background = {width - w, 0, width, height};
        // The wall fades into the picture over its left 18 %, never under the buttons' text.
        l.blend_x0 = l.background.x0;
        l.blend_x1 = std::max(l.background.x0 + w * 0.18f, l.buttons.front().x1 + 30 * s);
        l.blend_x1 = std::min(l.blend_x1, width);
        if (l.blend_x0 > l.blend_x1) l.blend_x0 = l.blend_x1;
    }
    const float link = 40 * s, gap = 12 * s;
    for (std::size_t i = 0; i < link_count; ++i) {
        const float x1 = width - 36 * s - static_cast<float>(link_count - 1 - i) * (link + gap);
        l.links.push_back({x1 - link, height - 36 * s - link, x1, height - 36 * s});
    }
    const float px0 = std::max(l.buttons.front().x1, l.logo.x1) + 40 * s;  // never over the title
    l.page = {px0, 60 * s, std::min(width - 56 * s, px0 + 1180 * s), height - 110 * s};
    return l;
}

void MainMenu::move(int delta) {
    const int n = static_cast<int>(kMenuEntries);
    focus = ((focus + delta) % n + n) % n;
}

void MainMenu::hover(int index) {
    if (index >= 0 && index < static_cast<int>(kMenuEntries)) focus = index;
}

void MainMenu::activate() { screen = kEntries[static_cast<std::size_t>(focus)].screen; }

void MainMenu::back() {
    // Esc on the bare menu asks before quitting; anywhere else it closes the page.
    if (screen == MenuScreen::Main) {
        screen = MenuScreen::QuitConfirm;
        focus = static_cast<int>(kMenuEntries) - 1;
    } else {
        screen = MenuScreen::Main;
    }
}

void MenuAnimation::advance(double seconds, int focused, bool page_open) {
    if (seconds < 0) seconds = 0;
    time += seconds;
    const float t = static_cast<float>(std::min(time / kIntroSeconds, 1.0));
    intro = t * t * (3 - 2 * t);
    for (std::size_t i = 0; i < highlight.size(); ++i)
        highlight[i] = ease(highlight[i], static_cast<int>(i) == focused ? 1.0f : 0.0f, seconds, 14.0);
    page = ease(page, page_open ? 1.0f : 0.0f, seconds, 12.0);
}

float MenuAnimation::arrival(std::size_t index) const {
    return static_cast<float>(std::clamp((time - kEntryDelay * static_cast<double>(index)) / kEntrySeconds, 0.0, 1.0));
}

void MenuAnimation::finish(int focused, bool page_open) {
    time = std::max(time, std::max(kIntroSeconds, kSettledSeconds));
    intro = 1;
    for (std::size_t i = 0; i < highlight.size(); ++i) highlight[i] = static_cast<int>(i) == focused ? 1.0f : 0.0f;
    page = page_open ? 1.0f : 0.0f;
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
    std::error_code ec;
    for (std::filesystem::directory_iterator it(root / "data/campaigns", ec), end; !ec && it != end; it.increment(ec)) {
        const auto file = it->path() / "campaign.json";
        if (!std::filesystem::exists(file)) continue;
        geo::IssueLog local;
        const auto c = world::load_campaign(file, local);
        if (!c || local.has_errors()) {
            log.warn("scenario.unreadable", file.generic_string() + ": not listed");
            continue;
        }
        // The folder name is the id --campaign and the loader use.
        out.push_back({it->path().filename().string(), c->name, c->start_date, c->status, c->nations.size()});
    }
    std::sort(out.begin(), out.end(), [](const ScenarioInfo& a, const ScenarioInfo& b) {
        return a.nations != b.nations ? a.nations > b.nations : a.id < b.id;  // the full world first
    });
    return out;
}

}  // namespace aeternum::game
