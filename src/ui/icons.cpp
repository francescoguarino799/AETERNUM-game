#include "ui/icons.hpp"

#include <algorithm>
#include <fstream>
#include <sstream>

#include <nlohmann/json.hpp>

namespace aeternum::ui {

const std::map<std::string, IconSpec, std::less<>>& Icons::semantic() {
    static const std::map<std::string, IconSpec, std::less<>> table = {
        {"action.close", {"x", "icon.md", "text.secondary", "Chiudi"}},
        {"action.confirm", {"check", "icon.md", "text.primary", "Conferma"}},
        {"action.dismiss", {"circle-x", "icon.md", "text.secondary", "Annulla"}},
        {"nav.previous", {"chevron-left", "icon.sm", "text.secondary", "Indietro"}},
        {"nav.next", {"chevron-right", "icon.sm", "text.secondary", "Avanti"}},
        {"nav.more", {"chevron-down", "icon.sm", "text.secondary", "Altre voci"}},
        {"nav.less", {"chevron-up", "icon.sm", "text.secondary", "Meno voci"}},
        {"panel.collapse", {"chevron-right", "icon.md", "text.secondary", "Riduci il pannello"}},
        {"panel.expand", {"chevron-left", "icon.md", "text.secondary", "Apri il pannello"}},
        {"panel.resize", {"grip-vertical", "icon.sm", "text.secondary", "Trascina per cambiare la larghezza"}},
        {"time.play", {"play", "icon.md", "text.primary", "Riprendi"}},
        {"time.pause", {"pause", "icon.md", "text.primary", "Pausa"}},
        {"time.faster", {"fast-forward", "icon.md", "text.primary", "Più veloce"}},
        {"status.warning", {"triangle-alert", "icon.sm", "status.warning", "Attenzione"}},
        {"status.info", {"info", "icon.sm", "status.info", "Informazione"}},
        {"value.increase", {"plus", "icon.sm", "text.primary", "Aumenta"}},
        {"value.decrease", {"minus", "icon.sm", "text.primary", "Diminuisci"}},
        // The application shell (phase 2.3): main menu and pause.
        {"nav.back", {"arrow-left", "icon.md", "text.primary", "Indietro"}},
        {"game.new", {"flag", "icon.md", "accent.gold", "Nuova partita"}},
        {"game.load", {"folder-open", "icon.md", "accent.gold", "Carica partita"}},
        {"game.continue", {"play", "icon.md", "accent.gold", "Continua l'ultima partita"}},  // phase 2.13; 2.15: "play" as "Riprendi" (the clock is the Evolution map's)
        {"game.scenarios", {"globe", "icon.md", "accent.gold", "Scenari"}},
        {"game.save", {"save", "icon.md", "accent.gold", "Salva"}},
        {"app.options", {"settings", "icon.md", "accent.gold", "Opzioni"}},
        {"app.encyclopedia", {"book-open", "icon.md", "accent.gold", "Enciclopedia"}},
        {"app.credits", {"scroll-text", "icon.md", "accent.gold", "Crediti"}},
        {"app.quit", {"door-open", "icon.md", "accent.gold", "Esci"}},
        {"game.abandon", {"log-out", "icon.md", "accent.gold", "Abbandona la partita"}},
        {"game.resume", {"play", "icon.md", "accent.gold", "Riprendi"}},
        // The strategic HUD (phase 2.5): indicators, time, navigation, messages, minimap, toasts.
        {"hud.treasury", {"coins", "icon.md", "accent.gold", "Tesoro"}},
        {"hud.stability", {"scale", "icon.md", "accent.gold", "Stabilità"}},
        {"hud.debt", {"hand-coins", "icon.md", "accent.gold", "Debito"}},
        {"hud.provinces", {"castle", "icon.md", "accent.gold", "Province"}},
        {"hud.army", {"shield-half", "icon.md", "accent.gold", "Esercito"}},
        {"hud.wars", {"swords", "icon.md", "accent.gold", "Guerre"}},
        {"hud.messages", {"mail", "icon.md", "accent.gold", "Messaggi"}},
        {"hud.more", {"ellipsis", "icon.md", "text.secondary", "Altro"}},
        {"hud.observer", {"eye", "icon.md", "text.secondary", "Osservatore"}},
        {"time.slower", {"rewind", "icon.md", "text.primary", "Più lenta"}},
        {"nav.government", {"crown", "icon.md", "accent.gold", "Governo"}},
        {"nav.society", {"users", "icon.md", "accent.gold", "Società"}},
        {"nav.economy", {"landmark", "icon.md", "accent.gold", "Economia"}},
        {"nav.war", {"swords", "icon.md", "accent.gold", "Guerra"}},
        {"nav.diplomacy", {"handshake", "icon.md", "accent.gold", "Diplomazia"}},
        {"nav.journal", {"scroll-text", "icon.md", "accent.gold", "Registro"}},
        {"nav.chronicle", {"book-open", "icon.md", "accent.gold", "Cronologia del mondo"}},  // ED-3.7
        {"nav.overflow", {"chevrons-right", "icon.md", "text.secondary", "Altre voci"}},
        {"minimap.emblems", {"shield", "icon.sm", "accent.gold", "Stemmi sulla mappa"}},
        {"minimap.legend", {"layers", "icon.sm", "accent.gold", "Legenda"}},
        {"minimap.world", {"globe", "icon.sm", "accent.gold", "Vista del mondo"}},
        {"minimap.help", {"circle-help", "icon.sm", "accent.gold", "Comandi"}},
        {"minimap.map", {"map", "icon.sm", "accent.gold", "Minimappa"}},
        {"toast.success", {"circle-check", "icon.md", "status.success", "Fatto"}},
        {"toast.error", {"octagon-alert", "icon.md", "status.danger", "Errore"}},
        // Phase 2.9: the map modes of the selector. Religion: an original sanctuary of the project (assets/ui/icons/
        // aeternum.json), since Lucide has only a Christian church.
        {"map.political", {"flag", "icon.md", "accent.gold", "Mappa politica"}},
        {"map.physical", {"mountain", "icon.md", "accent.gold", "Mappa fisica"}},
        {"map.economy", {"coins", "icon.md", "accent.gold", "Mappa economica"}},
        {"map.religion", {"aeternum-sanctuary", "icon.md", "accent.gold", "Mappa religiosa"}},
        {"map.evolution", {"history", "icon.md", "accent.gold", "Evoluzione delle regioni"}},
    };
    return table;
}

const IconSpec* Icons::spec(std::string_view name) {
    const auto& t = semantic();
    const auto it = t.find(name);
    return it == t.end() ? nullptr : &it->second;
}

const std::vector<std::string>& Icons::required() {
    static const std::vector<std::string> names = [] {
        std::vector<std::string> out;
        for (const auto& [name, entry] : semantic())
            if (std::find(out.begin(), out.end(), entry.resource) == out.end() && !is_own(entry.resource)) out.push_back(entry.resource);
        return out;
    }();
    return names;
}

const std::vector<std::string>& Icons::required_own() {
    static const std::vector<std::string> names = [] {
        std::vector<std::string> out;
        for (const auto& [name, entry] : semantic())
            if (std::find(out.begin(), out.end(), entry.resource) == out.end() && is_own(entry.resource)) out.push_back(entry.resource);
        return out;
    }();
    return names;
}

std::string Icons::add(const std::filesystem::path& json) {
    Icons more;
    std::ifstream in(json, std::ios::binary);
    if (!in) return "cannot open " + json.generic_string();
    std::ostringstream text;
    text << in.rdbuf();
    if (std::string e = more.load_text(text.str(), json.generic_string(), false); !e.empty()) return e;
    if (more.grid_ != grid_ || more.stroke_ != stroke_) return json.generic_string() + ": another grid or stroke than the icons loaded";
    for (const auto& [name, paths] : more.icons_)
        if (icons_.contains(name)) return json.generic_string() + ": icon " + name + " is already loaded";  // never one name for two drawings
    for (const std::string& name : required_own())
        if (!more.icons_.contains(name) && !icons_.contains(name)) return json.generic_string() + ": missing icon " + name;
    for (auto& [name, paths] : more.icons_) icons_.emplace(name, std::move(paths));
    return {};
}

std::string Icons::load(const std::filesystem::path& json) {
    std::ifstream in(json, std::ios::binary);
    if (!in) return "cannot open " + json.generic_string();
    std::ostringstream text;
    text << in.rdbuf();
    return load_text(text.str(), json.generic_string());
}

std::string Icons::load_text(const std::string& json, const std::string& source, bool check_required) {
    std::map<std::string, std::vector<IconPath>, std::less<>> icons;
    try {
        const nlohmann::json j = nlohmann::json::parse(json);
        grid_ = j.value("grid", 24.0f);
        stroke_ = j.value("stroke", 2.0f);
        source_ = j.value("source", std::string());
        version_ = j.value("version", std::string());
        for (const auto& [name, paths] : j.at("icons").items()) {
            auto& out = icons[name];
            for (const auto& p : paths) {
                IconPath path;
                path.closed = p.value("closed", false);
                const auto& pts = p.at("points");
                if (pts.size() % 2 != 0) return source + ": icon " + name + " has an odd number of coordinates";
                for (std::size_t i = 0; i + 1 < pts.size(); i += 2) path.points.push_back({pts[i].get<float>(), pts[i + 1].get<float>()});
                out.push_back(std::move(path));
            }
        }
    } catch (const std::exception& e) {
        return source + ": " + e.what();
    }
    if (check_required)
        for (const std::string& name : required()) {
            if (!icons.contains(name)) return source + ": missing icon " + name;
        }
    icons_ = std::move(icons);
    return {};
}

const std::vector<IconPath>* Icons::find(std::string_view name) const {
    if (const IconSpec* sp = spec(name)) name = sp->resource;
    const auto it = icons_.find(name);
    return it == icons_.end() ? nullptr : &it->second;
}

}  // namespace aeternum::ui
