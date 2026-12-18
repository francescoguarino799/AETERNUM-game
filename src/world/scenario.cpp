#include "world/scenario.hpp"

#include <algorithm>
#include <fstream>
#include <nlohmann/json.hpp>
#include <set>
#include <sstream>
#include <tuple>
#include <utility>

#include "provinces/sha256.hpp"
#include "sources/parse.hpp"
#include "world/ids.hpp"
#include "world/world_map.hpp"

namespace aeternum::world {

namespace {

using nlohmann::json;

// A date as the data write it: "1444-01-01", "1444-03", "1444", "967". [lo, hi] is the period it covers.
struct Period {
    std::tuple<int, int, int> lo, hi;
};

bool leap(int y) { return (y % 4 == 0 && y % 100 != 0) || y % 400 == 0; }
int month_days(int y, int m) {
    static constexpr int kDays[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    return m == 2 && leap(y) ? 29 : kDays[m - 1];
}

std::optional<int> digits(std::string_view s) {
    if (s.empty() || s.size() > 4) return std::nullopt;
    int v = 0;
    for (const char c : s) {
        if (c < '0' || c > '9') return std::nullopt;
        v = v * 10 + (c - '0');
    }
    return v;
}

std::optional<Period> parse_period(std::string_view s) {
    const std::size_t a = s.find('-');
    const auto y = digits(s.substr(0, a));
    if (!y) return std::nullopt;
    if (a == std::string_view::npos) return Period{{*y, 1, 1}, {*y, 12, 31}};
    const std::string_view rest = s.substr(a + 1);
    const std::size_t b = rest.find('-');
    const auto m = digits(rest.substr(0, b));
    if (!m || rest.substr(0, b).size() != 2 || *m < 1 || *m > 12) return std::nullopt;
    if (b == std::string_view::npos) return Period{{*y, *m, 1}, {*y, *m, month_days(*y, *m)}};
    const auto d = digits(rest.substr(b + 1));
    if (!d || rest.substr(b + 1).size() != 2 || *d < 1 || *d > month_days(*y, *m)) return std::nullopt;
    return Period{{*y, *m, *d}, {*y, *m, *d}};
}

// A whole date, YYYY-MM-DD: the start of a scenario has a day.
std::optional<std::tuple<int, int, int>> parse_day(std::string_view s) {
    if (s.size() != 10 || s[4] != '-' || s[7] != '-') return std::nullopt;
    const auto p = parse_period(s);
    if (!p || p->lo != p->hi || std::get<0>(p->lo) < 1) return std::nullopt;
    return p->lo;
}

// Repository-relative, forward slashes, nothing that leaves the repository.
bool safe_relative(const std::string& file) {
    if (file.empty() || file.front() == '/' || file.find('\\') != std::string::npos || file.find(':') != std::string::npos) return false;
    for (const auto& part : std::filesystem::path(file)) {
        if (part == ".." || part == ".") return false;
    }
    return true;
}

std::optional<std::string> read_file(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return std::nullopt;
    std::ostringstream text;
    text << in.rdbuf();
    return text.str();
}

DataOrigin origin_of(sources::ClaimKind k) {
    switch (k) {
        case sources::ClaimKind::Attested: return DataOrigin::Documented;
        case sources::ClaimKind::Interpretation: return DataOrigin::Reconstruction;
        case sources::ClaimKind::Estimate: return DataOrigin::Approximation;
        case sources::ClaimKind::DesignChoice: return DataOrigin::Original;
        case sources::ClaimKind::Unknown: return DataOrigin::Unknown;
    }
    return DataOrigin::Unknown;
}

void copy_issues(const geo::IssueLog& log, ScenarioReport& report) {
    for (const geo::Issue& i : log.items()) {
        if (i.severity == geo::Severity::Error) report.error(i.code, i.message);
        else report.warn(i.code, i.message);
    }
}

// The relations of the historical dataset (docs/history.md). A civil war is the only one a state has with itself.
const std::set<std::string, std::less<>>& relation_types() {
    static const std::set<std::string, std::less<>> types{"personal_union", "dynastic", "war", "alliance", "tributary", "vassal", "appanage",
                                                          "nominal_suzerainty", "civil_war", "confederation_member", "imperial_estate",
                                                          "rivalry", "dominance", "ritual_war"};
    return types;
}
bool symmetric(std::string_view type) { return type == "war" || type == "alliance" || type == "rivalry" || type == "ritual_war" || type == "dynastic"; }

std::string list_some(const std::vector<std::string>& items, std::size_t max = 5) {
    std::string out;
    for (std::size_t i = 0; i < items.size() && i < max; ++i) out += (i ? ", " : "") + items[i];
    if (items.size() > max) out += " e altri " + std::to_string(items.size() - max);
    return out;
}

constexpr std::int64_t kMaxTreasury = 1'000'000'000'000;  // engine units; far above any state of the world (a typo, not a fortune)
constexpr int kMaxRegiments = 1000;

}  // namespace

std::size_t ScenarioReport::count(ScenarioSeverity s) const {
    return static_cast<std::size_t>(std::count_if(findings.begin(), findings.end(), [&](const ScenarioFinding& f) { return f.severity == s; }));
}
std::size_t ScenarioReport::count(std::string_view code) const {
    return static_cast<std::size_t>(std::count_if(findings.begin(), findings.end(), [&](const ScenarioFinding& f) { return f.code == code; }));
}
const ScenarioFinding* ScenarioReport::first_error() const {
    for (const ScenarioFinding& f : findings)
        if (f.severity == ScenarioSeverity::Error) return &f;
    return nullptr;
}

const ScenarioModule* ScenarioManifest::module(std::string_view role) const {
    for (const ScenarioModule& m : modules)
        if (m.role == role) return &m;
    return nullptr;
}

std::string_view origin_label(DataOrigin o) {
    switch (o) {
        case DataOrigin::Documented: return "documentato";
        case DataOrigin::Reconstruction: return "ricostruzione storica";
        case DataOrigin::Approximation: return "approssimazione dichiarata";
        case DataOrigin::Original: return "dato originale AETERNUM";
        case DataOrigin::Unknown: return "sconosciuto";
    }
    return "sconosciuto";
}

std::optional<DataOrigin> ScenarioProvenance::of(std::string_view subject, std::string_view field) const {
    const auto it = fields.find(std::string(subject) + "/" + std::string(field));
    if (it == fields.end()) return defaults;
    return it->second;
}

std::optional<ScenarioManifest> parse_scenario_manifest(std::string_view text, std::string_view context, ScenarioReport& report) {
    const std::string where(context);
    json root;
    try {
        root = json::parse(text.begin(), text.end());
    } catch (const json::parse_error& e) {
        report.error("scenario.syntax", where + ": JSON non valido (" + e.what() + ")");
        return std::nullopt;
    }
    if (!root.is_object()) {
        report.error("scenario.syntax", where + ": il manifesto deve essere un oggetto");
        return std::nullopt;
    }
    ScenarioManifest m;
    // The schema first: a manifest of another schema is not read any further, so nothing is read with the wrong rules.
    if (!root.contains("schema") || !root["schema"].is_number_integer()) {
        report.error("scenario.schema_missing", where + ": manca 'schema' (intero)");
        return std::nullopt;
    }
    m.schema = root["schema"].get<int>();
    if (m.schema != kScenarioSchema) {
        report.error("scenario.schema_unsupported",
                     where + ": schema " + std::to_string(m.schema) + " non supportato (questo motore legge lo schema " + std::to_string(kScenarioSchema) + ")");
        return std::nullopt;
    }
    const auto str = [&](const char* key, bool required, std::string& out) {
        if (!root.contains(key) || root[key].is_null()) {
            if (required) report.error(std::string("scenario.") + (std::string_view(key) == "id" ? "id_missing" : "field_missing"), where + ": manca '" + key + "'");
            return;
        }
        if (!root[key].is_string()) {
            report.error("scenario.field_type", where + ": '" + key + "' deve essere una stringa");
            return;
        }
        out = root[key].get<std::string>();
    };
    const auto strs = [&](const char* key, std::vector<std::string>& out) {
        if (!root.contains(key)) return;
        if (!root[key].is_array()) {
            report.error("scenario.field_type", where + ": '" + key + "' deve essere un elenco di stringhe");
            return;
        }
        for (const json& v : root[key]) {
            if (v.is_string()) out.push_back(v.get<std::string>());
            else report.error("scenario.field_type", where + ": '" + key + "' deve essere un elenco di stringhe");
        }
    };
    str("id", true, m.id);
    if (!m.id.empty() && !is_valid_key(m.id)) report.error("scenario.id_invalid", where + ": id '" + m.id + "' non valido (minuscole, cifre e _)");
    str("name", true, m.name);
    str("description", false, m.description);
    str("start_date", true, m.start_date);
    if (root.contains("start_date") && root["start_date"].is_string() && !parse_day(m.start_date))
        report.error("scenario.date_invalid", where + ": data iniziale '" + m.start_date + "' non valida (AAAA-MM-GG)");
    if (!root.contains("data_version") || !root["data_version"].is_number_integer() || root["data_version"].get<std::int64_t>() < 1 ||
        root["data_version"].get<std::int64_t>() > 1'000'000)
        report.error("scenario.data_version", where + ": 'data_version' deve essere un intero positivo");
    else
        m.data_version = root["data_version"].get<int>();
    str("period", false, m.period);
    str("status", true, m.status);
    if (!m.status.empty() && m.status != "draft" && m.status != "in_review" && m.status != "reviewed")
        report.error("scenario.status", where + ": stato '" + m.status + "' sconosciuto (draft, in_review, reviewed)");
    if (root.contains("enabled")) {
        if (root["enabled"].is_boolean()) m.enabled = root["enabled"].get<bool>();
        else report.error("scenario.field_type", where + ": 'enabled' deve essere vero o falso");
    }
    str("geography", true, m.geography);
    if (!m.geography.empty() && !safe_relative(m.geography)) report.error("scenario.module_path", where + ": geografia '" + m.geography + "' fuori dal progetto");
    str("provenance", false, m.provenance);
    strs("limitations", m.limitations);
    strs("requirements", m.requirements);
    for (const std::string& r : m.requirements)
        if (!safe_relative(r)) report.error("scenario.module_path", where + ": requisito '" + r + "' fuori dal progetto");
    // Phase 4.6: the catalog's fields, optional; a value outside the known ones is an error, never guessed.
    const auto one_of = [&](const char* key, std::string& out, std::initializer_list<std::string_view> allowed) {
        str(key, false, out);
        if (!out.empty() && std::find(allowed.begin(), allowed.end(), out) == allowed.end()) {
            std::string list;
            for (std::string_view a : allowed) list += (list.empty() ? "" : ", ") + std::string(a);
            report.error("scenario.field_value", where + ": '" + key + "' = '" + out + "' sconosciuto (" + list + ")");
            out.clear();
        }
    };
    one_of("kind", m.kind, {"historical", "demo", "experimental"});
    str("subtitle", false, m.subtitle);
    str("summary", false, m.summary);
    str("region", false, m.region);
    str("coverage", false, m.coverage);
    one_of("date_precision", m.date_precision, {"day", "month", "year"});
    if (m.date_precision.empty()) m.date_precision = "day";
    one_of("historical_status", m.historical_status, {"verified", "partial", "reconstruction", "approximation", "draft", "unverified"});
    strs("sources", m.sources);
    if (root.contains("counts")) {
        const json& c = root["counts"];
        const auto count = [&](const char* key, std::optional<int>& out) {
            if (!c.is_object() || !c.contains(key)) return;
            if (c[key].is_number_integer() && c[key].get<std::int64_t>() >= 0 && c[key].get<std::int64_t>() <= 1'000'000) out = c[key].get<int>();
            else report.error("scenario.field_type", where + ": 'counts." + key + "' deve essere un intero non negativo");
        };
        if (!c.is_object()) report.error("scenario.field_type", where + ": 'counts' deve essere un oggetto");
        count("states", m.declared_states);
        count("provinces", m.declared_provinces);
    }
    if (!root.contains("modules") || !root["modules"].is_object()) {
        report.error("scenario.field_missing", where + ": manca 'modules' (oggetto)");
        return m;
    }
    static const std::set<std::string, std::less<>> kRoles{"politics", "territory", "diplomacy", "military", "economy", "provenance"};
    for (const auto& [role, v] : root["modules"].items()) {
        if (!kRoles.contains(role)) {
            report.warn("scenario.module_unknown", where + ": modulo '" + role + "' sconosciuto, ignorato");
            continue;
        }
        if (!v.is_object() || !v.contains("file") || !v["file"].is_string()) {
            report.error("scenario.module_structure", where + ": modulo '" + role + "': serve un oggetto con 'file'");
            continue;
        }
        ScenarioModule mod{role, v.value("source", std::string("scenario")), v["file"].get<std::string>(), v.value("section", std::string{})};
        if (mod.source != "scenario" && mod.source != "rules") {
            report.error("scenario.module_structure", where + ": modulo '" + role + "': fonte '" + mod.source + "' sconosciuta (scenario, rules)");
            continue;
        }
        if (!safe_relative(mod.file)) {
            report.error("scenario.module_path", where + ": modulo '" + role + "': percorso '" + mod.file + "' fuori dal progetto");
            continue;
        }
        m.modules.push_back(std::move(mod));
    }
    return m;
}

std::filesystem::path scenario_dir(const std::filesystem::path& root, std::string_view id) { return root / "data/campaigns" / std::string(id); }

std::optional<Scenario> load_scenario(const std::filesystem::path& root, std::string_view id, ScenarioReport& report) {
    const std::filesystem::path manifest_file = scenario_dir(root, id) / "scenario.json";
    const std::string where = "data/campaigns/" + std::string(id) + "/scenario.json";
    const auto manifest_text = read_file(manifest_file);
    if (!manifest_text) {
        report.error("scenario.manifest_missing", where + ": manifesto assente o illeggibile");
        return std::nullopt;
    }
    auto manifest = parse_scenario_manifest(*manifest_text, where, report);
    if (!manifest) return std::nullopt;
    if (!manifest->id.empty() && manifest->id != id)
        report.error("scenario.id_mismatch", where + ": l'id '" + manifest->id + "' non è quello della cartella '" + std::string(id) + "'");

    Scenario out;
    out.manifest = std::move(*manifest);
    const ScenarioManifest& m = out.manifest;
    for (const std::string& r : m.requirements)
        if (safe_relative(r) && !std::filesystem::exists(root / r)) report.error("scenario.requirement_missing", where + ": manca il file richiesto " + r);
    if (!m.geography.empty() && safe_relative(m.geography) && !std::filesystem::exists(root / m.geography))
        report.error("scenario.requirement_missing", where + ": manca la geografia " + m.geography);

    // Each file once, in the order of the manifest; their fingerprints make the content's.
    std::map<std::string, std::string> files;
    std::string fingerprints;
    const auto file_text = [&](const ScenarioModule& mod) -> const std::string* {
        if (const auto it = files.find(mod.file); it != files.end()) return &it->second;
        auto text = read_file(root / mod.file);
        if (!text) {
            report.error("scenario.module_unreadable", where + ": modulo '" + mod.role + "': " + mod.file + " non leggibile");
            return nullptr;
        }
        fingerprints += mod.file + " " + provinces::sha256_hex(*text) + "\n";
        return &files.emplace(mod.file, std::move(*text)).first->second;
    };

    // Schema 1: politics, territory and diplomacy are the three sections of one campaign file (data/campaigns/<id>/campaign.json,
    // the format of world/campaign.hpp). A later schema may split them; this one refuses a split it would not read.
    const ScenarioModule* politics = m.module("politics");
    const ScenarioModule* territory = m.module("territory");
    const ScenarioModule* diplomacy = m.module("diplomacy");
    if (!politics || !territory) {
        report.error("scenario.module_missing", where + ": mancano i moduli obbligatori" + std::string(!politics ? " 'politics'" : "") +
                                                    (!territory ? " 'territory'" : ""));
        return std::nullopt;
    }
    for (const ScenarioModule* mod : {politics, territory, diplomacy}) {
        if (!mod) continue;
        if (mod->source != "scenario" || mod->file != politics->file)
            report.error("scenario.module_layout", where + ": modulo '" + mod->role + "': nello schema 1 politica, territorio e diplomazia stanno nello stesso file di campagna");
    }
    const std::string* campaign_text = file_text(*politics);
    if (!campaign_text) return std::nullopt;
    geo::IssueLog campaign_log;
    auto campaign = parse_campaign(*campaign_text, politics->file, campaign_log);
    copy_issues(campaign_log, report);
    if (!campaign) return std::nullopt;
    out.world = std::move(*campaign);
    out.campaign_sha256 = provinces::sha256_hex(*campaign_text);
    if (out.world.id != m.id) report.error("scenario.id_mismatch", politics->file + ": id '" + out.world.id + "' diverso da quello del manifesto '" + m.id + "'");
    if (out.world.start_date != m.start_date)
        report.error("scenario.date_mismatch", politics->file + ": data '" + out.world.start_date + "' diversa da quella del manifesto '" + m.start_date + "'");
    if (!diplomacy) report.info("scenario.no_diplomacy", where + ": nessun modulo di diplomazia: nessuna relazione iniziale");

    // Military and economy: from the rules of the engine, or explicit in a file of the scenario.
    for (const char* role : {"military", "economy"}) {
        const ScenarioModule* mod = m.module(role);
        if (!mod) {
            report.info("scenario.module_rules", where + ": modulo '" + std::string(role) + "' non indicato: lo generano le regole del motore");
            continue;
        }
        if (mod->source == "rules") {
            if (!std::filesystem::exists(root / mod->file)) report.error("scenario.module_unreadable", where + ": modulo '" + mod->role + "': regole " + mod->file + " assenti");
            else report.info("scenario.module_rules", where + ": modulo '" + mod->role + "' generato dalle regole del motore (" + mod->file + "): dato originale AETERNUM, non storico");
            continue;
        }
        const std::string* text = file_text(*mod);
        if (!text) continue;
        json j;
        try {
            j = json::parse(*text);
        } catch (const json::parse_error& e) {
            report.error("scenario.syntax", mod->file + ": JSON non valido (" + e.what() + ")");
            continue;
        }
        if (mod->role == std::string_view("economy")) {
            if (!j.is_object() || !j.contains("treasuries") || !j["treasuries"].is_object()) {
                report.error("scenario.module_structure", mod->file + ": serve 'treasuries' (oggetto sigla -> tesoro)");
                continue;
            }
            for (const auto& [tag, v] : j["treasuries"].items()) {
                if (!v.is_number_integer()) {
                    report.error("scenario.treasury_type", mod->file + ": tesoro di " + tag + " non è un numero intero");
                    continue;
                }
                const std::int64_t t = v.get<std::int64_t>();
                if (t < 0 || t > kMaxTreasury) {
                    report.error("scenario.treasury_range", mod->file + ": tesoro di " + tag + " fuori intervallo (0.." + std::to_string(kMaxTreasury) + ")");
                    continue;
                }
                out.treasuries.emplace(tag, t);
            }
        } else {
            if (!j.is_object() || !j.contains("armies") || !j["armies"].is_array()) {
                report.error("scenario.module_structure", mod->file + ": serve 'armies' (elenco)");
                continue;
            }
            for (const json& a : j["armies"]) {
                if (!a.is_object() || !a.contains("owner") || !a["owner"].is_string() || !a.contains("province") || !a["province"].is_string() ||
                    !a.contains("regiments") || !a["regiments"].is_object()) {
                    report.error("scenario.army_structure", mod->file + ": ogni esercito ha 'owner', 'province' e 'regiments'");
                    continue;
                }
                ScenarioArmy army{a["owner"].get<std::string>(), a["province"].get<std::string>(), {}};
                bool ok = true;
                for (const auto& [type, n] : a["regiments"].items()) {
                    if (!n.is_number_integer() || n.get<std::int64_t>() < 1 || n.get<std::int64_t>() > kMaxRegiments) {
                        report.error("scenario.army_structure", mod->file + ": esercito di " + army.owner + ": " + type + " deve essere un intero 1.." + std::to_string(kMaxRegiments));
                        ok = false;
                        continue;
                    }
                    army.regiments.emplace(type, n.get<int>());
                }
                if (ok) out.armies.push_back(std::move(army));
            }
        }
    }

    // Provenance: what kind of datum each field is. Without it every datum stays "not verified".
    if (const ScenarioModule* mod = m.module("provenance")) {
        if (const std::string* text = file_text(*mod)) {
            geo::IssueLog plog;
            if (const auto p = sources::parse_provenance(*text, mod->file, plog)) {
                out.provenance.present = true;
                if (p->defaults) out.provenance.defaults = origin_of(p->defaults->kind);
                if (p->target != politics->file)
                    report.warn("scenario.provenance_target", mod->file + ": descrive '" + p->target + "', non '" + politics->file + "'");
                for (const sources::Claim& c : p->claims) {
                    const DataOrigin o = origin_of(c.kind);
                    ++out.provenance.claims[static_cast<std::size_t>(o)];
                    (c.review.status == sources::ReviewStatus::Verified ? out.provenance.reviewed : out.provenance.draft) += 1;
                    out.provenance.fields.emplace(c.subject + "/" + c.field, o);
                }
            } else {
                for (const geo::Issue& i : plog.items()) report.warn("scenario.provenance_unreadable", i.message);
            }
        }
    } else {
        report.warn("scenario.provenance_missing", where + ": nessun modulo di provenienza: nessun dato ha una natura dichiarata");
    }
    out.content_sha256 = provinces::sha256_hex(fingerprints);
    return out;
}

void validate_scenario(const Scenario& sc, const WorldMap& map, ScenarioReport& report, const std::vector<std::string>* unit_types) {
    const Campaign& c = sc.world;
    const std::string& id = sc.manifest.id;
    geo::IssueLog log;
    validate_campaign(c, map, log);  // tags, owners, controllers, claims, capitals against the map, attributions, ranges
    copy_issues(log, report);

    const auto start = parse_day(sc.manifest.start_date);
    if (!start) return;  // already an error of the manifest: nothing can be dated against it
    const auto before = [&](const std::string& d) { const auto p = parse_period(d); return p && p->hi < *start; };
    const auto after = [&](const std::string& d) { const auto p = parse_period(d); return p && p->lo > *start; };

    // Politics: who exists on the start date, and who rules it.
    std::map<std::string, int> held;
    for (const auto& [pid, p] : c.provinces)
        if (!p.owner.empty()) ++held[p.owner];
    std::vector<std::string> without_land, without_ruler, governed;
    for (const Nation& n : c.nations) {
        if (after(n.start_date)) report.error("scenario.nation_not_yet", id + ": " + n.tag + " nasce nel " + n.start_date + ", dopo l'inizio " + sc.manifest.start_date);
        if (before(n.end_date)) report.error("scenario.nation_ended", id + ": " + n.tag + " finisce nel " + n.end_date + ", prima dell'inizio " + sc.manifest.start_date);
        if (!held.contains(n.tag)) without_land.push_back(n.tag);
        if (!n.capital.empty()) {
            const ProvinceState* cap = c.state(n.capital);
            const std::string holder = cap ? cap->owner : std::string{};
            if (holder != n.tag && map.province(n.capital) != nullptr)
                report.warn("scenario.capital_not_owned", id + ": la capitale di " + n.tag + " (" + n.capital + ") è " + (holder.empty() ? "senza titolare" : "di " + holder));
        }
        if (n.head.empty()) {
            // A governance in the data (a council, a vacancy, a contest, no one identified): no ruler is invented (docs/rulers.md).
            (n.government_kind.empty() ? without_ruler : governed).push_back(n.tag);
            continue;
        }
        if (before(n.head.death)) report.error("scenario.ruler_dead", id + ": " + n.tag + ": " + n.head.name + " muore nel " + n.head.death + ", prima dell'inizio");
        if (before(n.head.reign_end)) report.error("scenario.ruler_reign_over", id + ": " + n.tag + ": il regno di " + n.head.name + " finisce nel " + n.head.reign_end + ", prima dell'inizio");
        if (after(n.head.reign_start)) report.warn("scenario.ruler_not_yet", id + ": " + n.tag + ": " + n.head.name + " regna dal " + n.head.reign_start + ", dopo l'inizio");
    }
    if (!without_land.empty())
        report.info("scenario.nation_without_land", id + ": " + std::to_string(without_land.size()) + " Stati senza province a questa scala (" + list_some(without_land) + ")");
    if (!without_ruler.empty())
        report.info("scenario.ruler_generated", id + ": " + std::to_string(without_ruler.size()) +
                                                    " Stati senza sovrano né governo nei dati: il gioco genera un personaggio, dato originale AETERNUM (" + list_some(without_ruler) + ")");
    if (!governed.empty())
        report.info("scenario.ruler_not_identified", id + ": " + std::to_string(governed.size()) +
                                                         " Stati governati da un collegio, vacanti, contesi o senza sovrano identificato: nessun sovrano viene inventato (" +
                                                         list_some(governed) + ")");

    // Diplomacy: every relation once, between existing states, of a kind the dataset knows.
    std::set<std::tuple<std::string, std::string, std::string>> seen;
    std::set<std::pair<std::string, std::string>> wars;
    for (const Relation& r : c.relations) {
        if (!relation_types().contains(r.type)) report.warn("scenario.relation_type", id + ": relazione '" + r.type + "' fra " + r.a + " e " + r.b + " di tipo sconosciuto");
        if (r.a == r.b && r.type != "civil_war") report.error("scenario.relation_self", id + ": relazione " + r.type + " di " + r.a + " con sé stesso");
        auto key = symmetric(r.type) ? std::make_tuple(r.type, std::min(r.a, r.b), std::max(r.a, r.b)) : std::make_tuple(r.type, r.a, r.b);
        if (!seen.insert(key).second) report.error("scenario.relation_duplicate", id + ": relazione " + r.type + " fra " + r.a + " e " + r.b + " ripetuta");
        if (r.type == "war" || r.type == "civil_war" || r.type == "ritual_war") wars.emplace(std::min(r.a, r.b), std::max(r.a, r.b));
    }

    // Territory: de facto control is data (a controller), not always a war; said, not refused.
    std::vector<std::string> control;
    std::size_t uncertain = 0;
    for (const auto& [pid, p] : c.provinces) {
        uncertain += p.uncertain() ? 1u : 0u;
        if (!p.controller.empty() && p.controller != p.owner && !p.owner.empty() && !wars.contains({std::min(p.owner, p.controller), std::max(p.owner, p.controller)}))
            control.push_back(pid);
    }
    if (!control.empty())
        report.info("scenario.control_without_war", id + ": " + std::to_string(control.size()) + " province controllate de facto da chi non è in guerra con il titolare (" + list_some(control) + ")");
    std::size_t unlisted = 0;
    for (const ProvinceRecord& p : map.provinces) unlisted += c.provinces.contains(p.id) ? 0u : 1u;
    if (unlisted > 0) report.info("scenario.provinces_without_data", id + ": " + std::to_string(unlisted) + " province della mappa senza dati: restano senza titolare");
    if (uncertain > 0) report.info("scenario.uncertain_attribution", id + ": " + std::to_string(uncertain) + " attribuzioni incerte o di bassa confidenza");

    // Economy and military, when the scenario gives them.
    for (const auto& [tag, t] : sc.treasuries)
        if (!c.nation(tag)) report.error("scenario.treasury_unknown_state", id + ": tesoro per lo Stato inesistente '" + tag + "'");
    for (const ScenarioArmy& a : sc.armies) {
        if (!c.nation(a.owner)) report.error("scenario.army_owner", id + ": esercito dello Stato inesistente '" + a.owner + "'");
        if (map.province(a.province) == nullptr) {
            report.error("scenario.army_position", id + ": esercito di " + a.owner + " in '" + a.province + "', che non è una provincia di terra della mappa");
            continue;
        }
        if (a.regiments.empty()) report.error("scenario.army_empty", id + ": esercito di " + a.owner + " in " + a.province + " senza reggimenti");
        if (unit_types)
            for (const auto& [type, n] : a.regiments)
                if (std::find(unit_types->begin(), unit_types->end(), type) == unit_types->end())
                    report.error("scenario.army_unit", id + ": esercito di " + a.owner + ": tipo di reparto '" + type + "' sconosciuto alle regole militari");
        const ProvinceState* p = c.state(a.province);
        const std::string holder = p ? p->owner : std::string{};
        if (holder != a.owner && !wars.contains({std::min(holder, a.owner), std::max(holder, a.owner)}))
            report.warn("scenario.army_abroad", id + ": esercito di " + a.owner + " in " + a.province + " (" + (holder.empty() ? "senza titolare" : "di " + holder) + ") senza guerra");
    }

    // Provenance: what each datum is. Nothing is verified unless a person did it (data/provenance).
    if (sc.provenance.present) {
        std::string kinds;
        for (std::size_t i = 0; i < kDataOrigins; ++i)
            kinds += (i ? ", " : "") + std::string(origin_label(static_cast<DataOrigin>(i))) + " " + std::to_string(sc.provenance.claims[i]);
        report.info("scenario.provenance", id + ": " + std::to_string(sc.provenance.reviewed + sc.provenance.draft) + " attribuzioni (" + kinds + "); verificate da una persona: " +
                                               std::to_string(sc.provenance.reviewed) +
                                               (sc.provenance.defaults ? "; gli altri campi: " + std::string(origin_label(*sc.provenance.defaults)) : std::string{}));
        std::vector<std::string> unknown;
        for (const auto& [key, o] : sc.provenance.fields) {
            const std::string subject = key.substr(0, key.find('/'));
            const std::string value = subject.substr(subject.find(':') + 1);
            const bool exists = subject.starts_with("nation:") ? c.nation(value) != nullptr : subject.starts_with("province:") ? c.state(value) != nullptr : true;
            if (!exists) unknown.push_back(subject);
        }
        if (!unknown.empty()) report.warn("scenario.provenance_subject", id + ": " + std::to_string(unknown.size()) + " attribuzioni su elementi assenti dallo scenario (" + list_some(unknown) + ")");
    }
    // Phase 4.6: what the catalog shows before loading must agree with the data, and "verified" needs a person's review.
    const ScenarioManifest& m = sc.manifest;
    if (m.declared_states && static_cast<std::size_t>(*m.declared_states) != c.nations.size())
        report.warn("scenario.counts_mismatch", id + ": il manifesto dichiara " + std::to_string(*m.declared_states) + " Stati, i dati ne hanno " + std::to_string(c.nations.size()));
    if (m.declared_provinces && static_cast<std::size_t>(*m.declared_provinces) != c.provinces.size())
        report.warn("scenario.counts_mismatch", id + ": il manifesto dichiara " + std::to_string(*m.declared_provinces) + " province, i dati ne hanno " + std::to_string(c.provinces.size()));
    if (m.historical_status == "verified" && (m.status != "reviewed" || sc.provenance.reviewed == 0))
        report.warn("scenario.historical_status_unsupported", id + ": dichiarato 'verified', ma nessuna attribuzione è stata rivista da una persona: il catalogo lo mostra come non verificato");
    if (!sc.manifest.enabled) report.info("scenario.disabled", id + ": disattivato nel manifesto: non si offre per una nuova partita");
    if (sc.manifest.status != "reviewed") report.info("scenario.status", id + ": dati in stato '" + sc.manifest.status + "', non rivisti");
    for (const std::string& l : sc.manifest.limitations) report.info("scenario.limitation", id + ": " + l);
}

std::vector<ScenarioEntry> scan_scenarios(const std::filesystem::path& root, ScenarioReport& report) {
    std::vector<ScenarioEntry> out;
    std::error_code ec;
    std::vector<std::filesystem::path> dirs;
    for (const auto& e : std::filesystem::directory_iterator(root / "data/campaigns", ec))
        if (e.is_directory()) dirs.push_back(e.path());
    std::sort(dirs.begin(), dirs.end());
    std::map<std::string, std::vector<std::string>> by_id;
    for (const std::filesystem::path& dir : dirs) {
        const std::string name = dir.filename().string(), where = "data/campaigns/" + name + "/scenario.json";
        const auto text = read_file(dir / "scenario.json");
        if (!text) {
            report.warn("scenario.manifest_missing", where + ": nessun manifesto, la cartella non è uno scenario");
            continue;
        }
        ScenarioEntry e{dir, parse_scenario_manifest(*text, where, report)};
        if (e.manifest && !e.manifest->id.empty()) {
            by_id[e.manifest->id].push_back(name);
            if (e.manifest->id != name) report.error("scenario.id_mismatch", where + ": l'id '" + e.manifest->id + "' non è quello della cartella");
        }
        out.push_back(std::move(e));
    }
    for (const auto& [sid, names] : by_id)
        if (names.size() > 1) report.error("scenario.duplicate_id", "id '" + sid + "' dichiarato da " + std::to_string(names.size()) + " scenari (" + list_some(names) + ")");
    return out;
}


// --- Phase 4.6: the catalog -------------------------------------------------------------------------------------------

std::string_view technical_label(TechnicalStatus s) {
    switch (s) {
        case TechnicalStatus::Unchecked: return "da verificare";
        case TechnicalStatus::Loadable: return "caricabile";
        case TechnicalStatus::NotLoadable: return "non caricabile";
        case TechnicalStatus::Incomplete: return "incompleto";
        case TechnicalStatus::Unsupported: return "non supportato";
    }
    return "";
}

std::string_view historical_label(HistoricalStatus s) {
    switch (s) {
        case HistoricalStatus::Verified: return "documentazione verificata";
        case HistoricalStatus::Partial: return "documentazione parziale";
        case HistoricalStatus::Reconstruction: return "ricostruzione";
        case HistoricalStatus::Approximation: return "approssimazione dichiarata";
        case HistoricalStatus::Draft: return "bozza";
        case HistoricalStatus::Unverified: return "non verificato";
    }
    return "";
}

std::string_view playability_label(Playability p) {
    switch (p) {
        case Playability::Available: return "disponibile";
        case Playability::AvailableWithWarnings: return "disponibile con avvisi storici";
        case Playability::InDevelopment: return "in sviluppo";
        case Playability::Experimental: return "sperimentale";
        case Playability::Unavailable: return "non disponibile";
    }
    return "";
}

std::string_view kind_label(std::string_view kind) {
    if (kind == "historical") return "storico";
    if (kind == "demo") return "dimostrativo";
    if (kind == "experimental") return "sperimentale";
    return "non dichiarato";
}

HistoricalStatus historical_status_of(const ScenarioManifest& m) {
    static constexpr std::array<std::pair<std::string_view, HistoricalStatus>, 5> kNames{{{"verified", HistoricalStatus::Verified},
                                                                                         {"partial", HistoricalStatus::Partial},
                                                                                         {"reconstruction", HistoricalStatus::Reconstruction},
                                                                                         {"approximation", HistoricalStatus::Approximation},
                                                                                         {"draft", HistoricalStatus::Draft}}};
    for (const auto& [name, s] : kNames)
        if (m.historical_status == name) return s;
    return HistoricalStatus::Unverified;  // not declared is not verified
}

std::string start_date_label(const ScenarioManifest& m) {
    static constexpr std::array<const char*, 12> kMonths{"gennaio", "febbraio", "marzo", "aprile", "maggio", "giugno",
                                                         "luglio", "agosto", "settembre", "ottobre", "novembre", "dicembre"};
    const auto d = parse_day(m.start_date);
    if (!d) return m.start_date.empty() ? std::string("data non indicata") : m.start_date;
    const auto [y, mo, day] = *d;
    if (m.date_precision == "year") return std::to_string(y);
    const std::string month = std::string(kMonths[static_cast<std::size_t>(mo - 1)]) + " " + std::to_string(y);
    if (m.date_precision == "month") return month;
    return (day == 1 ? std::string("1º") : std::to_string(day)) + " " + month;
}

HistoricalStatus CatalogEntry::historical() const {
    if (!manifest) return HistoricalStatus::Unverified;
    // A "verified" the data do not support is shown as what it is (validate_scenario said why).
    if (validation && validation->count("scenario.historical_status_unsupported") > 0) return HistoricalStatus::Unverified;
    return historical_status_of(*manifest);
}

Playability CatalogEntry::playability() const {
    if (!manifest || !manifest->enabled || technical == TechnicalStatus::NotLoadable || technical == TechnicalStatus::Incomplete ||
        technical == TechnicalStatus::Unsupported)
        return Playability::Unavailable;
    if (manifest->kind != "historical") return Playability::Experimental;  // demo, experimental, or not declared
    const HistoricalStatus h = historical();
    if (h == HistoricalStatus::Verified) return Playability::Available;
    if (h == HistoricalStatus::Unverified) return Playability::InDevelopment;
    // Partially supported history is offered only with its limits declared (phase 4.6 §5.3).
    return manifest->limitations.empty() ? Playability::InDevelopment : Playability::AvailableWithWarnings;
}

std::string CatalogEntry::name() const { return manifest && !manifest->name.empty() ? manifest->name : id; }

std::optional<std::tuple<int, int, int>> CatalogEntry::start() const {
    if (!manifest) return std::nullopt;
    return parse_day(manifest->start_date);
}

namespace {

std::string lower_ascii(std::string_view s) {
    std::string out(s);
    for (char& ch : out)
        if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
    return out;
}

// From the manifest alone: unreadable, another schema, a required module missing or its file absent.
TechnicalStatus technical_from_manifest(const CatalogEntry& e, const std::filesystem::path& root) {
    for (const ScenarioFinding& f : e.manifest_findings)
        if (f.code == "scenario.schema_unsupported") return TechnicalStatus::Unsupported;
    if (!e.manifest) return TechnicalStatus::NotLoadable;
    for (const ScenarioFinding& f : e.manifest_findings)
        if (f.severity == ScenarioSeverity::Error) return f.code == "scenario.module_structure" || f.code == "scenario.module_path" ? TechnicalStatus::Incomplete : TechnicalStatus::NotLoadable;
    for (const char* role : {"politics", "territory"})
        if (e.manifest->module(role) == nullptr) return TechnicalStatus::Incomplete;
    std::error_code ec;
    for (const ScenarioModule& mod : e.manifest->modules)
        if (!std::filesystem::exists(root / mod.file, ec)) return TechnicalStatus::Incomplete;
    return TechnicalStatus::Unchecked;
}

}  // namespace

ScenarioCatalog ScenarioCatalog::scan(const std::filesystem::path& root) {
    ScenarioCatalog cat;
    std::error_code ec;
    std::vector<std::filesystem::path> dirs;
    for (const auto& d : std::filesystem::directory_iterator(root / "data/campaigns", ec))
        if (d.is_directory()) dirs.push_back(d.path());
    std::sort(dirs.begin(), dirs.end());
    std::map<std::string, std::vector<std::string>> by_id;
    for (const std::filesystem::path& dir : dirs) {
        CatalogEntry e;
        e.id = dir.filename().string();
        e.dir = dir;
        const std::string where = "data/campaigns/" + e.id + "/scenario.json";
        const auto text = read_file(dir / "scenario.json");
        if (!text) {
            cat.findings.push_back({ScenarioSeverity::Warning, "scenario.manifest_missing", where + ": nessun manifesto, la cartella non è uno scenario"});
            continue;  // not a scenario: not listed (the campaign file alone is not enough)
        }
        ScenarioReport r;
        e.manifest = parse_scenario_manifest(*text, where, r);
        if (e.manifest && !e.manifest->id.empty()) {
            by_id[e.manifest->id].push_back(e.id);
            if (e.manifest->id != e.id) r.error("scenario.id_mismatch", where + ": l'id '" + e.manifest->id + "' non è quello della cartella");
        }
        e.manifest_findings = std::move(r.findings);
        e.technical = technical_from_manifest(e, root);
        cat.entries.push_back(std::move(e));
    }
    for (const auto& [sid, names] : by_id) {
        if (names.size() < 2) continue;
        const std::string msg = "id '" + sid + "' dichiarato da " + std::to_string(names.size()) + " scenari (" + list_some(names) + ")";
        cat.findings.push_back({ScenarioSeverity::Error, "scenario.duplicate_id", msg});
        for (CatalogEntry& e : cat.entries)
            if (e.manifest && e.manifest->id == sid) {
                e.manifest_findings.push_back({ScenarioSeverity::Error, "scenario.duplicate_id", msg});
                e.technical = TechnicalStatus::NotLoadable;
            }
    }
    return cat;
}

const CatalogEntry* ScenarioCatalog::find(std::string_view id) const {
    for (const CatalogEntry& e : entries)
        if (e.id == id) return &e;
    return nullptr;
}

CatalogEntry* ScenarioCatalog::find(std::string_view id) { return const_cast<CatalogEntry*>(std::as_const(*this).find(id)); }

std::vector<const CatalogEntry*> ScenarioCatalog::by_name(std::string_view text) const { return query(CatalogQuery{std::string(text)}); }

std::vector<const CatalogEntry*> ScenarioCatalog::on_date(std::string_view start_date) const {
    std::vector<const CatalogEntry*> out;
    for (const CatalogEntry& e : entries)
        if (e.manifest && e.manifest->start_date == start_date) out.push_back(&e);
    return out;
}

std::vector<const CatalogEntry*> ScenarioCatalog::query(const CatalogQuery& q) const {
    const std::string needle = lower_ascii(q.text);
    std::vector<const CatalogEntry*> out;
    for (const CatalogEntry& e : entries) {
        if (!needle.empty()) {
            const std::string hay = lower_ascii(e.name() + "\n" + (e.manifest ? e.manifest->subtitle : std::string{}) + "\n" + e.id);
            if (hay.find(needle) == std::string::npos) continue;
        }
        const auto start = e.start();
        if ((q.from_year != 0 || q.to_year != 0) &&
            (!start || (q.from_year != 0 && std::get<0>(*start) < q.from_year) || (q.to_year != 0 && std::get<0>(*start) > q.to_year)))
            continue;
        const bool historical = e.manifest && e.manifest->kind == "historical";
        const Playability p = e.playability();
        if (q.filter == CatalogFilter::Playable && p != Playability::Available && p != Playability::AvailableWithWarnings) continue;
        if (q.filter == CatalogFilter::Historical && !historical) continue;
        if (q.filter == CatalogFilter::NotHistorical && historical) continue;
        out.push_back(&e);
    }
    // Dates as dates (year, month, day), never as text; an unreadable date goes last. Ties by name, then id.
    const auto key_date = [](const CatalogEntry* e) { const auto s = e->start(); return std::make_tuple(!s.has_value(), s.value_or(std::tuple<int, int, int>{})); };
    std::stable_sort(out.begin(), out.end(), [&](const CatalogEntry* a, const CatalogEntry* b) {
        const std::string na = lower_ascii(a->name()), nb = lower_ascii(b->name());
        if (q.sort == CatalogSort::Date && key_date(a) != key_date(b)) return key_date(a) < key_date(b);
        if (na != nb) return na < nb;
        return a->id < b->id;
    });
    return out;
}

void validate_entry(CatalogEntry& entry, const std::filesystem::path& root, const WorldMap& map, const std::vector<std::string>* unit_types) {
    ScenarioReport report;
    report.findings = entry.manifest_findings;  // the scan's own findings (duplicate id) stay in the picture
    if (entry.technical == TechnicalStatus::Unsupported || !entry.manifest) {
        entry.validation = std::move(report);
        return;
    }
    // load_scenario reads the manifest again: drop the scan's copy of its findings so none is counted twice.
    std::erase_if(report.findings, [](const ScenarioFinding& f) { return f.code != "scenario.duplicate_id"; });
    const auto sc = load_scenario(root, entry.id, report);
    if (sc) {
        validate_scenario(*sc, map, report, unit_types);
        entry.states = sc->world.nations.size();
        entry.provinces = sc->world.provinces.size();
        entry.content_sha256 = sc->content_sha256;
    }
    bool missing = false;
    for (const ScenarioFinding& f : report.findings)
        missing |= f.severity == ScenarioSeverity::Error && (f.code == "scenario.module_missing" || f.code == "scenario.module_unreadable" || f.code == "scenario.module_layout");
    entry.technical = !sc ? (missing ? TechnicalStatus::Incomplete : TechnicalStatus::NotLoadable)
                     : report.blocked() ? TechnicalStatus::NotLoadable
                                        : TechnicalStatus::Loadable;
    entry.validation = std::move(report);
}

std::optional<ScenarioSelection> select_scenario(const CatalogEntry& entry, std::string& why_not) {
    if (!entry.manifest || !entry.validation) {
        why_not = "lo scenario non è stato ancora verificato";
        return std::nullopt;
    }
    if (entry.technical != TechnicalStatus::Loadable) {
        why_not = "lo scenario è " + std::string(technical_label(entry.technical));
        if (const ScenarioFinding* f = entry.validation->first_error()) why_not += ": " + f->message;
        return std::nullopt;
    }
    if (entry.playability() == Playability::Unavailable) {
        why_not = entry.manifest->enabled ? "lo scenario non è disponibile" : "lo scenario è disattivato nel suo manifesto";
        return std::nullopt;
    }
    return ScenarioSelection{entry.id, entry.manifest->start_date, entry.content_sha256, entry.manifest->data_version};
}

}  // namespace aeternum::world
