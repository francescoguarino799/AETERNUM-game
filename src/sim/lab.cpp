#include "sim/lab.hpp"

#include <algorithm>
#include <chrono>
#include <csignal>
#include <exception>
#include <fstream>
#include <iostream>
#include <map>
#include <nlohmann/json.hpp>
#include <optional>
#include <system_error>

#include "sim/engine.hpp"
#include "sim/experiment.hpp"
#include "sim/invariants.hpp"
#include "sim/save.hpp"
#include "sim/war_stats.hpp"
#include "sim/world_activity.hpp"
#include "world/campaign.hpp"
#include "world/world_map_io.hpp"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <psapi.h>
#endif

namespace fs = std::filesystem;
using json = nlohmann::json;
using steady = std::chrono::steady_clock;

namespace aeternum::sim {

namespace {

volatile std::sig_atomic_t stop_requested = 0;
void on_signal(int) { stop_requested = 1; }

struct Memory {
    std::uint64_t private_bytes = 0, peak_private_bytes = 0, working_set = 0, peak_working_set = 0;
};
Memory memory_now() {
    Memory m;
#ifdef _WIN32
    PROCESS_MEMORY_COUNTERS_EX c{};
    if (GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&c), sizeof c)) {
        m.private_bytes = c.PrivateUsage;
        m.peak_private_bytes = c.PeakPagefileUsage;
        m.working_set = c.WorkingSetSize;
        m.peak_working_set = c.PeakWorkingSetSize;
    }
#endif
    return m;
}
json memory_json(const Memory& m) {
    return {{"private_mb", static_cast<double>(m.private_bytes) / 1048576.0}, {"peak_private_mb", static_cast<double>(m.peak_private_bytes) / 1048576.0}, {"working_set_mb", static_cast<double>(m.working_set) / 1048576.0}, {"peak_working_set_mb", static_cast<double>(m.peak_working_set) / 1048576.0}};
}

// A whole file or nothing: what is read later is never half written.
bool write_whole(const fs::path& file, const std::string& text) {
    fs::path temporary = file;
    temporary += ".part";
    {
        std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
        out << text;
        if (!out.good()) return false;
    }
    std::error_code ec;
    fs::rename(temporary, file, ec);
    return !ec;
}

std::string hex64(std::uint64_t v) {
    char text[17];
    std::snprintf(text, sizeof text, "%016llx", static_cast<unsigned long long>(v));
    return text;
}

// The files that grow during a run, each written through once a year.
class Lines {
public:
    explicit Lines(const fs::path& dir) : dir_(dir) {}
    void add(const char* name, const std::string& line) { pending_[name] += line + "\n"; }
    bool flush() {
        bool ok = true;
        for (auto& [name, text] : pending_) {
            if (text.empty()) continue;
            std::ofstream out(dir_ / name, std::ios::binary | std::ios::app);
            out << text;
            ok = out.good() && ok;
            text.clear();
        }
        return ok;
    }
    [[nodiscard]] json sizes() const {
        json out = json::object();
        for (const char* name : kNames) {
            std::error_code ec;
            const auto bytes = fs::file_size(dir_ / name, ec);
            out[name] = ec ? std::uintmax_t{0} : bytes;
        }
        return out;
    }
    void truncate_to(const json& sizes) const {
        for (const char* name : kNames) {
            std::error_code ec;
            const std::uintmax_t bytes = sizes.value(name, std::uintmax_t{0});
            if (bytes == 0) fs::remove(dir_ / name, ec);
            else fs::resize_file(dir_ / name, bytes, ec);
        }
    }
    static constexpr const char* kNames[] = {"activity.jsonl", "events.jsonl", "states.jsonl", "ai.jsonl", "anomalies.jsonl", "markets.jsonl", "armies.jsonl", "wars.jsonl", "sieges.jsonl", "reigns.jsonl", "telemetry.jsonl"};

private:
    fs::path dir_;
    std::map<std::string, std::string> pending_;
};

