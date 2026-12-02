#pragma once
// One run of the laboratory: `aeternum_sim lab` (docs/reports/simulation_lab/PHASE_1_2_REPORT.md). It builds the engine
// as the game does, refuses to start without what a campaign needs, and leaves in its directory, file by file, who
// produced the result, what the world did and how the run ended. Orchestration lives outside, one process per run.
//
//   metadata.json, manifest.json    who: the hashes of binary, sources, rules, scenario, geography
//   result.json                     how it ended: pending | running | completed | failed | interrupted
//   activity.jsonl, events.jsonl,   what the world did (sim/world_activity.hpp), appended as the run goes on
//     states.jsonl, ai.jsonl
//   anomalies.jsonl                 the invariants broken, month by month
//   checksum.json, metrics.json     the state of the world at the end, and its checksum
//   performance.json                real time and memory
//   checkpoint.save.json, final.save.json   ordinary saves of the game (format unchanged), checkpoint.lab.json

#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "sim/date.hpp"
#include "sim/simulation.hpp"

namespace aeternum::sim {

struct MilitaryRules;

// What the run's process returns.
enum LabExit { kLabOk = 0, kLabUsage = 2, kLabMissingData = 3, kLabIo = 4, kLabInvariants = 5, kLabFailed = 6, kLabInterrupted = 7 };

struct LabOptions {
    std::filesystem::path root, out;
    std::string scenario = "world_1444", label;
    std::uint64_t seed = 1444;
    std::optional<Date> until;     // default: the end of the campaign in data/rules/time.json
    int checkpoint_years = 50;     // a whole number of decades; 0: none
    bool resume = false;           // from checkpoint.lab.json in `out`, with the same config_key
    bool final_save = true;
    int investment_payback_months = 240;  // phase 1.7: 240 (the game), 300 or 360; another value is part of the configuration (flags)
    std::string economic_policy = "baseline";  // phase 1.8: baseline (the game) or experimental; experimental is part of the configuration (flags)
    bool telemetry = false;        // phase 1.6: telemetry.jsonl, the decisions of the AI; not part of the identity, it changes nothing
    std::filesystem::path binary;  // what ran; default: this process
    std::vector<std::string> flags;
    std::function<void(MilitaryRules&)> adjust;  // the comparison switches, already named in `flags`
    bool distance_only = false;
    // For the tests of what happens when a run breaks: added to the systems, after all the others.
    std::function<void(Simulation&)> before_run;
};

// Runs it, writing to options.out. Never throws. A directory with a result is never overwritten: without `resume` it is refused.
int run_lab(const LabOptions& options);

// `aeternum_sim lab ...`
int lab_command(const std::vector<std::string>& args, const std::filesystem::path& default_root);

// Asked by the signal handler: the run stops at the end of the day and says "interrupted".
void request_lab_stop();

}  // namespace aeternum::sim
