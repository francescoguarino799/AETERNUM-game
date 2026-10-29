#include "world/campaign.hpp"

#include <fstream>
#include <nlohmann/json.hpp>
#include <set>
#include <sstream>

#include "world/ids.hpp"

namespace aeternum::world {

namespace {

using nlohmann::json;

std::string text(const json& object, const char* key, bool required) {
    if (!object.contains(key) || object[key].is_null()) {
        if (required) throw std::runtime_error(std::string("missing '") + key + "'");
        return {};
    }
    if (!object[key].is_string()) throw std::runtime_error(std::string("'") + key + "' must be a string");
    return object[key].get<std::string>();
}

template <typename T>
std::optional<T> integer(const json& object, const char* key) {
    if (!object.contains(key) || object[key].is_null()) return std::nullopt;
    if (!object[key].is_number_integer()) throw std::runtime_error(std::string("'") + key + "' must be an integer");
    return object[key].get<T>();
}

std::vector<std::string> strings(const json& object, const char* key) {
    std::vector<std::string> out;
    if (!object.contains(key) || object[key].is_null()) return out;
    if (!object[key].is_array()) throw std::runtime_error(std::string("'") + key + "' must be an array of strings");
    for (const json& v : object[key]) {
        if (!v.is_string()) throw std::runtime_error(std::string("'") + key + "' must be an array of strings");
        out.push_back(v.get<std::string>());
    }
    return out;
}

std::array<std::uint8_t, 3> parse_color(const std::string& hex) {
    if (hex.size() != 7 || hex[0] != '#') throw std::runtime_error("color must be #rrggbb");
    std::array<std::uint8_t, 3> rgb{};
    for (std::size_t i = 0; i < 3; ++i) {
        const std::string part = hex.substr(1 + i * 2, 2);
        std::size_t used = 0;
        const unsigned long value = std::stoul(part, &used, 16);
        if (used != 2) throw std::runtime_error("color must be #rrggbb");
        rgb[i] = static_cast<std::uint8_t>(value);
    }
    return rgb;
}

}  // namespace

std::optional<Campaign> parse_campaign(std::string_view source, std::string_view context, geo::IssueLog& log) {
    const std::string where(context);
    json root;
    try {
        root = json::parse(source.begin(), source.end());
    } catch (const json::parse_error& e) {
        log.error("campaign.syntax", where + ": invalid JSON (" + e.what() + ")");
        return std::nullopt;
    }
    Campaign campaign;
    try {
        campaign.id = text(root, "id", true);
        campaign.name = text(root, "name", true);
        campaign.status = text(root, "status", true);
        campaign.start_date = text(root, "start_date", true);
        campaign.description = text(root, "description", false);
        if (!is_valid_key(campaign.id)) throw std::runtime_error("campaign id must be lowercase snake_case");
        if (!root.contains("nations") || !root["nations"].is_array()) throw std::runtime_error("missing 'nations' array");
        if (!root.contains("provinces") || !root["provinces"].is_object()) {
            throw std::runtime_error("missing 'provinces' object");
        }
    } catch (const std::exception& e) {
        log.error("campaign.structure", where + ": " + e.what());
        return std::nullopt;
    }

    for (const json& entry : root["nations"]) {
        try {
            Nation nation;
            nation.tag = text(entry, "tag", true);
            nation.name = text(entry, "name", true);
            nation.government = text(entry, "government", false);
            nation.color = parse_color(text(entry, "color", true));
            nation.entity_id = text(entry, "entity", false);
            nation.entity_type = text(entry, "type", false);
            nation.region = text(entry, "region", false);
            nation.capital = text(entry, "capital", false);
            nation.capital_name = text(entry, "capital_name", false);
            nation.overlord = text(entry, "overlord", false);
            nation.ruler = text(entry, "ruler", false);
            nation.status = text(entry, "status", false);
            nation.confidence = text(entry, "confidence", false);
            nation.notes = text(entry, "notes", false);
            nation.sources = strings(entry, "sources");
            nation.cultures = strings(entry, "cultures");
            nation.religions = strings(entry, "religions");
            nation.languages = strings(entry, "languages");
            nation.name_variants = strings(entry, "name_variants");
            nation.capital_note = text(entry, "capital_note", false);
            nation.start_date = text(entry, "start_date", false);
            nation.end_date = text(entry, "end_date", false);
            if (entry.contains("head") && entry["head"].is_object()) {
                const json& h = entry["head"];
                RulerInfo& r = nation.head;
                r.name = text(h, "name", true);
                r.title = text(h, "title", false);
                r.reign_start = text(h, "reign_start", false);
                r.reign_end = text(h, "reign_end", false);
                r.status = text(h, "status", false);
                r.confidence = text(h, "confidence", false);
                r.notes = text(h, "notes", false);
                r.sources = strings(h, "sources");
                r.wikidata = text(h, "wikidata", false);
                r.short_name = text(h, "short_name", false);
                r.full_name = text(h, "full_name", false);
                r.sex = text(h, "sex", false) == "f" ? 'f' : 'm';
                r.birth = text(h, "birth", false);
                r.birth_calendar = text(h, "birth_calendar", false);
                r.death = text(h, "death", false);
                r.death_calendar = text(h, "death_calendar", false);
                r.religion = text(h, "religion", false);
                r.religion_source = text(h, "religion_source", false);
                r.culture = text(h, "culture", false);
                r.culture_source = text(h, "culture_source", false);
                r.de_facto = h.value("de_facto", false);
                r.association = text(h, "association", false);
                r.association_detail = text(h, "association_detail", false);
                if (h.contains("heir") && h["heir"].is_object()) {
                    r.heir_name = text(h["heir"], "name", true);
                    r.heir_title = text(h["heir"], "title", false);
                    r.heir_relation = text(h["heir"], "relation", false);
                    r.heir_sources = strings(h["heir"], "sources");
                }
            }
            if (entry.contains("governance") && entry["governance"].is_object()) {
                const json& g = entry["governance"];
                nation.government_kind = text(g, "kind", true);
                nation.government_office = text(g, "office", false);
                nation.government_note = text(g, "note", false);
            }
            campaign.nations.push_back(std::move(nation));
        } catch (const std::exception& e) {
            log.error("campaign.nation", where + ": nation " + entry.value("tag", "?") + ": " + e.what());
        }
    }
    for (const auto& [id, entry] : root["provinces"].items()) {
        try {
            if (!entry.is_object()) throw std::runtime_error("must be an object");
            ProvinceState state;
            state.owner = text(entry, "owner", false);
            state.culture = text(entry, "culture", false);
            state.religion = text(entry, "religion", false);
            state.population = integer<std::int64_t>(entry, "population");
            state.base_tax = integer<int>(entry, "base_tax");
            state.base_production = integer<int>(entry, "base_production");
            state.base_manpower = integer<int>(entry, "base_manpower");
            state.controller = text(entry, "controller", false);
            state.local_authority = text(entry, "local_authority", false);
            state.claims = strings(entry, "claims");
            state.attribution = text(entry, "attribution", false);
            state.confidence = text(entry, "confidence", false);
            state.peoples = strings(entry, "peoples");
            state.rule = text(entry, "rule", false);
            state.gap = text(entry, "gap", false);
            state.notes = text(entry, "notes", false);
            state.sources = strings(entry, "sources");
            campaign.provinces.emplace(id, std::move(state));
        } catch (const std::exception& e) {
            log.error("campaign.province", where + ": province " + id + ": " + e.what());
        }
    }
    if (root.contains("relations") && root["relations"].is_array()) {
        for (const json& entry : root["relations"]) {
            try {
                Relation r;
                r.type = text(entry, "type", true);
                r.a = text(entry, "a", true);
                r.b = text(entry, "b", true);
                r.since = text(entry, "since", false);
                r.status = text(entry, "status", false);
                r.confidence = text(entry, "confidence", false);
                r.notes = text(entry, "notes", false);
                campaign.relations.push_back(std::move(r));
            } catch (const std::exception& e) {
                log.error("campaign.relation", where + ": relation: " + e.what());
            }
        }
    }
    return campaign;
}

std::optional<Campaign> load_campaign(const std::filesystem::path& path, geo::IssueLog& log) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        log.error("campaign.missing", path.generic_string() + ": cannot open file");
        return std::nullopt;
    }
    std::ostringstream buffer;
    buffer << file.rdbuf();
    return parse_campaign(buffer.str(), path.filename().generic_string(), log);
}

