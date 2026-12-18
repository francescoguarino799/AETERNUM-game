#pragma once
// Phase 4.8: the identity of a campaign, outside the simulation (docs/reports/PHASE_4_8_CAMPAIGN_IDENTITY_REPORT.md).
// The record itself is sim::CampaignIdentity, written in every save's `meta.campaign`; this file makes it at the start,
// names it, renames it and gathers the saves of one campaign. No SDL: tests/test_campaign_identity.cpp checks it.
//
// - Campaign: the game played from one start, with one id for all its life (saves, autosaves, loads, migrations).
// - Save: a picture of a campaign at one date (its file; its content's SHA-256 in `meta.integrity`).
// - Scenario: the data the campaign started from (its id, version and fingerprint are kept in the origin).
// - Initial nation: the state chosen before the start (tag and name of that day, never updated).
// - Current state: the player's state as it is now (`meta.player`, `meta.player_name` of each save).

#include <cstddef>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "sim/save.hpp"

namespace aeternum::game {

// 32 lowercase hex characters from std::random_device and the clock: never the game's random numbers, so the
// simulation's determinism is untouched.
[[nodiscard]] std::string new_campaign_id();

struct CampaignStart {
    std::string scenario, scenario_name;  // id and name shown of the scenario
    int scenario_version = 0;
    std::string scenario_sha256, start_date;
    std::string nation, nation_name;      // "" = observer
    std::uint64_t seed = 0;
    std::string created_at;               // real time, UTC ISO 8601
};
// A new campaign: a new id, the origin as given, the default name.
[[nodiscard]] sim::CampaignIdentity new_campaign(const CampaignStart& start);

// "Repubblica di Venezia — Campagna del 1492"; an observer: "<scenario> — Campagna del <year>". Built from the data of
// the start, never from history written here.
[[nodiscard]] std::string default_campaign_name(const std::string& nation_name, const std::string& scenario_name, const std::string& start_date);
// The name shown: the one given, else the default from what is known (the current state's name for a legacy campaign
// whose initial name is unknown).
[[nodiscard]] std::string campaign_display_name(const sim::SaveMeta& meta, const std::string& scenario_name);

// A default name not taken by another campaign among `saves`: "<name>", else "<name> (2)", "(3)", ... Two campaigns
// started the same way stay told apart in the lists (their ids differ anyway).
[[nodiscard]] std::string unique_campaign_name(const std::string& name, const std::string& id, const std::vector<sim::SaveInfo>& saves);

// The name of each campaign as its most recent save says it (by saved_at): a renamed campaign reads the same in all its
// saves, older ones included (their files keep the name they were written with).
[[nodiscard]] std::map<std::string, std::string> latest_campaign_names(const std::vector<sim::SaveInfo>& saves);
// A copy of `meta` with the campaign's latest name.
[[nodiscard]] sim::SaveMeta with_latest_name(const sim::SaveMeta& meta, const std::map<std::string, std::string>& latest);

// For a row of a list: the campaign's name, and the current state when the name does not already say it.
[[nodiscard]] std::string campaign_line(const sim::SaveMeta& meta, const std::string& scenario_name);

// A name the player types: trimmed, control characters refused, at most kMaxCampaignNameChars letters (any language).
// It is only ever written inside the save, never a file name.
inline constexpr std::size_t kMaxCampaignNameChars = 80;
struct CampaignNameCheck {
    bool ok = false;
    std::string name;
    std::string reason;
};
[[nodiscard]] CampaignNameCheck check_campaign_name(std::string_view text);
// Renames: only the name changes (the id, the origin and the simulation do not).
bool rename_campaign(sim::CampaignIdentity& campaign, std::string_view text, std::string& reason);

[[nodiscard]] const char* campaign_status_label(sim::CampaignStatus status);  // "completa", "precedente alla 4.8", ...

// The saves of one campaign in a list of saves (loadable ones, by id). `conflict`: two saves share the id but not the
// origin (a copied or edited file): the list says so instead of merging them silently.
struct CampaignGroup {
    std::string id;
    std::vector<std::size_t> saves;  // indices, newest first as in the list given
    bool conflict = false;
};
[[nodiscard]] std::vector<CampaignGroup> group_by_campaign(const std::vector<sim::SaveInfo>& saves);
[[nodiscard]] std::size_t saves_of_campaign(const std::vector<sim::SaveInfo>& saves, const std::string& id);

}  // namespace aeternum::game
