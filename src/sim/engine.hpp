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
#include "sim/simulation.hpp"
#include "sim/trade.hpp"

namespace aeternum::world {
struct WorldMap;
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
    std::shared_ptr<CourtEvents> court_events;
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

// The systems of a complete engine in the order they run: daily, monthly, yearly.
[[nodiscard]] const std::vector<std::string>& canonical_system_names();

}  // namespace aeternum::sim