struct Outcome {
    std::string status, reason, system;
    std::vector<std::string> errors, warnings;
    std::string game_date;
    int days = 0;
    std::string final_checksum;
    bool reached_until = false, final_save_verified = false;
    int violations = 0, months_checked = 0;
};

void write_result(const fs::path& dir, const std::string& experiment, std::uint64_t seed, const std::string& until, const Outcome& o) {
    const json j{{"schema", "aeternum-lab/1"}, {"experiment_id", experiment}, {"seed", std::to_string(seed)}, {"until", until}, {"status", o.status}, {"reason", o.reason}, {"system", o.system}, {"game_date", o.game_date}, {"days_run", o.days},
                 {"final_checksum", o.final_checksum}, {"reached_until", o.reached_until}, {"final_save_verified", o.final_save_verified}, {"invariant_violations", o.violations}, {"months_checked", o.months_checked}, {"errors", o.errors}, {"warnings", o.warnings}, {"written_at_utc", now_utc_iso()}};
    write_whole(dir / "result.json", j.dump(1));
}

std::optional<json> read_json_file(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    if (!in) return std::nullopt;
    try {
        return json::parse(in);
    } catch (const std::exception&) {
        return std::nullopt;
    }
}

}  // namespace

void request_lab_stop() { stop_requested = 1; }