void validate_campaign(const Campaign& campaign, const WorldMap& map, geo::IssueLog& log) {
    std::set<std::string> tags;
    for (const Nation& n : campaign.nations) {
        if (!is_valid_tag(n.tag)) log.error("campaign.bad_tag", campaign.id + ": tag '" + n.tag + "' must be 3 uppercase letters");
        if (!tags.insert(n.tag).second) log.error("campaign.duplicate_tag", campaign.id + ": duplicate tag '" + n.tag + "'");
    }
    for (const Relation& r : campaign.relations) {
        for (const std::string* side : {&r.a, &r.b}) {
            if (campaign.nation(*side) == nullptr) {
                log.error("campaign.unknown_nation", campaign.id + ": relation " + r.type + " refers to unknown nation '" + *side + "'");
            }
        }
    }
    for (const Nation& n : campaign.nations) {
        if (!n.overlord.empty() && campaign.nation(n.overlord) == nullptr) {
            log.error("campaign.unknown_overlord", campaign.id + ": " + n.tag + " has unknown overlord '" + n.overlord + "'");
        }
        if (!n.capital.empty() && map.province(n.capital) == nullptr) {
            log.error("campaign.unknown_capital", campaign.id + ": " + n.tag + " capital '" + n.capital + "' is not a province");
        }
        if (n.status == "verified") {
            // Verification is recorded in the historical dataset by a person; a
            // campaign file cannot claim it on its own.
            log.warn("campaign.verified_nation", campaign.id + ": " + n.tag + " is marked verified in the campaign file");
        }
    }
    for (const auto& [id, state] : campaign.provinces) {
        if (map.province(id) == nullptr) {
            log.error("campaign.unknown_province", campaign.id + ": province '" + id + "' is not defined in the world map");
        }
        if (!state.owner.empty() && campaign.nation(state.owner) == nullptr) {
            log.error("campaign.unknown_owner", campaign.id + "/" + id + ": unknown owner '" + state.owner + "'");
        }
        std::vector<std::string> others{state.controller, state.local_authority};
        others.insert(others.end(), state.claims.begin(), state.claims.end());
        for (const std::string& tag : others) {
            if (!tag.empty() && campaign.nation(tag) == nullptr) {
                log.error("campaign.unknown_nation", campaign.id + "/" + id + ": unknown nation '" + tag + "'");
            }
        }
        static const std::set<std::string> kAttribution{"",        "attributed", "uncertain", "no_polity_identified",
                                                        "tributary_peoples", "contested_frontier", "fragmented",
                                                        "uninhabited", "unresolved"};
        if (!kAttribution.contains(state.attribution)) {
            log.error("campaign.bad_attribution", campaign.id + "/" + id + ": unknown attribution '" + state.attribution + "'");
        }
        if (state.attribution == "attributed" && state.owner.empty()) {
            log.error("campaign.attributed_without_owner", campaign.id + "/" + id + ": attributed but no owner");
        }
        for (const std::optional<int>& value : {state.base_tax, state.base_production, state.base_manpower}) {
            if (value && (*value < 0 || *value > 100)) {
                log.error("campaign.development_range", campaign.id + "/" + id + ": development value outside 0..100");
            }
        }
        if (state.population && *state.population < 0) {
            log.error("campaign.population_range", campaign.id + "/" + id + ": negative population");
        }
    }
}

}  // namespace aeternum::world
