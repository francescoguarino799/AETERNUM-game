#include "sim/journal.hpp"

#include <algorithm>
#include <array>
#include <optional>
#include <string_view>

namespace aeternum::sim {

namespace {

template <std::size_t N>
bool one_of(const std::string& kind, const std::array<std::string_view, N>& kinds) {
    return std::find(kinds.begin(), kinds.end(), kind) != kinds.end();
}

// Kinds told about any state, and kinds told only about the state played.
constexpr std::array<std::string_view, 25> kWorld = {"revolution", "coup", "regime_change", "reign_end", "bankruptcy", "message", "war_declared", "peace", "alliance", "alliance_broken", "ally_joins",
                                                    "succession", "succession_crisis", "election", "marriage", "pact", "pact_broken", "denounce",
                                                    // ED-3.3: the map of states changes.
                                                    "state_founded", "state_restored", "state_dissolved", "states_unified", "state_exile", "state_annexed",
                                                    // ED-3.4: a state adopts a new identity (founding, revolution, restoration).
                                                    "heraldry_adopted"};
constexpr std::array<std::string_view, 46> kOwn = {
    "state_secession", "heraldry_changed", "capital_moved", "state_recognized", "state_not_recognized",
    "political_crisis", "politics", "gift",           "war_declared_on", "heir_born", "heir_died", "court_event", "proposal_received", "proposal_declined", "proposal_expired",
    "truce_ended",    "pact_expired", "marriage_ended", "script_error",
    "accounts",       "deficit",      "forced_loan",       "tax",          "invest",         "loan",           "repay",
    "recruit",        "recruit_done", "recruit_cancelled", "disband",      "army_split",     "army_merged",    "order",
    "order_stopped",  "order_cancelled", "army_arrived",   "commander_hired", "commander_assigned", "commander_removed", "battle_started",
    "battle_won",     "battle_lost",  "army_destroyed",    "occupied",     "province_occupied", "liberated"};
constexpr std::array<std::string_view, 20> kWarnings = {"state_secession", "state_not_recognized", "political_crisis", "revolution", "coup", "succession", "succession_crisis", "proposal_received", "script_error", "heir_died", "war_declared_on", "deficit",        "forced_loan", "bankruptcy",     "reign_end",        "order_cancelled",
                                                       "battle_started", "battle_lost", "army_destroyed", "province_occupied"};

std::optional<Notice> notice_of(const GameState& state, const LogEntry& e) {
    const bool own = !state.player.empty() && e.subject == state.player;
    if (!one_of(e.kind, kWorld) && !(own && one_of(e.kind, kOwn))) return std::nullopt;
    Notice n;
    n.day = e.day;
    n.kind = e.kind;
    n.subject = e.subject;
    n.text = e.text;
    n.own = own;
    n.warning = own && one_of(e.kind, kWarnings);
    return n;
}

}  // namespace

std::vector<Notice> notices(const GameState& state, std::size_t from) {
    std::vector<Notice> out;
    for (std::size_t i = from; i < state.log.size(); ++i)
        if (auto n = notice_of(state, state.log[i])) out.push_back(std::move(*n));
    return out;
}

std::vector<Notice> recent_notices(const GameState& state, std::size_t count) {
    std::vector<Notice> out;
    for (std::size_t i = state.log.size(); i > 0 && out.size() < count; --i)
        if (auto n = notice_of(state, state.log[i - 1])) out.push_back(std::move(*n));
    return out;
}

}  // namespace aeternum::sim