int run_lab(const LabOptions& options) {
    // Phase 1.7: only the three horizons of the experiment; 240 is the game.
    if (options.investment_payback_months != 240 && options.investment_payback_months != 300 && options.investment_payback_months != 360) {
        std::cerr << "lab: --investment-payback-months must be 240, 300 or 360\n";
        return kLabUsage;
    }
    // Phase 1.8: the economic policy of the AI, baseline (the game) or experimental (fiscal relief).
    if (options.economic_policy != "baseline" && options.economic_policy != "experimental") {
        std::cerr << "lab: --economic-policy must be baseline or experimental\n";
        return kLabUsage;
    }
    stop_requested = 0;
    std::signal(SIGINT, on_signal);
    std::signal(SIGTERM, on_signal);
    const fs::path& dir = options.out;
    std::error_code ec;
    fs::create_directories(dir, ec);
    if (ec) {
        std::cerr << "lab: cannot create " << dir.generic_string() << ": " << ec.message() << "\n";
        return kLabIo;
    }
    std::optional<json> sidecar;
    if (options.resume) {
        sidecar = read_json_file(dir / "checkpoint.lab.json");
        if (!sidecar) {
            std::cerr << "lab: nothing to resume in " << dir.generic_string() << ": no checkpoint.lab.json\n";
            return kLabUsage;
        }
    } else if (fs::exists(dir / "result.json")) {
        std::cerr << "lab: " << dir.generic_string() << " already holds a run: refused, nothing is overwritten\n";
        return kLabUsage;
    }

    const auto t_total = steady::now();
    Outcome outcome;
    outcome.status = "pending";
    const std::string until_text = options.until ? format_iso(*options.until) : std::string("end of the campaign");
    write_result(dir, options.label, options.seed, until_text, outcome);
    const auto fail = [&](const std::string& experiment, const std::string& reason, int code) {
        outcome.status = "failed";
        outcome.reason = reason;
        write_result(dir, experiment, options.seed, until_text, outcome);
        std::cerr << "lab: failed: " << reason << "\n";
        for (const std::string& e : outcome.errors) std::cerr << "  " << e << "\n";
        return code;
    };

    // Everything essential is checked before the first day: a campaign that lacks something does not start.
    geo::IssueLog campaign_log;
    auto campaign = world::load_campaign(options.root / "data/campaigns" / options.scenario / "campaign.json", campaign_log);
    if (!campaign || campaign_log.has_errors()) {
        for (const geo::Issue& i : campaign_log.items()) outcome.errors.push_back("scenario: " + i.message);
        if (!campaign) outcome.errors.push_back("scenario: data/campaigns/" + options.scenario + "/campaign.json not read");
        return fail(options.label, "scenario not valid", kLabMissingData);
    }
    std::string map_error;
    const auto map = world::read_world_map(options.root / "data/geo/build/world.aegeo", map_error);
    EngineRules rules = load_engine_rules(options.root, options.adjust);
    rules.investment_payback_months = options.investment_payback_months;  // phase 1.7
    rules.economic_policy = options.economic_policy;                      // phase 1.8
    std::shared_ptr<MovementGraph> graph;
    if (map) graph = build_engine_graph(*map, options.root, rules, options.distance_only);
    for (const EngineIssue& i : missing_for_simulation(rules, map ? &*map : nullptr, graph.get())) outcome.errors.push_back(i.component + " (" + i.file + "): " + i.message);
    if (map) {
        geo::IssueLog check;
        world::validate_campaign(*campaign, *map, check);
        for (const geo::Issue& i : check.items())
            if (i.severity == geo::Severity::Error) outcome.errors.push_back("scenario: " + i.message);
    }
    for (const EngineIssue& i : rules.issues)
        if (!i.required) outcome.warnings.push_back(i.component + ": " + i.message);
    if (!outcome.errors.empty()) return fail(options.label, "essential data missing or invalid", kLabMissingData);

    Date until_date = rules.time ? rules.time->end_date : Date{1821, 12, 31};
    if (options.until) until_date = *options.until;
    IdentityRequest request;
    request.root = options.root;
    request.binary = options.binary.empty() ? this_executable({}) : options.binary;
    request.scenario = options.scenario;
    request.label = options.label;
    request.seed = options.seed;
    request.start_date = campaign->start_date;
    request.until_date = format_iso(until_date);
    request.flags = options.flags;
    // Phase 1.7: another horizon is another configuration of the same engine: named in the flags, so in the config_key and the metadata.
    if (options.investment_payback_months != 240) request.flags.push_back("investment_payback_months=" + std::to_string(options.investment_payback_months));
    if (options.economic_policy != "baseline") request.flags.push_back("economic_policy=" + options.economic_policy);  // phase 1.8
    ExperimentIdentity identity = identify_experiment(request);
    if (identity.binary_sha256.empty()) {
        outcome.errors.push_back("binary: " + request.binary.generic_string() + " cannot be read");
        return fail(options.label, "the binary cannot be identified", kLabIo);
    }
    if (sidecar && sidecar->value("config_key", std::string{}) != identity.config_key) {
        outcome.errors.push_back("checkpoint " + sidecar->value("config_key", std::string{}) + ", now " + identity.config_key);
        return fail(sidecar->value("experiment_id", std::string{}), "the checkpoint was made with another binary, other data or other rules", kLabIo);
    }
    const std::string experiment = sidecar ? sidecar->value("experiment_id", identity.experiment_id) : identity.experiment_id;
    identity.experiment_id = experiment;
    until_date = std::min(until_date, rules.time ? rules.time->end_date : until_date);
    if (!sidecar) {
        if (!write_whole(dir / "metadata.json", metadata_json(identity)) || !write_whole(dir / "manifest.json", manifest_json(identity))) return fail(experiment, "cannot write the identity of the run", kLabIo);
    } else {
        std::string stamp = identity.started_at_utc;
        std::replace(stamp.begin(), stamp.end(), ':', '-');
        write_whole(dir / ("metadata.resume." + stamp + ".json"), metadata_json(identity));
    }

    Setup setup;
    setup.scenario = options.scenario;
    setup.seed = options.seed;
    if (rules.time) setup.end = rules.time->end_date;

    std::optional<Simulation> sim;
    Lines lines(dir);
    double wall_before_ms = 0;
    int violations_before = 0, months_before = 0;
    if (sidecar) {
        std::string error;
        std::vector<std::string> warnings;
        auto loaded = load_save(dir / "checkpoint.save.json", options.root, error, warnings);
        if (!loaded) {
            outcome.errors.push_back(error);
            return fail(experiment, "checkpoint not read", kLabIo);
        }
        if (!warnings.empty()) {  // for a game a warning; for an experiment a checkpoint that is not what it was
            outcome.errors = warnings;
            return fail(experiment, "the checkpoint does not match its checksum", kLabIo);
        }
        sim = std::move(loaded);
        install_core_rules(*sim);
        lines.truncate_to((*sidecar)["sizes"]);
        wall_before_ms = sidecar->value("wall_ms", 0.0);
        violations_before = sidecar->value("violations", 0);
        months_before = sidecar->value("months_checked", 0);
    } else {
        sim.emplace(std::move(*campaign), setup);
        install_core_rules(*sim);
        (void)schedule_documented_events(*sim);
    }
    install_engine_systems(*sim, rules, map ? &*map : nullptr, graph);
    if (const std::vector<std::string> broken = check_invariants(sim->state(), 5); !broken.empty()) {
        outcome.errors = broken;
        return fail(experiment, "the state breaks its invariants before the first day", kLabMissingData);
    }
    if (options.before_run) options.before_run(*sim);

    const int until_serial = to_serial(until_date);
    outcome.status = "running";
    outcome.game_date = format_iso(sim->state().date());
    write_result(dir, experiment, options.seed, format_iso(until_date), outcome);

    const Memory memory_start = memory_now();
    const auto sink = [&](WorldActivity::Channel c, const std::string& line) {
        const char* name = "ai.jsonl";
        switch (c) {
            case WorldActivity::Channel::Activity: name = "activity.jsonl"; break;
            case WorldActivity::Channel::Events: name = "events.jsonl"; break;
            case WorldActivity::Channel::States: name = "states.jsonl"; break;
            case WorldActivity::Channel::Ai: name = "ai.jsonl"; break;
            case WorldActivity::Channel::Markets: name = "markets.jsonl"; break;
            case WorldActivity::Channel::Armies: name = "armies.jsonl"; break;
            case WorldActivity::Channel::Wars: name = "wars.jsonl"; break;
            case WorldActivity::Channel::Sieges: name = "sieges.jsonl"; break;
            case WorldActivity::Channel::Reigns: name = "reigns.jsonl"; break;
        }
        lines.add(name, line);
    };
    // Phase 1.4: the war statistics of E4.5.1 follow every war; they only look (sim/war_stats.hpp).
    sim->state().war_stats = std::make_shared<WarStats>();
    WorldActivity activity(sim->state(), sink, [&]() { return sim->checksum(); }, rules.military ? &*rules.military : nullptr);
    InvariantMonitor monitor(sim->state());
    // Phase 1.6: the decisions of the AI, only when asked (sim/decision_telemetry.hpp); it looks and draws nothing.
    if (options.telemetry) {
        sim->state().telemetry = std::make_shared<DecisionTelemetry>();
        if (!sidecar) lines.add("telemetry.jsonl", DecisionTelemetry::header(experiment, std::to_string(options.seed), rules.investment_payback_months, rules.economic_policy));
    }
    if (!sidecar) {
        lines.add("activity.jsonl", json{{"schema", "aeternum-activity/3"}, {"start", json::parse(WorldActivity::world_line(sim->state()))}}.dump());
        activity.initial(sim->state());  // phase 1.3: the states before the first day
        lines.flush();
    }
    json decades = sidecar ? sidecar->value("decades", json::array()) : json::array();
    auto t_run = steady::now();
    auto t_decade = t_run;
    int violations = violations_before;
    const auto wall_ms = [&]() { return wall_before_ms + std::chrono::duration<double, std::milli>(steady::now() - t_run).count(); };
    std::string caught, failing_system;
    bool interrupted = false, io_failed = false;
    try {
        while (sim->state().today < until_serial && !sim->finished()) {
            if (stop_requested) {
                interrupted = true;
                break;
            }
            (void)sim->advance(1);
            sim->state().war_stats->observe(sim->state());
            if (sim->state().telemetry) sim->state().telemetry->observe(sim->state());
            for (const std::string& v : monitor.observe(sim->state())) {
                if (violations < 1000) lines.add("anomalies.jsonl", json{{"date", format_iso(sim->state().date())}, {"kind", "invariant"}, {"text", v}}.dump());
                ++violations;
            }
            if (!activity.observe(sim->state())) continue;
            // A year has closed.
            if (sim->state().telemetry)
                for (std::string& t : sim->state().telemetry->close_year(sim->state(), sim->state().date().year - 1, false)) lines.add("telemetry.jsonl", std::move(t));
            io_failed = !lines.flush() || io_failed;
            const Date d = sim->state().date();
            if (d.year % 10 == 4) {
                const auto now = steady::now();
                const Memory m = memory_now();
                decades.push_back({{"date", format_iso(d)}, {"seconds", std::chrono::duration<double>(now - t_decade).count()}, {"private_mb", static_cast<double>(m.private_bytes) / 1048576.0}});
                t_decade = now;
                const int years_run = d.year - from_serial(sim->state().start_day).year;
                if (options.checkpoint_years > 0 && years_run % options.checkpoint_years == 0) {
                    std::string error;
                    SaveMeta meta;
                    meta.label = "checkpoint";
                    meta.game_version = "lab";
                    if (!write_save(*sim, meta, dir / "checkpoint.save.json", error)) {
                        outcome.warnings.push_back("checkpoint not written at " + format_iso(d) + ": " + error);
                    } else {
                        const json saved{{"experiment_id", experiment}, {"config_key", identity.config_key}, {"date", format_iso(d)}, {"sizes", lines.sizes()}, {"wall_ms", wall_ms()}, {"violations", violations}, {"months_checked", months_before + monitor.months_checked()}, {"decades", decades}};
                        write_whole(dir / "checkpoint.lab.json", saved.dump(1));
                    }
                }
            }
        }
    } catch (const std::exception& e) {
        caught = e.what();
        failing_system = sim->running();
    } catch (...) {
        caught = "unknown exception";
        failing_system = sim->running();
    }

    const double run_ms = wall_ms();
    outcome.game_date = format_iso(sim->state().date());
    outcome.days = sim->state().today - sim->state().start_day;
    outcome.violations = violations;
    outcome.months_checked = months_before + monitor.months_checked();
    outcome.reached_until = caught.empty() && sim->state().today >= until_serial;
    // What it has, whatever happened: a failed run keeps its diagnostics.
    std::string finishing_error;
    if (caught.empty() && !interrupted) {
        try {
            activity.finish(sim->state());
            // A year cut short by the end of the run: its decisions so far, said to be partial.
            if (const Date d = sim->state().date(); sim->state().telemetry && !(d.month == 1 && d.day == 1))
                for (std::string& t : sim->state().telemetry->close_year(sim->state(), d.year, true)) lines.add("telemetry.jsonl", std::move(t));
        } catch (const std::exception& e) {
            finishing_error = e.what();
        }
    }
    if (!lines.flush()) io_failed = true;
    std::uint64_t final_checksum = 0;
    std::string checksum_error;
    try {
        final_checksum = sim->checksum();
    } catch (const std::exception& e) {
        checksum_error = e.what();
    }
    outcome.final_checksum = hex64(final_checksum);
    write_whole(dir / "checksum.json", json{{"final", outcome.final_checksum}, {"date", outcome.game_date}, {"seed", std::to_string(options.seed)}, {"note", "checksum of the world (Simulation::checksum): not a hash of files"}}.dump(1));
    write_whole(dir / "metrics.json", json{{"end", json::parse(WorldActivity::world_line(sim->state()))}, {"years_closed_in_this_process", activity.years_closed()}}.dump(1));

    if (caught.empty() && !interrupted && options.final_save) {
        std::string error;
        SaveMeta meta;
        meta.label = "final";
        meta.game_version = "lab";
        if (write_save(*sim, meta, dir / "final.save.json", error)) {
            std::vector<std::string> warnings;
            const auto check = load_save(dir / "final.save.json", options.root, error, warnings);
            outcome.final_save_verified = check.has_value() && warnings.empty() && check->checksum() == final_checksum;
        } else {
            outcome.warnings.push_back("final save: " + error);
        }
    }
    const Memory memory_end = memory_now();
    const double years = static_cast<double>(outcome.days) / 365.2425;
    write_whole(dir / "performance.json", json{{"wall_seconds_simulation", run_ms / 1000.0},
                                               {"wall_seconds_process", std::chrono::duration<double>(steady::now() - t_total).count() + wall_before_ms / 1000.0},
                                               {"seconds_per_year", years > 0 ? run_ms / 1000.0 / years : 0.0},
                                               {"ms_per_day", outcome.days > 0 ? run_ms / outcome.days : 0.0},
                                               {"days", outcome.days},
                                               {"memory_start", memory_json(memory_start)},
                                               {"memory_end", memory_json(memory_end)},
                                               {"decades", decades},
                                               {"file_sizes", lines.sizes()}}
                                                  .dump(1));
    int code = kLabOk;
    if (!caught.empty() || !finishing_error.empty() || !checksum_error.empty()) {
        outcome.status = "failed";
        outcome.reason = !caught.empty() ? caught : !finishing_error.empty() ? finishing_error : checksum_error;
        outcome.system = failing_system;
        code = kLabFailed;
        std::cerr << "lab: failed on " << outcome.game_date << ", seed " << options.seed << ", system " << (failing_system.empty() ? "unknown" : failing_system) << ": " << outcome.reason << "\n";
    } else if (interrupted) {
        outcome.status = "interrupted";
        outcome.reason = "stop requested";
        code = kLabInterrupted;
    } else if (!outcome.reached_until) {
        outcome.status = "failed";
        outcome.reason = "the calendar stopped before the date asked";
        code = kLabFailed;
    } else if (io_failed) {
        outcome.status = "failed";
        outcome.reason = "some results could not be written";
        code = kLabIo;
    } else {
        outcome.status = "completed";
        if (violations > 0) code = kLabInvariants;
    }
    write_result(dir, experiment, options.seed, format_iso(until_date), outcome);
    std::printf("lab %s: %s, seed %llu, %d days to %s, checksum %s, %d invariant violations, %.1f s\n", experiment.c_str(), outcome.status.c_str(), static_cast<unsigned long long>(options.seed), outcome.days, outcome.game_date.c_str(), outcome.final_checksum.c_str(), violations, run_ms / 1000.0);
    return code;
}

