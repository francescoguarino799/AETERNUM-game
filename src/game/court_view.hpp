#pragma once
// What the national panel shows of a court (docs/dynasties.md, docs/rulers.md):
// the ruler and the heir with name, age, house, reign and traits, the line of
// succession; for a state without a ruler, what governs it. From the
// simulation's courts only; a missing fact is said ("non documentata",
// "non registrata"), never filled in. Pure logic: the drawing is app/panel_ui.cpp.

#include <optional>
#include <string>
#include <vector>

#include "game/ruler_identity.hpp"
#include "game/state_card.hpp"
#include "sim/dynasty.hpp"

namespace aeternum::game {

struct PersonView {
    std::uint64_t id = 0;
    std::string name, title;
    std::string age;          // "52 anni"; for a documented ruler only what the birth date tells
    std::string house;        // "casata da Valmorra", "casata non registrata nei dati"
    std::string reign;        // "regna dal 1422", "regna dal 1447 (nella partita)"
    std::vector<std::pair<std::string, std::string>> traits;  // name, what it does
    std::string relation;     // for an heir: "figlio", "fratello"
    std::string origin;       // "documentato nello scenario del 1444" / "personaggio generato, non storico"
    RulerIdentity identity;   // of a ruler: full name, religion, culture, source (docs/rulers.md)
    char sex = 'm';
    bool historical = false;
};
struct CourtView {
    bool present = false;  // the simulation has a court for this state
    std::string law;       // "monarchia ereditaria (preferenza maschile)", "elettiva"...
    std::optional<PersonView> ruler, heir;
    std::optional<RulerIdentity> government;  // no ruler: a council, a vacancy, no one identified
    std::vector<std::string> line;  // "1. Luigi, figlio — 14 anni"
    std::string no_heir;            // why there is none, when there is none
};
// The "Corte" tab: law, line of succession, where each person comes from.
// Phase 2.12: whether add_court_tab adds its tab (its only condition), for the titles of the tabs without the tab
// (the bar: Application::player_view).
[[nodiscard]] inline bool has_court_tab(const StateCard& card, const CourtView& view) { return card.is_state && view.present; }
void add_court_tab(StateCard& card, const CourtView& view);

[[nodiscard]] CourtView court_view(const sim::GameState& state, const sim::DynastyRules& rules, const std::string& tag);

}  // namespace aeternum::game
