#pragma once
// Phase 3.1: the one place where a political change is recorded (docs/reports/phase-3.1/PHASE_3_1_REPORT.md). Kept apart
// from sim/statehood.hpp so that politics.cpp and dynasty.cpp can record without depending on the statehood rules.
#include <string>
#include <utility>

#include "sim/chronicle.hpp"
#include "sim/simulation.hpp"

namespace aeternum::sim {

// Records the event (its id and the day are set here) and returns it; the journal line is the caller's.
inline PoliticalEvent& record_political_event(GameState& s, PoliticalEvent e) {
    e.id = s.next_political_event_id++;
    e.day = s.today;
    s.political_events.push_back(std::move(e));
    chronicle_political(s, s.political_events.back());  // ED-3.7: the memory of the world
    return s.political_events.back();
}

// A new government takes office in `tag` (a change of regime, of the head, a coup, a formation after a crisis):
// returns its id. The identity keeps the id, the day and the cause; nothing else of the state changes.
inline std::uint64_t open_government(GameState& s, const std::string& tag, const std::string& cause) {
    StateIdentity& id = s.identities[tag];
    id.government = s.next_government_id++;
    id.government_since = s.today;
    id.government_cause = cause;
    return id.government;
}

}  // namespace aeternum::sim