int lab_command(const std::vector<std::string>& args, const fs::path& default_root) {
    LabOptions o;
    o.root = default_root;
    const auto usage = []() {
        std::cerr << "usage: aeternum_sim lab --out DIR [--root DIR] [--scenario ID] [--seed N] [--until YYYY-MM-DD] [--label NAME]\n"
                     "                        [--checkpoint-years N] [--no-final-save] [--resume] [--telemetry]\n"
                     "                        [--investment-payback-months 240|300|360] [--economic-policy baseline|experimental]\n";
        return static_cast<int>(kLabUsage);
    };
    try {
        for (std::size_t i = 1; i < args.size(); ++i) {
            const auto value = [&]() -> std::string { return i + 1 < args.size() ? args[++i] : std::string{}; };
            if (args[i] == "--root") o.root = value();
            else if (args[i] == "--out") o.out = value();
            else if (args[i] == "--scenario") o.scenario = value();
            else if (args[i] == "--label") o.label = value();
            else if (args[i] == "--seed") o.seed = std::stoull(value());
            else if (args[i] == "--checkpoint-years") o.checkpoint_years = std::stoi(value());
            else if (args[i] == "--no-final-save") o.final_save = false;
            else if (args[i] == "--resume") o.resume = true;
            else if (args[i] == "--telemetry") o.telemetry = true;
            else if (args[i] == "--investment-payback-months") o.investment_payback_months = std::stoi(value());
            else if (args[i] == "--economic-policy") o.economic_policy = value();
            else if (args[i] == "--until") {
                o.until = parse_date(value());
                if (!o.until) return usage();
            } else {
                std::cerr << "unknown argument " << args[i] << "\n";
                return usage();
            }
        }
    } catch (const std::exception&) {
        return usage();
    }
    // A resumed run would start the telemetry from nothing in the middle of a year: refused rather than half recorded.
    if (o.out.empty() || (o.checkpoint_years % 10) != 0 || o.checkpoint_years < 0 || (o.telemetry && o.resume)) return usage();
    return run_lab(o);
}

}  // namespace aeternum::sim
