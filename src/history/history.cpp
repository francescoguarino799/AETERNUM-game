#include "history/history.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <fstream>
#include <nlohmann/json.hpp>
#include <sstream>

namespace aeternum::history {

namespace {

using nlohmann::json;

template <typename E, std::size_t N>
struct Names {
    std::array<std::pair<E, std::string_view>, N> items;
    [[nodiscard]] std::string_view name(E v) const {
        for (const auto& [e, s] : items) {
            if (e == v) return s;
        }
        return "?";
    }
    [[nodiscard]] std::optional<E> parse(std::string_view s) const {
        for (const auto& [e, n] : items) {
            if (n == s) return e;
        }
        return std::nullopt;
    }
};

constexpr Names<Status, 6> kStatus{{{{Status::Draft, "draft"},
                                     {Status::InReview, "in_review"},
                                     {Status::Verified, "verified"},
                                     {Status::NeedsRevision, "needs_revision"},
                                     {Status::Disputed, "disputed"},
                                     {Status::Unknown, "unknown"}}}};

constexpr Names<OwnerStatus, 8> kOwnerStatus{{{{OwnerStatus::Attributed, "attributed"},
                                               {OwnerStatus::Uncertain, "uncertain"},
                                               {OwnerStatus::NoPolityIdentified, "no_polity_identified"},
                                               {OwnerStatus::TributaryPeoples, "tributary_peoples"},
                                               {OwnerStatus::ContestedFrontier, "contested_frontier"},
                                               {OwnerStatus::Fragmented, "fragmented"},
                                               {OwnerStatus::Uninhabited, "uninhabited"},
                                               {OwnerStatus::Unresolved, "unresolved"}}}};

constexpr Names<RelationType, 14> kRelation{{{{RelationType::PersonalUnion, "personal_union"},
                                              {RelationType::Dynastic, "dynastic"},
                                              {RelationType::War, "war"},
                                              {RelationType::CivilWar, "civil_war"},
                                              {RelationType::Alliance, "alliance"},
                                              {RelationType::Tributary, "tributary"},
                                              {RelationType::Vassal, "vassal"},
                                              {RelationType::Appanage, "appanage"},
                                              {RelationType::NominalSuzerainty, "nominal_suzerainty"},
                                              {RelationType::ConfederationMember, "confederation_member"},
                                              {RelationType::ImperialEstate, "imperial_estate"},
                                              {RelationType::Rivalry, "rivalry"},
                                              {RelationType::RitualWar, "ritual_war"},
                                              {RelationType::Dominance, "dominance"}}}};

std::string text(const json& o, const char* key) {
    if (!o.is_object() || !o.contains(key) || o[key].is_null()) return {};
    if (!o[key].is_string()) throw std::runtime_error(std::string("'") + key + "' must be a string");
    return o[key].get<std::string>();
}

std::string required(const json& o, const char* key) {
    std::string v = text(o, key);
    if (v.empty()) throw std::runtime_error(std::string("missing '") + key + "'");
    return v;
}

std::vector<std::string> strings(const json& o, const char* key) {
    std::vector<std::string> out;
    if (!o.is_object() || !o.contains(key) || o[key].is_null()) return out;
    if (!o[key].is_array()) throw std::runtime_error(std::string("'") + key + "' must be an array");
    for (const json& v : o[key]) {
        if (!v.is_string()) throw std::runtime_error(std::string("'") + key + "' must contain strings");
        out.push_back(v.get<std::string>());
    }
    return out;
}

std::vector<Citation> citations(const json& o) {
    std::vector<Citation> out;
    if (!o.contains("sources") || o["sources"].is_null()) return out;
    if (!o["sources"].is_array()) throw std::runtime_error("'sources' must be an array");
    for (const json& s : o["sources"]) {
        Citation c;
        c.source = required(s, "source");
        c.citation = text(s, "citation");
        c.locator = text(s, "locator");
        c.accessed_at = text(s, "accessed_at");
        out.push_back(std::move(c));
    }
    return out;
}

Status status(const json& o, Status fallback = Status::Draft) {
    const std::string s = text(o, "status");
    if (s.empty()) return fallback;
    const auto v = parse_status(s);
    if (!v) throw std::runtime_error("unknown status '" + s + "'");
    return *v;
}

Confidence confidence(const json& o, const char* key = "confidence") {
    const std::string s = text(o, key);
    if (s.empty()) return Confidence::Low;
    const auto v = sources::parse_confidence(s);
    if (!v) throw std::runtime_error("unknown confidence '" + s + "'");
    return *v;
}

const json& list(const json& root, const char* key) {
    if (!root.contains(key) || !root[key].is_array()) throw std::runtime_error(std::string("missing '") + key + "' array");
    return root[key];
}

template <typename F>
void each(const json& items, const std::string& where, const char* what, geo::IssueLog& log, F&& f) {
    for (const json& item : items) {
        try {
            f(item);
        } catch (const std::exception& e) {
            const std::string id = item.is_object() && item.contains("id") && item["id"].is_string()
                                       ? item["id"].get<std::string>() : std::string("?");
            log.error("history.structure", where + ": " + what + " '" + id + "': " + e.what());
        }
    }
}

std::string read_file(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream buffer;
    buffer << in.rdbuf();
    return buffer.str();
}

}  // namespace

std::string_view to_string(Status v) { return kStatus.name(v); }
std::string_view to_string(OwnerStatus v) { return kOwnerStatus.name(v); }
std::string_view to_string(RelationType v) { return kRelation.name(v); }
std::optional<Status> parse_status(std::string_view s) { return kStatus.parse(s); }
std::optional<OwnerStatus> parse_owner_status(std::string_view s) { return kOwnerStatus.parse(s); }
std::optional<RelationType> parse_relation_type(std::string_view s) { return kRelation.parse(s); }

std::string_view label_it(OwnerStatus v) {
    switch (v) {
        case OwnerStatus::Attributed: return "attribuita";
        case OwnerStatus::Uncertain: return "attribuzione incerta";
        case OwnerStatus::NoPolityIdentified: return "nessuna entità politica identificata";
        case OwnerStatus::TributaryPeoples: return "popoli tributari";
        case OwnerStatus::ContestedFrontier: return "frontiera contesa";
        case OwnerStatus::Fragmented: return "frammentata";
        case OwnerStatus::Uninhabited: return "disabitata";
        case OwnerStatus::Unresolved: return "non risolta";
    }
    return "?";
}

const Entity* Dataset::entity(std::string_view id) const {
    for (const Entity& e : entities) {
        if (e.id == id) return &e;
    }
    return nullptr;
}
const Ruler* Dataset::ruler(std::string_view id) const {
    for (const Ruler& r : rulers) {
        if (r.id == id) return &r;
    }
    return nullptr;
}
const People* Dataset::people(std::string_view id) const {
    for (const People& p : peoples) {
        if (p.id == id) return &p;
    }
    return nullptr;
}

std::optional<PartialDate> parse_partial_date(std::string_view s) {
    // Split on '-' into one to three numeric parts: year (1-4 digits), month and day (1-2 digits).
    std::vector<std::string_view> pieces;
    for (std::size_t pos = 0;;) {
        const std::size_t dash = s.find('-', pos);
        pieces.push_back(s.substr(pos, dash == std::string_view::npos ? std::string_view::npos : dash - pos));
        if (dash == std::string_view::npos) break;
        pos = dash + 1;
    }
    if (pieces.size() > 3) return std::nullopt;
    PartialDate d;
    int* parts[3] = {&d.year, &d.month, &d.day};
    for (std::size_t i = 0; i < pieces.size(); ++i) {
        const std::string_view piece = pieces[i];
        if (piece.empty() || piece.size() > (i == 0 ? 4u : 2u)) return std::nullopt;
        int value = 0;
        const auto [ptr, ec] = std::from_chars(piece.data(), piece.data() + piece.size(), value);
        if (ec != std::errc() || ptr != piece.data() + piece.size()) return std::nullopt;
        *parts[i] = value;
    }
    if (d.year <= 0) return std::nullopt;
    if (pieces.size() >= 2 && (d.month < 1 || d.month > 12)) return std::nullopt;
    if (pieces.size() == 3 && (d.day < 1 || d.day > 31)) return std::nullopt;
    return d;
}

namespace {

// Earliest and latest full day a partial date can stand for, as YYYYMMDD.
int first_day(const PartialDate& p) { return p.year * 10000 + (p.month ? p.month : 1) * 100 + (p.day ? p.day : 1); }
int last_day(const PartialDate& p) { return p.year * 10000 + (p.month ? p.month : 12) * 100 + (p.day ? p.day : 31); }

}  // namespace

bool active_on(std::string_view start, std::string_view end, std::string_view day) {
    const auto d = parse_partial_date(day);
    if (!d || d->day == 0) return false;
    const int target = first_day(*d);
    if (!start.empty()) {
        // Conservative: a start known only as "1444" or "1444-03" may fall after
        // the day, so the entity is not yet there unless the whole period precedes it.
        const auto s = parse_partial_date(start);
        if (!s || last_day(*s) > target) {
            if (!s) return false;
            if (first_day(*s) > target || s->day == 0) return false;
        }
    }
    if (!end.empty()) {
        // An end known only as "1444" still counts as existing at the start of 1444.
        const auto e = parse_partial_date(end);
        if (!e || last_day(*e) < target) return false;
    }
    return true;
}

void parse_into(Dataset& ds, std::string_view kind, std::string_view source, std::string_view context, geo::IssueLog& log) {
    const std::string where(context);
    json root;
    try {
        root = json::parse(source.begin(), source.end());
    } catch (const json::parse_error& e) {
        log.error("history.syntax", where + ": invalid JSON (" + e.what() + ")");
        return;
    }
    try {
        if (kind != "citations" && kind != "overrides") {
            const std::string date = text(root, "start_date");
            if (!date.empty()) {
                if (!ds.start_date.empty() && ds.start_date != date) {
                    log.error("history.start_date", where + ": start_date " + date + " differs from " + ds.start_date);
                }
                ds.start_date = date;
            }
        }
        if (kind == "entities") {
            each(list(root, "entities"), where, "entity", log, [&](const json& o) {
                Entity e;
                e.id = required(o, "id");
                e.tag = text(o, "tag");
                e.name = required(o, "name");
                e.name_variants = strings(o, "name_variants");
                e.start_date = text(o, "start_date");
                e.end_date = text(o, "end_date");
                e.entity_type = required(o, "entity_type");
                e.government_form = text(o, "government_form");
                e.macroregion = required(o, "macroregion");
                e.subregion = required(o, "subregion");
                if (o.contains("capital") && o["capital"].is_object()) {
                    e.capital = Capital{required(o["capital"], "province_id"), text(o["capital"], "name"),
                                        text(o["capital"], "note")};
                }
                e.ruler_id = text(o, "ruler_id");
                e.culture_ids = strings(o, "culture_ids");
                e.religion_ids = strings(o, "religion_ids");
                e.language_ids = strings(o, "language_ids");
                e.overlord_id = text(o, "overlord_id");
                e.status = status(o);
                e.confidence = confidence(o);
                e.sources = citations(o);
                e.notes = text(o, "notes");
                e.existence_note = text(o, "existence_note");
                if (o.contains("governance") && o["governance"].is_object()) {
                    const json& g = o["governance"];
                    e.governance_kind = required(g, "kind");
                    e.governance_office = text(g, "office");
                    e.governance_note = text(g, "note");
                }
                ds.entities.push_back(std::move(e));
            });
        } else if (kind == "rulers") {
            each(list(root, "rulers"), where, "ruler", log, [&](const json& o) {
                Ruler r;
                r.id = required(o, "id");
                r.name = required(o, "name");
                r.entity_id = required(o, "entity_id");
                r.title = text(o, "title");
                r.reign_start = text(o, "reign_start");
                r.reign_end = text(o, "reign_end");
                if (o.contains("heir") && o["heir"].is_object()) {
                    const json& h = o["heir"];
                    r.heir = Heir{required(h, "name"), text(h, "title"), text(h, "relation"), citations(h)};
                }
                r.status = status(o);
                r.confidence = confidence(o);
                r.sources = citations(o);
                r.notes = text(o, "notes");
                r.wikidata = text(o, "wikidata");
                r.wikidata_rev = o.value("wikidata_rev", 0LL);
                r.short_name = text(o, "short_name");
                r.full_name = text(o, "full_name");
                r.sex = text(o, "sex") == "f" ? 'f' : 'm';
                r.birth = text(o, "birth");
                r.birth_calendar = text(o, "birth_calendar");
                r.death = text(o, "death");
                r.death_calendar = text(o, "death_calendar");
                r.religion = text(o, "religion");
                r.religion_source = text(o, "religion_source");
                r.culture = text(o, "culture");
                r.culture_source = text(o, "culture_source");
                r.de_facto = o.value("de_facto", false);
                if (o.contains("association") && o["association"].is_object()) {
                    r.association = text(o["association"], "status");
                    r.association_detail = text(o["association"], "detail");
                }
                r.checks = strings(o, "checks");
                ds.rulers.push_back(std::move(r));
            });
        } else if (kind == "relations") {
            each(list(root, "relations"), where, "relation", log, [&](const json& o) {
                Relation r;
                r.id = required(o, "id");
                const std::string type = required(o, "type");
                const auto t = parse_relation_type(type);
                if (!t) throw std::runtime_error("unknown relation type '" + type + "'");
                r.type = *t;
                r.a = required(o, "a");
                r.b = required(o, "b");
                r.since = text(o, "since");
                r.until = text(o, "until");
                r.status = status(o);
                r.confidence = confidence(o);
                r.sources = citations(o);
                r.notes = text(o, "notes");
                ds.relations.push_back(std::move(r));
            });
        } else if (kind == "territory") {
            each(list(root, "rules"), where, "rule", log, [&](const json& o) {
                TerritoryRule r;
                r.id = required(o, "id");
                if (o.contains("match") && o["match"].is_object()) r.region = required(o["match"], "region");
                r.provinces = strings(o, "provinces");
                if (r.region.empty() == r.provinces.empty()) throw std::runtime_error("needs either match.region or provinces");
                r.owner = text(o, "owner");
                const std::string os = required(o, "owner_status");
                const auto parsed = parse_owner_status(os);
                if (!parsed) throw std::runtime_error("unknown owner_status '" + os + "'");
                r.owner_status = *parsed;
                r.controller = text(o, "controller");
                r.local_authority = text(o, "local_authority");
                r.claims = strings(o, "claims");
                r.peoples = strings(o, "peoples");
                r.gap = text(o, "gap");
                r.confidence = confidence(o);
                r.status = status(o);
                r.basis = text(o, "basis");
                r.sources = citations(o);
                r.notes = text(o, "notes");
                ds.rules.push_back(std::move(r));
            });
        } else if (kind == "peoples") {
            each(list(root, "peoples"), where, "people", log, [&](const json& o) {
                People p;
                p.id = required(o, "id");
                p.name = required(o, "name");
                p.macroregion = required(o, "macroregion");
                p.subregion = required(o, "subregion");
                p.status = status(o);
                p.confidence = confidence(o);
                p.sources = citations(o);
                p.notes = text(o, "notes");
                ds.peoples.push_back(std::move(p));
            });
        } else if (kind == "cultures" || kind == "religions" || kind == "languages") {
            auto& target = kind == "cultures" ? ds.cultures : kind == "religions" ? ds.religions : ds.languages;
            each(list(root, std::string(kind).c_str()), where, "entry", log, [&](const json& o) {
                target.push_back(CatalogEntry{required(o, "id"), required(o, "name"), citations(o), text(o, "notes")});
            });
        } else if (kind == "regions") {
            ds.coverage = text(root, "coverage");
            if (!ds.coverage.empty() && ds.coverage != "regional") log.error("history.coverage", where + ": coverage '" + ds.coverage + "' is not 'regional'");
            each(list(root, "macroregions"), where, "macroregion", log, [&](const json& o) {
                MacroRegion m{required(o, "id"), required(o, "name"), {}};
                for (const json& s : o.value("subregions", json::array())) {
                    SubRegion sub;
                    sub.id = required(s, "id");
                    sub.name = required(s, "name");
                    sub.countries = strings(s, "countries");
                    sub.provinces = strings(s, "provinces");
                    sub.province_sets = strings(s, "province_sets");
                    sub.inventory = text(s, "inventory");
                    sub.notes = text(s, "notes");
                    sub.review_sources = strings(s, "review_sources");
                    m.subregions.push_back(std::move(sub));
                }
                ds.regions.push_back(std::move(m));
            });
        } else if (kind == "gaps") {
            each(list(root, "gaps"), where, "gap", log, [&](const json& o) {
                ds.gaps.push_back(Gap{required(o, "id"), required(o, "macroregion"), text(o, "subregion"),
                                      required(o, "description"), text(o, "status"), strings(o, "review_sources")});
            });
        } else if (kind == "overrides") {
            // keep the objects alive while iterating: items() does not own them
            const json province_list = root.value("provinces", json::object());
            const json entity_list = root.value("entities", json::object());
            for (const auto& [id, o] : province_list.items()) {
                try {
                    ProvinceOverride p;
                    p.province_id = id;
                    if (o.contains("owner")) p.owner = o["owner"].is_null() ? std::string() : text(o, "owner");
                    if (o.contains("controller")) p.controller = text(o, "controller");
                    if (o.contains("local_authority")) p.local_authority = text(o, "local_authority");
                    if (o.contains("owner_status")) {
                        const auto s = parse_owner_status(text(o, "owner_status"));
                        if (!s) throw std::runtime_error("unknown owner_status");
                        p.owner_status = *s;
                    }
                    if (o.contains("claims")) p.claims = strings(o, "claims");
                    if (o.contains("confidence")) p.confidence = confidence(o);
                    p.by = required(o, "by");
                    p.at = required(o, "at");
                    p.reason = required(o, "reason");
                    p.sources = citations(o);
                    ds.province_overrides.push_back(std::move(p));
                } catch (const std::exception& e) {
                    log.error("history.structure", where + ": override of province '" + id + "': " + e.what());
                }
            }
            for (const auto& [id, o] : entity_list.items()) {
                try {
                    EntityOverride e;
                    e.entity_id = id;
                    if (o.contains("color")) e.color = text(o, "color");
                    e.by = required(o, "by");
                    e.at = required(o, "at");
                    e.reason = required(o, "reason");
                    ds.entity_overrides.push_back(std::move(e));
                } catch (const std::exception& e) {
                    log.error("history.structure", where + ": override of entity '" + id + "': " + e.what());
                }
            }
        } else if (kind == "citations") {
            ds.checked_at = text(root, "checked_at");
            const json articles = root.value("articles", json::object());
            for (const auto& [title, a] : articles.items()) {
                CheckedArticle c;
                c.title = title;
                c.resolved_title = text(a, "resolved_title");
                c.url = text(a, "url");
                c.pageid = a.value("pageid", 0LL);
                c.lastrevid = a.value("lastrevid", 0LL);
                ds.checked.emplace(title, std::move(c));
            }
        } else {
            log.error("history.structure", where + ": unknown file kind '" + std::string(kind) + "'");
        }
    } catch (const std::exception& e) {
        log.error("history.structure", where + ": " + e.what());
    }
}

std::optional<Dataset> load_dataset(const std::filesystem::path& dir, geo::IssueLog& log) {
    Dataset ds;
    const std::size_t errors = log.error_count();
    static constexpr std::array<std::pair<const char*, bool>, 12> kFiles{{{"entities", true},
                                                                         {"rulers", true},
                                                                         {"relations", true},
                                                                         {"territory", true},
                                                                         {"peoples", true},
                                                                         {"cultures", true},
                                                                         {"religions", true},
                                                                         {"languages", true},
                                                                         {"regions", true},
                                                                         {"gaps", true},
                                                                         {"overrides", false},
                                                                         {"citations", false}}};
    for (const auto& [kind, needed] : kFiles) {
        const auto path = dir / (std::string(kind) + ".json");
        if (!std::filesystem::exists(path)) {
            if (needed) log.error("history.missing_file", path.generic_string() + ": missing");
            continue;
        }
        parse_into(ds, kind, read_file(path), path.filename().generic_string(), log);
    }
    if (log.error_count() != errors) return std::nullopt;
    return ds;
}

std::vector<ProvinceInfo> load_world_provinces(const std::filesystem::path& root, geo::IssueLog& log) {
    std::vector<ProvinceInfo> out;
    std::vector<std::filesystem::path> sets;
    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator(root / "data/world/provinces", ec)) {
        if (entry.is_directory() && std::filesystem::exists(entry.path() / "provinces.geojson")) sets.push_back(entry.path());
    }
    std::sort(sets.begin(), sets.end());
    // Geometries are large and not needed here: drop them while parsing.
    const json::parser_callback_t skip_geometry = [](int /*depth*/, json::parse_event_t event, json& parsed) {
        return !(event == json::parse_event_t::key && parsed == "geometry");
    };
    for (const auto& dir : sets) {
        const auto path = dir / "provinces.geojson";
        json root_json;
        try {
            const std::string text = read_file(path);
            root_json = json::parse(text, skip_geometry);
        } catch (const json::parse_error& e) {
            log.error("history.provinces", path.generic_string() + ": invalid JSON (" + e.what() + ")");
            continue;
        }
        for (const json& f : root_json.value("features", json::array())) {
            const json& p = f.value("properties", json::object());
            if (p.value("kind", "land") != "land") continue;
            out.push_back({p.value("id", ""), p.value("name", ""), p.value("region_id", ""), dir.filename().string()});
        }
    }
    return out;
}

