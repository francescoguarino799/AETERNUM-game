#include "app/commands.hpp"

namespace aeternum::app {

std::string register_game_commands(ui::Shortcuts& s) {
    using ui::Scope;
    std::string conflicts;
    const auto add = [&](const char* id, const char* label, const char* description, Scope scope, std::vector<ui::Chord> chords) {
        const std::string c = s.add(ui::Command{id, label, description, scope, std::move(chords)});
        if (!c.empty()) conflicts += (conflicts.empty() ? "" : "; ") + c;
    };
    // Time
    add("game.pause", "Pausa", "Ferma o riprende lo scorrere dei giorni.", Scope::Map, {{"Space"}});
    add("game.faster", "Più veloce", "La velocità successiva.", Scope::Map, {{"PageUp"}});
    add("game.slower", "Più lenta", "La velocità precedente.", Scope::Map, {{"PageDown"}});
    // Game
    add("game.back", "Chiudi o pausa", "Chiude ciò che è aperto sulla mappa (aiuto, percorso, battaglia, esercito, registro, pannello); "
        "se non c'è nulla apre il menu di pausa.", Scope::Map, {{"Escape"}});
    add("game.menu", "Menu di pausa", "Ferma il tempo e apre il menu di pausa: riprendi, salva, opzioni, abbandona.", Scope::Map, {{"F10"}});
    add("game.save", "Salvataggio rapido", "Aggiorna il salvataggio rapido (quicksave.json); il precedente resta come copia .bak.", Scope::Map, {{"F5"}});
    add("game.quickload", "Caricamento rapido", "Riprende il salvataggio rapido, dopo una conferma.", Scope::Map, {{"F9"}});
    add("game.screenshot", "Schermata", "Salva un'immagine della finestra nella cartella screenshots.", Scope::Map, {{"F12"}});
    add("ui.journal", "Registro", "Apre o chiude il registro della campagna.", Scope::Map, {{"J"}});
    add("ui.chronicle", "Cronologia del mondo", "Apre o chiude la cronologia del mondo (ED-3.7).", Scope::Map, {{"L"}});
    add("ui.messages", "Messaggi", "Apre o chiude l'anteprima dei messaggi (letti e non letti).", Scope::Map, {{"M"}});
    add("ui.help", "Aiuto", "Mostra o nasconde i comandi.", Scope::Map, {{"F1"}});
    // Map modes and layers
    add("map.mode.physical", "Mappa fisica", "Rilievo, mari e fiumi.", Scope::Map, {{"1"}});
    add("map.mode.political", "Mappa politica", "Gli Stati e i loro confini.", Scope::Map, {{"2"}});
    // The modes of the data's development (phase 2.3: developer mode only, --debug).
    add("map.mode.provinces", "Province", "Le province del modello (sviluppo).", Scope::Developer, {{"3"}});
    add("map.mode.review", "Revisione dei confini", "Lo stato di revisione dei confini (sviluppo).", Scope::Developer, {{"4"}});
    add("map.mode.diagnostics", "Diagnostica", "Le segnalazioni della validazione (sviluppo).", Scope::Developer, {{"5"}});
    add("map.mode.seas", "Mari", "Le zone di mare e i collegamenti (sviluppo).", Scope::Developer, {{"6"}});
    add("map.mode.economy", "Economia", "Lo sviluppo delle province.", Scope::Map, {{"7"}});
    add("map.mode.religion", "Religione", "Le religioni delle province.", Scope::Map, {{"8"}});
    add("map.mode.evolution", "Evoluzione", "Come sono cambiate le province.", Scope::Map, {{"9"}});
    add("map.straits", "Stretti", "Mostra o nasconde gli stretti.", Scope::Map, {{"K"}});
    add("map.emblems", "Stemmi", "Mostra o nasconde gli stemmi sulla mappa.", Scope::Map, {{"C"}});
    add("map.modern_borders", "Confini moderni", "I confini di oggi, come riferimento.", Scope::Map, {{"B"}});
    add("map.rivers", "Fiumi", "Mostra o nasconde i fiumi.", Scope::Map, {{"R"}});
    add("map.province_borders", "Confini delle province", "Mostra o nasconde i confini fra le province.", Scope::Map, {{"P"}});
    add("map.occupation", "Occupazioni", "Mostra o nasconde il tratteggio delle province occupate.", Scope::Map, {{"O"}});
    add("map.world", "Tutto il mondo", "Inquadra il mondo intero.", Scope::Map, {{"H"}});
    // Camera
    add("map.pan_left", "Sposta a sinistra", "", Scope::Map, {{"Left"}, {"A"}});
    add("map.pan_right", "Sposta a destra", "", Scope::Map, {{"Right"}, {"D"}});
    add("map.pan_up", "Sposta in alto", "", Scope::Map, {{"Up"}, {"W"}});
    add("map.pan_down", "Sposta in basso", "", Scope::Map, {{"Down"}, {"S"}});
    add("map.zoom_in", "Avvicina", "", Scope::Map, {{"Plus"}});
    add("map.zoom_out", "Allontana", "", Scope::Map, {{"Minus"}});
    // Armies
    add("army.confirm_route", "Conferma il percorso", "Dà all'esercito selezionato l'ordine mostrato.", Scope::Map, {{"Enter"}});
    add("army.stop", "Ferma l'esercito", "Annulla l'ordine dell'esercito selezionato.", Scope::Map, {{"Backspace"}});
    add("army.disband", "Sciogli l'esercito", "Scioglie l'esercito selezionato: niente più mantenimento.", Scope::Map, {{"Delete"}});
    // Developer tools (phase 2.3: developer mode only, --debug; their code is unchanged)
    add("dev.debug", "Dati (F3)", "Il pannello dei dati e delle fonti della selezione.", Scope::Developer, {{"F3"}});
    add("dev.editor", "Editor delle province", "Apre l'editor sulla provincia selezionata.", Scope::Developer, {{"E"}});
    add("dev.gallery", "Galleria delle miniature", "Le miniature e lo scenario degli assedi.", Scope::Developer, {{"F8"}});
    add("dev.rmlui", "Prototipo RmlUi", "Il prototipo di interfaccia RmlUi (solo modalità sviluppatore).", Scope::Developer, {{"F7"}});
    return conflicts;
}

std::vector<HelpGroup> help_groups(const ui::Shortcuts& shortcuts, bool developer) {
    const auto starts = [](const std::string& id, const char* prefix) { return id.rfind(prefix, 0) == 0; };
    enum Group : std::size_t { View, Time, Game, Panels, Maps, Armies, Dev };
    std::vector<HelpGroup> groups = {{"Visuale", {}}, {"Tempo", {}}, {"Partita", {}}, {"Pannelli", {}}, {"Mappe e livelli", {}}, {"Eserciti", {}}, {"Sviluppo", {}}};
    // The mouse is not in the table: what Application::handle does with it.
    groups[View].items = {{"Trascina", "Sposta la mappa", ""},
                          {"Rotella", "Avvicina o allontana", ""},
                          {"Clic", "Sceglie una provincia, un esercito, una battaglia", ""},
                          {"Clic destro", "Percorso dell'esercito scelto (di nuovo: conferma)", ""}};
    for (const ui::Command& cmd : shortcuts.commands()) {
        if (cmd.scope == ui::Scope::Developer && !developer) continue;
        const std::string keys = shortcuts.keys_label(cmd.id);
        if (keys.empty()) continue;
        Group g = Game;
        if (cmd.scope == ui::Scope::Developer || starts(cmd.id, "dev.")) g = Dev;
        else if (cmd.id == "game.pause" || cmd.id == "game.faster" || cmd.id == "game.slower") g = Time;
        else if (starts(cmd.id, "ui.")) g = Panels;
        else if (starts(cmd.id, "map.zoom_") || starts(cmd.id, "map.pan_")) g = View;
        else if (starts(cmd.id, "map.")) g = Maps;
        else if (starts(cmd.id, "army.")) g = Armies;
        groups[g].items.push_back(HelpItem{keys, cmd.label, cmd.description});
    }
    std::vector<HelpGroup> out;
    for (HelpGroup& g : groups)
        if (!g.items.empty()) out.push_back(std::move(g));
    return out;
}

}  // namespace aeternum::app
