#pragma once
// The one way of building the engine of a campaign (docs/reports/simulation_lab/PHASE_1_2_REPORT.md):
// which rule files it reads and how, what it refuses to run without, and the order its systems are
// installed in. The game, `aeternum_sim` and `aeternum_export` all come here; what is theirs alone
// (a window, a report, a file to write) stays with them.

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "sim/clock.hpp"
#include "sim/court_events.hpp"
#include "sim/crises.hpp"
#include "sim/currency.hpp"
#include "sim/diplomacy.hpp"
#include "sim/dynasty.hpp"
#include "sim/economy.hpp"
#include "sim/goods.hpp"
#include "sim/merchants.hpp"
#include "sim/military.hpp"
#include "sim/movement_graph.hpp"
#include "sim/policy.hpp"
#include "sim/politics.hpp"
#include "sim/statehood.hpp"
#include "sim/rebellion.hpp"
#include "sim/heraldry_evolution.hpp"
#include "sim/state_formation.hpp"
#include "sim/simulation.hpp"
#include "sim/trade.hpp"

namespace aeternum::world {
struct WorldMap;
struct Scenario;
}

namespace aeternum::sim {

// Something the engine could not read, with the file that is to blame.
struct EngineIssue {
    std::string component, file, message;
    bool required = true;  // false: a documented fallback exists and the run may go on, saying so
};

struct EngineRules {
    std::optional<TimeConfig> time;
    std::optional<EconomyRules> economy;
    std::optional<CurrencyRules> currencies;
    std::optional<GoodsRules> goods;
    std::optional<TradeRules> trade;
    std::optional<MerchantRules> merchants;
    std::optional<PolicyRules> policy;
    std::optional<CrisisRules> crises;
    std::optional<MilitaryRules> military;
    std::optional<DiplomacyRules> diplomacy;
    std::shared_ptr<const DynastyRules> dynasty;
    std::optional<PoliticsRules> politics;
    std::shared_ptr<const StatehoodRules> statehood;  // phase 3.1 (sim/statehood.hpp)
    std::optional<RebellionRules> rebellion;           // ED-3.2 (sim/rebellion.hpp)
    std::optional<StateRules> states;                  // ED-3.3 (sim/state_formation.hpp)
    std::shared_ptr<const HeraldryRules> heraldry;     // ED-3.4 (sim/heraldry_evolution.hpp)
    std::shared_ptr<CourtEvents> court_events;
    std::shared_ptr<const ChronicleRules> chronicle;  // ED-3.7 (sim/chronicle.hpp)
    std::shared_ptr<const StrategyRules> strategy;    // ED-3.8 (sim/strategy.hpp)
    std::vector<EngineIssue> issues;
    // Phase 1.7, an experiment only: the payback horizon of the economic AI (AiEconomyPolicy::max_payback_months).
    // The game, the CLI and the export always use 240; only `aeternum_sim lab --investment-payback-months` changes it.
    int investment_payback_months = 240;
    // Phase 1.8, an experiment only: "baseline" (the game) or "experimental" (fiscal relief, AiEconomyPolicy::fiscal_relief).
    std::string economic_policy = "baseline";
};

// Every rule file under `root`. `adjust` changes the military rules before anything depends on them:
// the comparisons with earlier phases reach the courts as well.
[[nodiscard]] EngineRules load_engine_rules(const std::filesystem::path& root, const std::function<void(MilitaryRules&)>& adjust = {});

// The land graph and, unless `distance_only`, the environment of the march. What is missing goes in `issues`:
// without environment and climate a march is another thing (required); without the history alone
// the modern reference is used, as documented in sim/movement_environment.hpp (not required).
[[nodiscard]] std::shared_ptr<MovementGraph> build_engine_graph(const world::WorldMap& map, const std::filesystem::path& root, EngineRules& rules, bool distance_only = false);

// What a campaign cannot run without: a line for each thing that is missing, with its file.
// Empty: the engine is complete. The game shows a degraded world instead; the simulators refuse it.
[[nodiscard]] std::vector<EngineIssue> missing_for_simulation(const EngineRules& rules, const world::WorldMap* map, const MovementGraph* graph);

// What the installation did, apart from the systems.
struct EngineInstalled {
    int regiments_raised = 0;
};
// Adds every system of the engine to a new or a loaded campaign, in the canonical order. Reads nothing
// from a save: only the rules. Whatever is absent is skipped, so callers that accept a partial world can.
EngineInstalled install_engine_systems(Simulation& simulation, EngineRules& rules, const world::WorldMap* map, std::shared_ptr<const MovementGraph> graph);

// Phase 4.1: the second half of a load (load_save is the first), on the loaded game before it replaces anything: the
// core rules and every system, which rebuild the derived data (place names, registries of older formats, indices),
// then the invariants on the rebuilt state. False with `error`: the loaded game is to be thrown away, the caller's game
// stays as it was.
[[nodiscard]] bool complete_load(Simulation& loaded, EngineRules& rules, const world::WorldMap* map, std::shared_ptr<const MovementGraph> graph, std::string& error);

// Phase 4.5: a new campaign from a scenario (world/scenario.hpp), built as a candidate apart from any game in progress:
// the scenario's world copied (the scenario is never written), the core rules, its dated events, every system, the
// treasuries and armies the scenario gives (its armies replace those the rules would raise), then the invariants. The
// scenario should have passed validate_scenario. nullopt with `error`: only the candidate is lost.
struct ScenarioStart {
    DataEvents events;
    EngineInstalled installed;
};
[[nodiscard]] std::optional<Simulation> start_scenario(const world::Scenario& scenario, Setup setup, EngineRules& rules, const world::WorldMap* map,
                                                       std::shared_ptr<const MovementGraph> graph, std::string& error, ScenarioStart* report = nullptr);

// The unit types of the military rules, for validate_scenario (empty without them).
[[nodiscard]] std::vector<std::string> unit_type_ids(const EngineRules& rules);

// The systems of a complete engine in the order they run: daily, monthly, yearly.
[[nodiscard]] const std::vector<std::string>& canonical_system_names();

}  // namespace aeternum::sim
