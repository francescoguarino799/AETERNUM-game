#pragma once
// Court events written in Lua (docs/scripting.md): data/scripts/court.lua lists
// events, each a condition and an effect on one state. The script sees a
// read-only view of the state (ruler, heir, traits, stability, treasury, wars,
// allies, opinions) and can only ask for a few bounded effects: stability (at
// most half a point), what another state thinks of this one (at most 20
// points), a line in the journal. Effects are collected and applied only when
// the whole call ends without error, so a broken script leaves no half-done
// change. Lua 5.4 runs sandboxed (no files, no system, no loading of code, no
// unseeded random numbers) and stops after a fixed number of instructions.

#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "sim/diplomacy.hpp"
#include "sim/dynasty.hpp"

namespace aeternum::sim {

// At most `bytes` bytes of a UTF-8 text, never ending inside a character: such a text could not be saved.
[[nodiscard]] std::string clip_utf8(const std::string& text, std::size_t bytes);

class CourtEvents {
public:
    ~CourtEvents();
    CourtEvents(CourtEvents&&) noexcept;
    CourtEvents& operator=(CourtEvents&&) noexcept;
    CourtEvents(const CourtEvents&) = delete;
    CourtEvents& operator=(const CourtEvents&) = delete;

    // Reads and checks the script; "" error when it loads.
    [[nodiscard]] static std::optional<CourtEvents> load(const std::filesystem::path& file, std::string& error);
    [[nodiscard]] static std::optional<CourtEvents> from_source(const std::string& source, const std::string& name, std::string& error);

    struct Report {
        int checked = 0, fired = 0;
        std::vector<std::string> errors;  // "event id (TAG): message"
    };
    // One pass over every state with land (each event in the script's order).
    Report run(GameState& state, const DiplomacyRules* diplomacy, const DynastyRules* dynasty);
    [[nodiscard]] std::vector<std::string> event_ids() const;

private:
    CourtEvents();
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// Monthly, after the courts: runs the events; script errors go to the journal
// once per event and to `errors_out` when given (the game prints them).
void install_court_events(Simulation& simulation, std::shared_ptr<CourtEvents> events, std::shared_ptr<const DiplomacyRules> diplomacy,
                          std::shared_ptr<const DynastyRules> dynasty);

}  // namespace aeternum::sim
