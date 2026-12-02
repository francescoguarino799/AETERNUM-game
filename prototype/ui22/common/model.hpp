#pragma once
// Phase 2.2 prototypes: the state both UIs show and change. Static data, the same for both; actions go through act(),
// as the game's actions go through run_card_action: the UI never changes the state by itself.

#include <string>
#include <vector>

namespace ui22 {

struct Row {
    std::string label;
    std::string value;  // already formatted
    int tone = 0;       // -1 negative, 0 neutral, +1 positive
};

struct Model {
    // Top bar
    std::string date = "29 giugno 1444";
    bool paused = true;
    int speed = 2;  // 1..5
    std::string treasury = "45,8";
    std::string treasury_delta = "+3,4";
    std::string stability = "+0,00";
    std::string men = "2.000";
    std::string regiments = "2";
    // Panel
    std::string state_name = "Repubblica di Venezia";
    std::string state_subtitle = "Repubblica oligarchica · Doge e Maggior Consiglio";
    std::string emblem;  // file
    int tab = 1;         // 0 overview, 1 economy, 2 military, 3 diplomacy, 4 court
    std::vector<Row> rows;  // the economy tab: a long list
    float scroll = 0;       // pixels, owned by the UI but reported
    // Modal
    bool modal = false;
    std::string army_name = "Esercito di Venezia";
    // Language
    std::string lang = "it";
    // What reached the map (the UI did not take it) and what was executed.
    int map_clicks = 0;
    int map_wheels = 0;
    std::vector<std::string> executed;

    void act(const std::string& id) {
        if (id == "pause") paused = !paused;
        else if (id.rfind("speed:", 0) == 0) speed = std::stoi(id.substr(6));
        else if (id.rfind("tab:", 0) == 0) { tab = std::stoi(id.substr(4)); scroll = 0; }
        else if (id == "disband.ask") modal = true;
        else if (id == "modal.cancel") modal = false;
        else if (id == "modal.confirm") { modal = false; executed.push_back("disband"); }
        else if (id == "lang") lang = lang == "it" ? "en" : "it";
    }
};

// 200 rows of a ledger with the characters of Italian and English text and tabular figures.
inline std::vector<Row> sample_rows() {
    static const char* items[] = {"Imposte", "Produzione", "Imposte non riscosse", "Corte", "Amministrazione", "Riscossione", "Manutenzione dello sviluppo", "Esercito", "Rinforzi", "Campagne",
                                  "Dazi d'importazione", "Dazi d'esportazione", "Interessi", "Dividendi della compagnia", "Contratto del grano (Città di Padova)"};
    std::vector<Row> out;
    for (int i = 0; i < 200; ++i) {
        const int k = i % 15;
        const int cents = (i * 7919) % 100000;
        const bool negative = k >= 3 && k <= 9;
        std::string v = std::to_string(cents / 100) + "," + (cents % 100 < 10 ? "0" : "") + std::to_string(cents % 100) + " €";
        out.push_back({std::string(items[k]) + (i >= 15 ? " · " + std::to_string(1444 + i / 15) : ""), (negative ? "−" : "+") + v, negative ? -1 : +1});
    }
    return out;
}

}  // namespace ui22
