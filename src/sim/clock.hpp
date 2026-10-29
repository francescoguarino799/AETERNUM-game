#pragma once
// The clock of the campaign (docs/simulation.md): pause, speeds and the
// conversion of real time into whole days of simulation. It never moves the
// calendar itself: it says how many days are due, and the simulation runs them
// one by one. Speeds and limits come from data/rules/time.json.
//
// Real time is accumulated; whole days are taken out of the accumulator. A
// frame takes at most `max_days_per_frame` days: the rest stays in the backlog
// and is run in the next frames, so no day is ever skipped or run twice. A
// rendering stall longer than `max_frame_seconds` (the window dragged, the
// computer busy) counts only for that long, like a short pause, and the
// backlog never exceeds two frames of days: when the computer cannot keep up,
// the campaign runs slower than the chosen speed instead of jumping ahead.

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "geo/issues.hpp"
#include "sim/date.hpp"

namespace aeternum::sim {

struct Speed {
    std::string name;
    double days_per_second = 1;
};

struct TimeConfig {
    std::vector<Speed> speeds;
    int default_speed = 1;  // 1-based
    int max_days_per_frame = 10;
    double max_frame_seconds = 0.25;
    Date end_date{1821, 12, 31};
};
[[nodiscard]] std::optional<TimeConfig> load_time_config(const std::filesystem::path& path, geo::IssueLog& log);
// The five speeds of the prototype: for tests and when the file is missing.
[[nodiscard]] TimeConfig default_time_config();

class SimulationClock {
public:
    explicit SimulationClock(TimeConfig config = default_time_config());

    [[nodiscard]] bool paused() const { return paused_; }
    void set_paused(bool paused);
    void toggle_pause() { set_paused(!paused_); }
    [[nodiscard]] int speed() const { return speed_; }  // 1 .. speed_count()
    [[nodiscard]] int speed_count() const { return static_cast<int>(config_.speeds.size()); }
    void set_speed(int speed);  // clamped; the date and the backlog are kept
    void faster() { set_speed(speed_ + 1); }
    void slower() { set_speed(speed_ - 1); }
    [[nodiscard]] const Speed& current() const { return config_.speeds[static_cast<std::size_t>(speed_ - 1)]; }
    [[nodiscard]] const TimeConfig& config() const { return config_; }

    // Adds `seconds` of real time and returns the whole days to simulate now.
    int due(double seconds);
    [[nodiscard]] int backlog() const;  // whole days waiting for the next frames
    void reset();                       // new campaign: paused, nothing pending

private:
    TimeConfig config_;
    bool paused_ = true;
    int speed_ = 1;
    double days_ = 0.0;  // accumulated days, not yet simulated
};

}  // namespace aeternum::sim
