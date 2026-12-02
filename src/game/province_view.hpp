#pragma once
// What the interface shows of one province (phase 2.6, docs/interface.md): the province panel, its neighbours and the
// tooltip on the map, from one model. Pure and read only: the world map, the campaign, the simulation (when a game
// runs) and the static environment of the provinces. Only values the data hold: a field the scenario does not record is
// left out, or said to be missing — never filled in.

#include <cstdint>
#include <string>
#include <vector>

#include "sim/economy.hpp"
#include "sim/military.hpp"
#include "sim/simulation.hpp"
#include "world/campaign.hpp"
#include "world/environment.hpp"
#include "world/world_map.hpp"

namespace aeternum::game {

struct ProvinceFact {
    std::string icon;   // a semantic icon of src/ui (may be empty)
    std::string label;
    std::string value;
    std::string note{};  // a second, smaller line
    std::string tip{};  // what the value means or where it comes from (tooltip)
    bool missing = false;
};

struct ProvinceNeighbour {
    std::uint32_t index = 0;  // in WorldMap::provinces
    std::string name;
    std::string owner, owner_name;            // "" = no holder in the scenario
    std::string controller, controller_name;  // only when it differs from the owner
    bool occupied = false;                    // held by someone other than its owner
};

struct ProvinceView {
    bool valid = false;
    std::uint32_t index = 0;
    std::string id, name;
    std::string owner, owner_name;            // "" = no holder
    std::string controller, controller_name;  // only when it differs from the owner
    bool occupied = false;
    bool capital = false;     // the capital of its owner
    bool own = false;         // held by the state played
    bool coastal = false;
    std::string place;        // "Europa · costiera": where it is, in a few words
    std::vector<ProvinceFact> territory, economy, military, geography;
    std::vector<ProvinceNeighbour> neighbours;  // land neighbours, by name
    std::vector<std::string> seas;              // the sea zones along its coast, by name
    std::vector<std::string> tooltip;           // the name first, then a few short lines
};

struct ProvinceContext {
    const world::WorldMap& map;
    const world::Campaign* campaign = nullptr;
    const sim::GameState* state = nullptr;  // null: no game running
    const sim::EconomyRules* economy = nullptr;
    const sim::MilitaryRules* military = nullptr;
    const world::EnvironmentDb* environment = nullptr;  // null: not loaded (the section says so)
    std::string player;                                // the state played, "" for the observer
};

[[nodiscard]] ProvinceView province_view(const ProvinceContext& ctx, std::uint32_t index);
[[nodiscard]] const char* continent_name(const std::string& id);  // "Europa"; the id itself when unknown

}  // namespace aeternum::game