std::array<std::uint8_t, 3> entity_color(std::string_view tag) {
    // FNV-1a hash -> hue; saturation and lightness stay in a narrow, muted band
    // so neighbouring polities differ without turning the map into confetti.
    std::uint32_t h = 2166136261u;
    for (const char c : tag) h = (h ^ static_cast<std::uint8_t>(c)) * 16777619u;
    const double hue = static_cast<double>(h % 360u);
    const double sat = 0.16 + static_cast<double>((h >> 9) % 14u) / 100.0;   // 0.16..0.29
    const double light = 0.52 + static_cast<double>((h >> 17) % 15u) / 100.0;  // 0.52..0.66
    const double c = (1.0 - std::abs(2.0 * light - 1.0)) * sat;
    const double hp = hue / 60.0;
    const double x = c * (1.0 - std::abs(std::fmod(hp, 2.0) - 1.0));
    double r = 0, g = 0, b = 0;
    if (hp < 1) { r = c; g = x; }
    else if (hp < 2) { r = x; g = c; }
    else if (hp < 3) { g = c; b = x; }
    else if (hp < 4) { g = x; b = c; }
    else if (hp < 5) { r = x; b = c; }
    else { r = c; b = x; }
    const double m = light - c / 2.0;
    auto byte = [&](double v) { return static_cast<std::uint8_t>(std::lround(std::clamp(v + m, 0.0, 1.0) * 255.0)); };
    return {byte(r), byte(g), byte(b)};
}

}  // namespace aeternum::history
