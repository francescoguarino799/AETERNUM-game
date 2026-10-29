#pragma once
// Campaign data (data/campaigns/<id>/campaign.json): nations and the state of
// each province at the start date. This is the historical/political layer and
// is deliberately separate from geography and from province shapes.

#include <array>
#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "geo/issues.hpp"
#include "world/world_map.hpp"

namespace aeternum::world {

// The person at the head of a nation on the start date, as documented. Empty
// fields are unknown: nothing is filled in.
struct RulerInfo {
    std::string name;
    std::string title;
    std::string reign_start, reign_end;  // partial dates
    std::string status, confidence;
    std::string notes;
    std::vector<std::string> sources;
    // Identity of the person (docs/rulers.md), from the Wikidata snapshot; empty = unknown.
    std::string wikidata;                // Q-id of the person
    std::string short_name, full_name;   // for the map; with numerals and epithets
    char sex = 'm';
    std::string birth, death;            // partial ISO dates as documented ("1389-09-27", "1389-09", "1389")
    std::string birth_calendar, death_calendar;  // "julian" | "gregorian" as Wikidata labels them
    std::string religion, religion_source;       // source: "wikidata" | "office" (the religion of the office held)
    std::string culture, culture_source;
    bool de_facto = false;               // holds power without the sovereign office (e.g. Cosimo de' Medici)
    std::string association, association_detail;  // confirmed | compatible | conflict | not_in_wikidata | no_item
    // Designated or recognised heir, only when documented.
    std::string heir_name, heir_title, heir_relation;
    std::vector<std::string> heir_sources;
    [[nodiscard]] bool empty() const { return name.empty(); }
};

struct Nation {
    std::string tag;
    std::string name;
    std::array<std::uint8_t, 3> color{128, 128, 128};
    std::string government;
    // Historical detail (campaigns built from data/history; all optional).
    std::string entity_id;     // stable key in the historical dataset
    std::string entity_type;   // kingdom, republic, khanate, ...
    std::string region;        // census "macro/sub"
    std::string capital;       // province id of the capital, when documented
    std::string capital_name;
    std::string overlord;      // tag
    std::string ruler;         // name and title of the ruler on the start date
    std::string status;        // draft | in_review | verified | needs_revision | disputed | unknown
    std::string confidence;    // high | medium | low
    std::string notes;
    std::vector<std::string> sources;  // "source: citation" lines
    std::vector<std::string> cultures, religions;  // of the court or ruling group, not of the whole population
    std::vector<std::string> languages;            // of administration or court
    std::vector<std::string> name_variants;
    std::string capital_note;  // e.g. where the court actually resides
    std::string start_date, end_date;  // existence of the entity (partial dates)
    RulerInfo head;  // structured ruler; `ruler` above stays the one-line summary
    // Without a head: what governs (docs/rulers.md). collective | vacant | disputed |
    // unidentified; "" in campaigns that do not say (the game then generates a ruler).
    std::string government_kind, government_office, government_note;
};

// Every field is optional: unknown historical facts stay unknown instead of
// being filled with invented values.
struct ProvinceState {
    std::string owner;  // nation tag; empty = unowned / not yet researched
    std::string culture;
    std::string religion;
    std::optional<std::int64_t> population;
    std::optional<int> base_tax;
    std::optional<int> base_production;
    std::optional<int> base_manpower;
    // Political attribution detail (campaigns built from data/history).
    std::string controller;       // tag of whoever holds it de facto, when different
    std::string local_authority;  // tag of a local power under the owner
    std::vector<std::string> claims;  // tags
    std::string attribution;      // attributed | uncertain | no_polity_identified | ...
    std::string confidence;       // high | medium | low
    std::vector<std::string> peoples;  // names of peoples without a state in this model
    std::string rule;             // territorial rule that produced the attribution
    std::string gap;              // research gap id
    std::string notes;
    std::vector<std::string> sources;
    [[nodiscard]] bool uncertain() const { return attribution == "uncertain" || confidence == "low"; }
};

// A political relation in force on the start date (no dynamic diplomacy yet).
struct Relation {
    std::string type;  // vassal, tributary, war, personal_union, ... (docs/history.md)
    std::string a, b;  // tags; for dependencies a is the subject and b the overlord
    std::string since;
    std::string status;
    std::string confidence;
    std::string notes;
};

struct Campaign {
    std::string id;
    std::string name;
    std::string status;  // "demo", "draft", "reviewed"
    std::string start_date;
    std::string description;
    std::vector<Nation> nations;
    std::map<std::string, ProvinceState> provinces;  // by province id
    std::vector<Relation> relations;

    [[nodiscard]] const Nation* nation(std::string_view tag) const {
        for (const Nation& n : nations) {
            if (n.tag == tag) return &n;
        }
        return nullptr;
    }
    [[nodiscard]] const ProvinceState* state(const std::string& province_id) const {
        const auto it = provinces.find(province_id);
        return it == provinces.end() ? nullptr : &it->second;
    }
};

[[nodiscard]] std::optional<Campaign> parse_campaign(std::string_view text, std::string_view context, geo::IssueLog& log);
[[nodiscard]] std::optional<Campaign> load_campaign(const std::filesystem::path& path, geo::IssueLog& log);

// Cross-checks a campaign against the provinces that actually exist.
void validate_campaign(const Campaign& campaign, const WorldMap& map, geo::IssueLog& log);

}  // namespace aeternum::world
