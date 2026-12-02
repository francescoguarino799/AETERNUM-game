#include "app/shell.hpp"

#include <algorithm>

namespace aeternum::app {

const char* page_name(Page p) {
    switch (p) {
        case Page::Options: return "opzioni";
        case Page::Load: return "carica";
        case Page::Encyclopedia: return "enciclopedia";
        case Page::Credits: return "crediti";
        case Page::QuitConfirm: return "conferma uscita";
        case Page::Pause: return "pausa";
        case Page::AbandonConfirm: return "conferma abbandono";
        case Page::Scenarios: return "scenari";
        case Page::Save: return "salva";
        case Page::QuickLoadConfirm: return "conferma caricamento rapido";
    }
    return "?";
}

std::optional<Page> Shell::top() const {
    if (pages_.empty()) return std::nullopt;
    return pages_.back();
}

bool Shell::is_open(Page p) const { return std::find(pages_.begin(), pages_.end(), p) != pages_.end(); }

void Shell::enter(Scene s) {
    scene_ = s;
    pages_.clear();
}

void Shell::start_game() {
    scene_ = Scene::Map;
    pages_.clear();
    game_ = true;
}

bool Shell::open(Page p) {
    if (is_open(p)) return false;
    const std::optional<Page> t = top();
    bool ok = false;
    switch (p) {
        case Page::Load:  // phase 2.13: also over the pause, to open a save from a game
            ok = (scene_ == Scene::Menu && !t) || (scene_ == Scene::Map && t == Page::Pause);
            break;
        case Page::Scenarios:  // phase 2.13: the scenario selection, a page of the menu
        case Page::Encyclopedia:
        case Page::Credits:
        case Page::QuitConfirm:
            ok = scene_ == Scene::Menu && !t;  // one page of the menu at a time, from its list
            break;
        case Page::Options:
            ok = (scene_ == Scene::Menu && !t) || (scene_ == Scene::Map && t == Page::Pause);
            break;
        case Page::Pause:
            ok = scene_ == Scene::Map && game_ && !t;
            break;
        case Page::AbandonConfirm:
        case Page::Save:  // phase 2.13: saving with a name, from the pause
            ok = scene_ == Scene::Map && t == Page::Pause;
            break;
        case Page::QuickLoadConfirm:  // phase 2.13: F9 in a game asks first; the calendar stops while it is open
            ok = scene_ == Scene::Map && game_ && !t;
            break;
    }
    if (ok) pages_.push_back(p);
    return ok;
}

bool Shell::back() {
    if (!pages_.empty()) {
        pages_.pop_back();
        return true;
    }
    if (scene_ == Scene::Menu) return open(Page::QuitConfirm);
    if (scene_ == Scene::Map) return open(Page::Pause);
    return false;
}

void Shell::resume() {
    if (scene_ != Scene::Map) return;
    pages_.clear();
}

void Shell::abandon() {
    if (!is_open(Page::AbandonConfirm)) return;
    scene_ = Scene::Menu;
    pages_.clear();
    game_ = false;
}

std::string Shell::describe() const {
    std::string out = scene_ == Scene::Menu ? "menu" : scene_ == Scene::Start ? "nuova partita" : "partita";
    for (const Page p : pages_) out += std::string(" > ") + page_name(p);
    return out;
}

}  // namespace aeternum::app
