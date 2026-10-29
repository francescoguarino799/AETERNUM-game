#include "sim/clock.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>

#include <nlohmann/json.hpp>

namespace aeternum::sim {

TimeConfig default_time_config() {
    TimeConfig c;
    c.speeds = {{"Molto lenta", 1}, {"Lenta", 3}, {"Normale", 8}, {"Rapida", 20}, {"Molto rapida", 50}};
    c.default_speed = 3;
    return c;
}

std::optional<TimeConfig> load_time_config(const std::filesystem::path& path, geo::IssueLog& log) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        log.error("time.missing", path.generic_string() + ": not found");
        return std::nullopt;
    }
    const auto j = nlohmann::json::parse(in, nullptr, false);
    if (j.is_discarded() || !j.is_object()) {
        log.error("time.json", path.generic_string() + ": not a JSON object");
        return std::nullopt;
    }
    TimeConfig c;
    try {
        for (const auto& s : j.at("speeds")) c.speeds.push_back({s.at("name").get<std::string>(), s.at("days_per_second").get<double>()});
        c.default_speed = j.at("default_speed").get<int>();
        c.max_days_per_frame = j.at("max_days_per_frame").get<int>();
        c.max_frame_seconds = j.at("max_frame_seconds").get<double>();
        const auto end = parse_date(j.at("end_date").get<std::string>());
        if (!end) {
            log.error("time.end_date", path.generic_string() + ": end_date must be YYYY-MM-DD");
            return std::nullopt;
        }
        c.end_date = *end;
    } catch (const std::exception& e) {
        log.error("time.field", path.generic_string() + ": " + e.what());
        return std::nullopt;
    }
    if (c.speeds.empty() || c.max_days_per_frame < 1 || c.max_frame_seconds <= 0 ||
        std::any_of(c.speeds.begin(), c.speeds.end(), [](const Speed& s) { return s.days_per_second <= 0; })) {
        log.error("time.values", path.generic_string() + ": speeds must be positive, limits at least one day");
        return std::nullopt;
    }
    c.default_speed = std::clamp(c.default_speed, 1, static_cast<int>(c.speeds.size()));
    return c;
}

SimulationClock::SimulationClock(TimeConfig config) : config_(std::move(config)) {
    if (config_.speeds.empty()) config_ = default_time_config();
    speed_ = std::clamp(config_.default_speed, 1, speed_count());
}

void SimulationClock::set_paused(bool paused) {
    paused_ = paused;
    if (paused_) days_ = 0.0;  // resuming continues from the date shown, never with a jump
}

void SimulationClock::set_speed(int speed) { speed_ = std::clamp(speed, 1, speed_count()); }

int SimulationClock::due(double seconds) {
    if (paused_ || seconds <= 0) return 0;
    days_ += std::min(seconds, config_.max_frame_seconds) * current().days_per_second;
    days_ = std::min(days_, 2.0 * config_.max_days_per_frame);  // bounded backlog
    const int whole = static_cast<int>(std::floor(days_));
    const int now = std::min(whole, config_.max_days_per_frame);
    days_ -= now;
    return now;
}

int SimulationClock::backlog() const { return static_cast<int>(std::floor(days_)); }

void SimulationClock::reset() {
    paused_ = true;
    days_ = 0.0;
    speed_ = std::clamp(config_.default_speed, 1, speed_count());
}

}  // namespace aeternum::sim
