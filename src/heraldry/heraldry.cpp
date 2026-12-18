#include "heraldry/heraldry.hpp"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <set>
#include <sstream>

#include <nlohmann/json.hpp>

#include "provinces/sha256.hpp"

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#include <stb_image.h>  // system include: its own warnings are not ours

namespace aeternum::heraldry {

namespace {

using nlohmann::json;
namespace fs = std::filesystem;

template <typename E, std::size_t N>
std::optional<E> lookup(const std::string& text, const std::pair<E, std::string_view> (&table)[N]) {
    for (const auto& [value, name] : table)
        if (name == text) return value;
    return std::nullopt;
}

constexpr std::pair<Kind, std::string_view> kKinds[] = {
    {Kind::CoatOfArms, "coat_of_arms"}, {Kind::Flag, "flag"}, {Kind::Seal, "seal"}, {Kind::Emblem, "emblem"}};
constexpr std::pair<Role, std::string_view> kRoles[] = {
    {Role::State, "state"}, {Role::Dynastic, "dynastic"}, {Role::Ruler, "ruler"}, {Role::Military, "military"}, {Role::City, "city"}};
constexpr std::pair<Insignia, std::string_view> kInsignia[] = {
    {Insignia::Arms, "arms"},
    {Insignia::Seal, "seal"},
    {Insignia::Emblem, "emblem"},
    {Insignia::StateFlag, "state_flag"},
    {Insignia::CommunalFlag, "communal_flag"},
    {Insignia::RoyalBanner, "royal_banner"},
    {Insignia::DynasticBanner, "dynastic_banner"},
    {Insignia::BattleBanner, "battle_banner"},
    {Insignia::WarFlag, "war_flag"},
    {Insignia::ChartFlag, "chart_flag"},
    {Insignia::EcclesiasticalBanner, "ecclesiastical_banner"},
    {Insignia::Pennant, "pennant"},
    {Insignia::TradeFlag, "trade_flag"},
    {Insignia::ReconstructedFlag, "reconstructed_flag"},
    {Insignia::OriginalBanner, "original_banner"}};
constexpr std::pair<DesignType, std::string_view> kDesignTypes[] = {
    {DesignType::Historical, "historical"},
    {DesignType::HistoricalReconstruction, "historical_reconstruction"},
    {DesignType::AiOriginal, "ai_original"},
    {DesignType::Provisional, "provisional"},
    {DesignType::AiReconstruction, "ai_reconstruction"}};
constexpr std::pair<Status, std::string_view> kStatuses[] = {
    {Status::Candidate, "candidate"}, {Status::Verified, "verified"}, {Status::Rejected, "rejected"}};
constexpr std::pair<Certainty, std::string_view> kCertainties[] = {
    {Certainty::High, "high"}, {Certainty::Medium, "medium"}, {Certainty::Low, "low"}};
constexpr std::pair<HistoricalStatus, std::string_view> kHistorical[] = {
    {HistoricalStatus::VerifiedHistorically, "VERIFICATO_STORICAMENTE"},
    {HistoricalStatus::DocumentedReconstruction, "RICOSTRUZIONE_DOCUMENTATA"},
    {HistoricalStatus::UncertainPeriod, "PERIODO_INCERTO"},
    {HistoricalStatus::Unverified, "NON_VERIFICATO"},
    {HistoricalStatus::Missing, "MANCANTE"}};

template <typename E, std::size_t N>
std::string_view name_of(E v, const std::pair<E, std::string_view> (&table)[N]) {
    for (const auto& [value, name] : table)
        if (value == v) return name;
    return "?";
}

std::string str(const json& j, const char* key) {
    auto it = j.find(key);
    return (it != j.end() && it->is_string()) ? it->get<std::string>() : std::string{};
}

std::optional<std::string> read_file(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    if (!in) return std::nullopt;
    std::ostringstream b;
    b << in.rdbuf();
    return b.str();
}

int rank(const Symbol& s) {
    // lower is better: certainty first, then arms > seal/emblem > flag
    int kind = s.kind == Kind::CoatOfArms ? 0 : (s.kind == Kind::Flag ? 2 : 1);
    return static_cast<int>(s.certainty) * 4 + kind;
}

bool human(std::string_view reviewer) {
    return reviewer.starts_with("github:") || reviewer.starts_with("person:");
}

}  // namespace

const Record* Registry::find(std::string_view entity) const {
    auto it = records.find(std::string(entity));
    return it == records.end() ? nullptr : &it->second;
}

std::string_view to_string(Kind v) { return name_of(v, kKinds); }
std::string_view to_string(Role v) { return name_of(v, kRoles); }
std::string_view to_string(DesignType v) { return v == DesignType::Unstated ? std::string_view{} : name_of(v, kDesignTypes); }

std::string_view label_it(DesignType v) {
    switch (v) {
        case DesignType::Unstated: return "";
        case DesignType::Historical: return "riproduzione di un documento d'epoca";
        case DesignType::HistoricalReconstruction: return "disegno moderno da fonti";
        case DesignType::AiOriginal: return "disegno originale, non storico";
        case DesignType::Provisional: return "immagine provvisoria, da valutare";
        case DesignType::AiReconstruction: return "immagine generata con AI da una blasonatura documentata";
    }
    return "";
}

std::string_view to_string(Insignia v) { return v == Insignia::None ? std::string_view{} : name_of(v, kInsignia); }

bool is_flag_insignia(Insignia v) { return v != Insignia::None && v != Insignia::Arms && v != Insignia::Seal && v != Insignia::Emblem; }

bool insignia_fits(Kind kind, Insignia v) {
    if (v == Insignia::None) return true;
    switch (kind) {
        case Kind::CoatOfArms: return v == Insignia::Arms;
        case Kind::Seal: return v == Insignia::Seal;
        case Kind::Emblem: return v == Insignia::Emblem;
        case Kind::Flag: return is_flag_insignia(v);
    }
    return false;
}

std::string_view label_it(Insignia v) {
    switch (v) {
        case Insignia::None: return "";
        case Insignia::Arms: return "stemma";
        case Insignia::Seal: return "sigillo";
        case Insignia::Emblem: return "insegna";
        case Insignia::StateFlag: return "bandiera dello Stato";
        case Insignia::CommunalFlag: return "insegna del Comune";
        case Insignia::RoyalBanner: return "stendardo del sovrano";
        case Insignia::DynasticBanner: return "insegna della casa regnante";
        case Insignia::BattleBanner: return "insegna di battaglia";
        case Insignia::WarFlag: return "bandiera di guerra";
        case Insignia::ChartFlag: return "bandiera attribuita dalle carte nautiche";
        case Insignia::EcclesiasticalBanner: return "insegna ecclesiastica o di un Ordine";
        case Insignia::Pennant: return "pennone";
        case Insignia::TradeFlag: return "bandiera commerciale";
        case Insignia::ReconstructedFlag: return "bandiera ricostruita";
        case Insignia::OriginalBanner: return "vessillo originale AETERNUM (non storico)";
    }
    return "";
}
std::string_view to_string(Status v) { return name_of(v, kStatuses); }
std::string_view to_string(Certainty v) { return name_of(v, kCertainties); }
std::string_view to_string(HistoricalStatus v) { return name_of(v, kHistorical); }

std::string_view label_it(HistoricalStatus v) {
    switch (v) {
        case HistoricalStatus::VerifiedHistorically: return "verificato storicamente";
        case HistoricalStatus::DocumentedReconstruction: return "ricostruzione documentata";
        case HistoricalStatus::UncertainPeriod: return "periodo incerto";
        case HistoricalStatus::Unverified: return "non verificato";
        case HistoricalStatus::Missing: return "mancante";
    }
    return "?";
}

std::string_view label_it(Kind v) {
    switch (v) {
        case Kind::CoatOfArms: return "stemma";
        case Kind::Flag: return "bandiera";
        case Kind::Seal: return "sigillo";
        case Kind::Emblem: return "insegna";
    }
    return "simbolo";
}

std::string_view label_it(Role v) {
    switch (v) {
        case Role::State: return "dello Stato";
        case Role::Dynastic: return "della casa regnante";
        case Role::Ruler: return "del sovrano";
        case Role::Military: return "militare";
        case Role::City: return "della capitale";
    }
    return "";
}

std::optional<Registry> parse_registry(std::string_view text, std::string_view context, geo::IssueLog& log) {
    json root = json::parse(text, nullptr, false);
    if (root.is_discarded() || !root.is_object()) {
        log.error("heraldry.json", std::string(context) + ": not a JSON object");
        return std::nullopt;
    }
    Registry reg;
    reg.start_date = str(root, "start_date");
    const std::string format = str(root, "format");
    if (format == "aeternum.heraldry/2") reg.format = 2;
    else if (format.empty() || format == "aeternum.heraldry/1") reg.format = 1;
    else {
        log.error("heraldry.format", std::string(context) + ": unknown format '" + format + "'");
        return std::nullopt;
    }
    const json& records = root["records"];
    if (!records.is_array()) {
        log.error("heraldry.json", std::string(context) + ": 'records' must be an array");
        return std::nullopt;
    }
    for (const json& r : records) {
        Record rec;
        rec.entity = str(r, "entity");
        rec.name = str(r, "name");
        rec.notes = str(r, "notes");
        rec.missing_reason = str(r, "missing_reason");
        if (reg.format == 1 && rec.missing_reason.empty()) rec.missing_reason = rec.notes;  // format 1 said it in the notes
        if (auto ext = r.find("external_ids"); ext != r.end() && ext->is_object()) {
            rec.external.wikidata = str(*ext, "wikidata");
            rec.external.wikipedia_en = str(*ext, "wikipedia_en");
            if (auto fl = ext->find("flags_repository"); fl != ext->end() && fl->is_array())
                for (const json& f : *fl) rec.external.flags_repository.push_back({str(f, "id"), str(f, "covers_start"), str(f, "status")});
        }
        if (rec.entity.empty()) {
            log.error("heraldry.entity", std::string(context) + ": record without entity id");
            continue;
        }
        if (reg.records.contains(rec.entity)) {
            log.error("heraldry.duplicate_record", rec.entity + ": more than one record");
            continue;
        }
        if (auto it = r.find("symbols"); it != r.end() && it->is_array()) {
            for (const json& s : *it) {
                Symbol sym;
                auto kind = lookup(str(s, "kind"), kKinds);
                auto role = lookup(str(s, "role"), kRoles);
                auto status = lookup(str(s, "status"), kStatuses);
                auto certainty = lookup(str(s, "certainty"), kCertainties);
                if (!kind || !role || !status || !certainty) {
                    log.error("heraldry.field", rec.entity + ": symbol with unknown kind, role, status or certainty");
                    continue;
                }
                sym.kind = *kind;
                sym.role = *role;
                sym.status = *status;
                sym.certainty = *certainty;
                sym.file = str(s, "file");
                sym.width = s.value("width", 0);
                sym.height = s.value("height", 0);
                sym.sha256 = str(s, "sha256");
                sym.period = str(s, "period");
                if (const std::string ins = str(s, "insignia"); !ins.empty()) {  // phase 2.12.1
                    const auto v = lookup(ins, kInsignia);
                    if (!v || !insignia_fits(sym.kind, *v)) {
                        log.error("heraldry.insignia", rec.entity + " " + sym.file + ": insignia \"" + ins + "\" unknown or not of a " + std::string(to_string(sym.kind)));
                        continue;
                    }
                    sym.insignia = *v;
                }
                sym.insignia_note = str(s, "insignia_note");
                if (const std::string dt = str(s, "design_type"); !dt.empty()) {  // phase 2.12.2
                    const auto v = lookup(dt, kDesignTypes);
                    if (!v) {
                        log.error("heraldry.design_type", rec.entity + " " + sym.file + ": design_type \"" + dt + "\" unknown");
                        continue;
                    }
                    sym.design = *v;
                }
                sym.reviewed_by = str(s, "reviewed_by");
                sym.reviewed_on = str(s, "reviewed_on");
                if (s.contains("usage_approval") && s["usage_approval"].is_object()) {  // P2-R
                    const auto& u = s["usage_approval"];
                    sym.usage.approved = str(u, "status") == "approved";
                    sym.usage.authority = str(u, "authority");
                    sym.usage.scope = str(u, "scope");
                    sym.usage.reviewer = str(u, "reviewer");
                    sym.usage.date = str(u, "date");
                    sym.usage.note = str(u, "note");
                }
                sym.used_from = str(s, "used_from");
                sym.used_to = str(s, "used_to");
                sym.attested_from = str(s, "attested_from");
                sym.attested_to = str(s, "attested_to");
                if (reg.format >= 2) {
                    auto hist = lookup(str(s, "historical_status"), kHistorical);
                    if (!hist || *hist == HistoricalStatus::Missing) {
                        log.error("heraldry.historical_status", rec.entity + " " + sym.file + ": historical_status missing or not one of the four of a symbol");
                        continue;
                    }
                    sym.historical = *hist;
                }
                if (auto hs = s.find("historical_sources"); hs != s.end() && hs->is_array())
                    for (const json& h : *hs) sym.historical_sources.push_back({str(h, "type"), str(h, "citation"), str(h, "url")});
                const json& src = s.contains("source") ? s["source"] : json::object();
                Provenance& p = sym.source;
                p.repository = str(src, "repository");
                p.found_via = str(src, "found_via");
                p.flags_repository_id = str(src, "flags_repository_id");
                p.asset_url = str(src, "asset_url");
                p.share_alike = src.value("share_alike", false);
                p.restrictions = str(src, "restrictions");
                p.attribution = str(src, "attribution");
                p.article = str(src, "article");
                p.article_revid = src.contains("article_revid") && src["article_revid"].is_number()
                                      ? std::to_string(src["article_revid"].get<long long>())
                                      : str(src, "article_revid");
                p.infobox_field = str(src, "infobox_field");
                p.caption = str(src, "caption");
                p.search_query = str(src, "search_query");
                p.commons_title = str(src, "commons_title");
                p.institution = str(src, "institution");  // phase 2.12: archives
                p.shelfmark = str(src, "shelfmark");
                p.locator = str(src, "locator");
                p.iiif_manifest = str(src, "iiif_manifest");
                p.rights_note = str(src, "rights_note");
                p.conversion = str(src, "conversion");
                p.design_file = str(src, "design_file");  // phase 2.12.2: the project's drawings
                p.design_rationale = str(src, "design_rationale");
                p.generation_tool = str(src, "generation_tool");
                p.generation_model = str(src, "generation_model");
                p.generation_prompt = str(src, "generation_prompt");
                p.generation_date = str(src, "generation_date");
                p.license_status = str(src, "license_status");
                p.figma_file_url = str(src, "figma_file_url");  // phase 2.12.2, Figma studio
                p.figma_page = str(src, "figma_page");
                p.figma_frame = str(src, "figma_frame");
                p.figma_node = str(src, "figma_node");
                p.figma_alternatives = str(src, "figma_alternatives");
                p.description_url = str(src, "description_url");
                p.author = str(src, "author");
                p.credit = str(src, "credit");
                p.license = str(src, "license");
                p.license_url = str(src, "license_url");
                p.attribution_required = src.value("attribution_required", false);
                p.original_sha1 = str(src, "original_sha1");
                rec.symbols.push_back(std::move(sym));
            }
        }
        if (auto it = r.find("rejected"); it != r.end() && it->is_array())
            for (const json& x : *it) rec.rejected.push_back(Rejection{str(x, "file"), str(x, "reason")});
        reg.records.emplace(rec.entity, std::move(rec));
    }
    return reg;
}

std::optional<Registry> load_registry(const fs::path& path, geo::IssueLog& log) {
    auto text = read_file(path);
    if (!text) {
        log.error("heraldry.missing_registry", path.generic_string() + ": cannot read");
        return std::nullopt;
    }
    return parse_registry(*text, path.generic_string(), log);
}

const Symbol* primary_symbol(const Record& record) {
    // Priority 2: a historical symbol (of the state, else of the house) always comes before an original emblem of the
    // project, which stands for the nation only when the record has nothing historical.
    for (const bool original : {false, true}) {
        const Symbol* best = nullptr;
        for (const Role role : {Role::State, Role::Dynastic}) {
            for (const Symbol& s : record.symbols) {
                if (s.role != role || s.status == Status::Rejected || (s.design == DesignType::AiOriginal) != original) continue;
                if (!best || rank(s) < rank(*best)) best = &s;
            }
            if (best) return best;
        }
    }
    return nullptr;
}

bool edtf_years(std::string_view s, int& earliest, int& latest) {
    // Leading sign and four digits or X ("1385", "14XX", "1441~", "-0050"); qualifiers after them are ignored.
    std::size_t i = 0;
    const bool negative = !s.empty() && s[0] == '-';
    if (negative) i = 1;
    if (s.size() < i + 3) return false;
    int lo = 0, hi = 0, digits = 0;
    for (; i < s.size() && digits < 4; ++i, ++digits) {
        const char c = s[i];
        if (c >= '0' && c <= '9') {
            lo = lo * 10 + (c - '0');
            hi = hi * 10 + (c - '0');
        } else if (c == 'X') {
            lo = lo * 10;
            hi = hi * 10 + 9;
        } else {
            break;
        }
    }
    if (digits < 3) return false;
    earliest = negative ? -hi : lo;
    latest = negative ? -lo : hi;
    return true;
}

namespace {
// Can the symbol have been in use in `year`, by its stated years? Unknown bounds do not exclude it.
bool in_use(const Symbol& s, int year) {
    int lo = 0, hi = 0;
    if (!s.used_from.empty() && edtf_years(s.used_from, lo, hi) && lo > year) return false;
    if (!s.used_to.empty() && edtf_years(s.used_to, lo, hi) && hi < year) return false;
    return true;
}
}  // namespace

const Symbol* primary_symbol_at(const Record& record, int year) {
    Record in_period;
    for (const Symbol& s : record.symbols)
        if (in_use(s, year)) in_period.symbols.push_back(s);
    const Symbol* chosen = primary_symbol(in_period);
    if (!chosen) return nullptr;
    // Back to the record's own object (callers keep pointers into the registry).
    for (const Symbol& s : record.symbols)
        if (s.file == chosen->file) return &s;
    return nullptr;
}

const Symbol* symbol_for(const Record& record, Kind preferred) {
    const Symbol* primary = primary_symbol(record);
    if (preferred != Kind::Flag) return primary;
    const Symbol* flag = nullptr;
    for (const Symbol& s : record.symbols)
        if (s.kind == Kind::Flag && s.role == Role::State && s.status != Status::Rejected && (!flag || rank(s) < rank(*flag))) flag = &s;
    return flag ? flag : primary;
}

HistoricalStatus historical_status(const Record& record) {
    const Symbol* s = primary_symbol(record);
    return s ? s->historical : HistoricalStatus::Missing;
}

std::optional<Image> decode_image(const fs::path& path, std::string& error) {
    auto bytes = read_file(path);
    if (!bytes) {
        error = "cannot read " + path.generic_string();
        return std::nullopt;
    }
    int w = 0, h = 0, channels = 0;
    unsigned char* pixels = stbi_load_from_memory(reinterpret_cast<const unsigned char*>(bytes->data()),
                                                  static_cast<int>(bytes->size()), &w, &h, &channels, 4);
    if (!pixels) {
        error = path.generic_string() + ": " + (stbi_failure_reason() ? stbi_failure_reason() : "cannot decode");
        return std::nullopt;
    }
    Image img;
    img.width = w;
    img.height = h;
    img.rgba.assign(pixels, pixels + static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4u);
    stbi_image_free(pixels);
    return img;
}

bool image_size(const fs::path& path, int& width, int& height) {
    auto bytes = read_file(path);
    if (!bytes) return false;
    int channels = 0;
    return stbi_info_from_memory(reinterpret_cast<const unsigned char*>(bytes->data()), static_cast<int>(bytes->size()), &width,
                                 &height, &channels) != 0;
}

Fit fit_image(int image_width, int image_height, float box_width, float box_height) {
    if (image_width <= 0 || image_height <= 0 || box_width <= 0 || box_height <= 0) return {};
    const float scale = std::min(box_width / static_cast<float>(image_width), box_height / static_cast<float>(image_height));
    return {static_cast<float>(image_width) * scale, static_cast<float>(image_height) * scale};
}

bool licence_ok(std::string_view l) {
    if (l.empty()) return false;
    if (l.find("NC") != std::string_view::npos || l.find("ND") != std::string_view::npos) return false;
    for (std::string_view ok : {"Public domain", "PD", "CC0", "CC BY ", "CC BY-SA ", "Attribution"})
        if (l == ok || l.starts_with(ok)) return true;
    return false;
}

Coverage check_registry(const Registry& registry, const CheckOptions& options, geo::IssueLog& log) {
    Coverage cov;
    const std::set<std::string> nations(options.entities.begin(), options.entities.end());
    std::set<std::string> known(options.known.begin(), options.known.end());
    known.insert(nations.begin(), nations.end());
    cov.entities = nations.size();

    for (const std::string& id : nations)
        if (!registry.find(id)) log.error("heraldry.missing_nation", id + ": no heraldry record");

    int start_year = 0, start_latest = 0;
    const bool has_start = edtf_years(registry.start_date.substr(0, 4), start_year, start_latest);
    const bool v2 = registry.format >= 2;
    std::map<std::string, std::vector<std::string>> by_item;  // Wikidata item -> records
    std::map<std::string, std::string> by_hash;  // sha256 -> first entity
    for (const auto& [id, rec] : registry.records) {
        if (!known.contains(id)) log.error("heraldry.unknown_entity", id + ": record for an entity that is not in the dataset");
        if (rec.entity != id) log.error("heraldry.association", id + ": record keyed by a different entity");
        cov.rejected += rec.rejected.size();
        if (!nations.contains(id)) continue;
        if (!rec.external.wikidata.empty()) {
            ++cov.with_wikidata;
            by_item[rec.external.wikidata].push_back(id);
        } else if (v2) {
            log.warn("heraldry.external_id", id + ": no Wikidata item (external databases cannot be matched by identifier)");
        }
        if (!rec.external.flags_repository.empty()) ++cov.flags_repository_matches;
        const Symbol* primary = primary_symbol(rec);
        // Priority 2: a nation shown by an original emblem is counted apart, never among the historical statuses: it has no
        // historical symbol, and its record still says why (missing_reason).
        const bool by_original = primary && primary->design == DesignType::AiOriginal;
        ++cov.by_historical[by_original ? std::string("ORIGINALE_AETERNUM") : std::string(to_string(historical_status(rec)))];
        if ((!primary || by_original) && rec.missing_reason.empty()) {
            if (v2) log.error("heraldry.missing_reason", id + ": no historical symbol and no reason recorded");
            else log.warn("heraldry.missing_reason", id + ": no historical symbol and no reason recorded");
        }
        if (!primary) log.warn("heraldry.no_emblem", id + ": no emblem at all: the game shows the provisional mark");
        if (by_original) ++cov.original;
        if (!primary) ++cov.missing;
        else {
            ++cov.with_symbol;
            if (primary->role == Role::State) ++cov.state_symbol;
            else ++cov.house_only;
            if (primary->status == Status::Verified) ++cov.verified;
            else ++cov.candidates;
            switch (primary->certainty) {
                case Certainty::High: ++cov.certainty_high; break;
                case Certainty::Medium: ++cov.certainty_medium; break;
                case Certainty::Low: ++cov.certainty_low; break;
            }
        }
        std::set<std::string> files;
        for (const Symbol& s : rec.symbols) {
            const std::string where = id + " " + s.file;
            ++cov.images;
            ++cov.by_kind[std::string(to_string(s.kind))];
            ++cov.by_license[s.source.license.empty() ? std::string("(none)") : s.source.license];
            if (s.status == Status::Rejected) log.error("heraldry.status", where + ": rejected images belong in 'rejected'");
            if (s.status == Status::Verified && !human(s.reviewed_by))
                log.error("heraldry.verified_by", where + ": only a person (github:/person:) can verify");
            if (s.reviewed_by.empty()) log.error("heraldry.review", where + ": no reviewer");
            // P2-R: an acceptance for use in the game names its scope, its date and who gave it (the project owner, never a
            // made-up name, or a person); it never stands in for a historical verification.
            if (s.usage.approved) {
                ++cov.usage_approved;
                const bool owner = s.usage.authority == "project_owner" && s.usage.reviewer == "project_owner";
                if (s.usage.scope != "in_game_use" || s.usage.date.empty() || (!owner && !human(s.usage.reviewer)))
                    log.error("heraldry.usage", where + ": an acceptance for use in the game without scope in_game_use, date or authority");
            }
            if (s.period.empty()) log.error("heraldry.period", where + ": no period");
            // Phase 2.12.1: a flag says what kind of insignia it is (a royal banner, a battle standard, a cartographer's flag...).
            if (s.kind == Kind::Flag && s.insignia == Insignia::None)
                log.warn("heraldry.insignia", where + ": a flag without its kind of insignia (data/heraldry/insignia.json)");
            // Phase 2.12: an image from an archive names the institution, the shelfmark, the place in the document and
            // the rights checked, instead of a Commons file.
            // Phase 2.12.2: a drawing of the project names its SVG, the choices made, the tool and the image model (or none),
            // its rights and at least one source with a page; an original design is never a historical symbol.
            if (s.design == DesignType::AiOriginal &&
                (s.historical == HistoricalStatus::VerifiedHistorically || s.historical == HistoricalStatus::DocumentedReconstruction))
                log.error("heraldry.design_type", where + ": an original design is not a historical symbol (historical status " + std::string(to_string(s.historical)) + ")");
            // Priority 2: an original emblem of the project is declared as such in every field, and only it may be an
            // original banner; it never names a historical source, and it does not stand beside a historical symbol (when one
            // is found, the original goes).
            if (s.source.from_original()) {
                if (s.design != DesignType::AiOriginal) log.error("heraldry.original", where + ": an original emblem must be design_type ai_original");
                if (s.historical != HistoricalStatus::Unverified) log.error("heraldry.original", where + ": an original emblem has historical status NON_VERIFICATO");
                if (!s.historical_sources.empty()) log.error("heraldry.original", where + ": an original emblem names no historical source");
                if (s.kind == Kind::Flag && s.insignia != Insignia::OriginalBanner) log.error("heraldry.original", where + ": an original banner has insignia original_banner");
                if (s.role != Role::State) log.error("heraldry.original", where + ": an original emblem stands for the state");
                for (const Symbol& other : rec.symbols)
                    if (!other.source.from_original() && other.status != Status::Rejected)
                        log.warn("heraldry.original", where + ": an original emblem beside the historical symbol " + other.file + " (it should go)");
            } else if (s.insignia == Insignia::OriginalBanner) {
                log.error("heraldry.original", where + ": insignia original_banner on a symbol that is not an original emblem");
            }
            if (s.source.from_project()) {
                if (s.source.design_file.empty() || s.source.design_rationale.empty() || s.source.generation_tool.empty() || s.source.generation_model.empty())
                    log.error("heraldry.provenance", where + ": a drawing of the project without its source file, choices, tool or image model");
                if (s.source.license_status.empty()) log.error("heraldry.license", where + ": a drawing of the project without what is known of its rights");
                if (s.design == DesignType::Historical) log.error("heraldry.design_type", where + ": a drawing of the project is not a document of the time");
                bool sourced = false;
                for (const HistoricalSource& h : s.historical_sources) sourced = sourced || !h.url.empty();
                if ((s.design == DesignType::HistoricalReconstruction || s.design == DesignType::AiReconstruction) && !sourced)
                    log.error("heraldry.provenance", where + ": a reconstruction without a source that justifies it");
                // A Figma design is traced back to its file and node, and an AI drawing is not a documented reconstruction
                // until a person has looked at it.
                if (s.source.from_figma()) {
                    if (s.design != DesignType::AiReconstruction)  // ED-3.9: generated, never a modern drawing by a person
                        log.error("heraldry.design_type", where + ": an image generated with Figma AI is ai_reconstruction");
                    if (s.source.figma_file_url.empty() || s.source.figma_node.empty() || s.source.generation_prompt.empty())
                        log.error("heraldry.provenance", where + ": a Figma design without its file, node or prompt");
                    if ((s.historical == HistoricalStatus::DocumentedReconstruction || s.historical == HistoricalStatus::VerifiedHistorically) && s.status != Status::Verified)
                        log.error("heraldry.design_type", where + ": an AI drawing is not a documented reconstruction before a person's review");
                }
            } else if (s.source.from_archive()) {
                if (s.source.institution.empty() || s.source.shelfmark.empty() || s.source.locator.empty() || s.source.description_url.empty())
                    log.error("heraldry.provenance", where + ": an archive image without institution, shelfmark, place in the document or page");
                if (s.source.rights_note.empty()) log.error("heraldry.license", where + ": an archive image without the rights checked for it");
            } else if (s.source.commons_title.empty() || s.source.description_url.empty()) {
                log.error("heraldry.provenance", where + ": no source file or description page");
            }
            const bool via_flags = s.source.found_via == "flags_repository" && !s.source.flags_repository_id.empty();
            if (s.source.article.empty() && s.source.search_query.empty() && !via_flags && !s.source.from_archive() && !s.source.from_project())
                log.error("heraldry.provenance", where + ": neither an article, a search nor a Flags Repository entry records how it was found");
            if (v2) {
                if (s.reviewed_on.empty()) log.error("heraldry.review", where + ": no review date");
                if (s.source.asset_url.empty() && !s.source.from_project()) log.error("heraldry.provenance", where + ": no URL of the downloaded image");
                if (s.historical == HistoricalStatus::VerifiedHistorically && (s.status != Status::Verified || !human(s.reviewed_by)))
                    log.error("heraldry.verified_by", where + ": historically verified only by a person's review");
                const bool sa = s.source.license.find("SA") != std::string::npos;
                if (sa != s.source.share_alike) log.error("heraldry.license_terms", where + ": share-alike flag does not match the licence");
                if (s.source.attribution.empty()) log.error("heraldry.license_terms", where + ": no attribution line");
                int a = 0, b = 0, c = 0, d = 0;
                const bool from_ok = s.used_from.empty() || edtf_years(s.used_from, a, b);
                const bool to_ok = s.used_to.empty() || edtf_years(s.used_to, c, d);
                if (!from_ok || !to_ok) log.error("heraldry.period_range", where + ": years of use not in EDTF ('" + s.used_from + "', '" + s.used_to + "')");
                else if (!s.used_from.empty() && !s.used_to.empty() && a > d)
                    log.error("heraldry.period_range", where + ": years of use end before they begin");
                else if (has_start && !in_use(s, start_year))
                    log.warn("heraldry.period_start", where + ": its years of use (" + s.used_from + "–" + s.used_to + ") do not include " +
                                                          std::to_string(start_year));
            }
            if (s.source.author.empty() && s.source.credit.empty())
                log.warn("heraldry.author", where + ": Commons gives neither author nor credit");
            if (!s.source.from_project() && !licence_ok(s.source.license)) log.error("heraldry.license", where + ": licence '" + s.source.license + "' is not a free licence");
            if (!files.insert(s.file).second) log.error("heraldry.duplicate_file", where + ": listed twice");
            const std::string prefix = "assets/heraldry/" + id + "/";
            if (!s.file.starts_with(prefix)) log.error("heraldry.association", where + ": file outside " + prefix);

            const fs::path path = options.root / s.file;
            auto bytes = read_file(path);
            if (!bytes) {
                log.error("heraldry.missing_file", where + ": file not found");
                continue;
            }
            const std::string sha = provinces::sha256_hex(*bytes);
            if (sha != s.sha256) log.error("heraldry.sha256", where + ": content differs from the registry");
            if (auto [it, fresh] = by_hash.emplace(sha, id); !fresh && it->second != id)
                log.warn("heraldry.duplicate_image", where + ": same image as " + it->second);
            int w = 0, h = 0;
            if (options.decode) {
                std::string err;
                auto img = decode_image(path, err);
                if (!img) {
                    log.error("heraldry.unreadable", where + ": " + err);
                    continue;
                }
                w = img->width;
                h = img->height;
            } else if (!image_size(path, w, h)) {
                log.error("heraldry.unreadable", where + ": not a PNG or JPEG image");
                continue;
            }
            if (w != s.width || h != s.height)
                log.error("heraldry.size", where + ": " + std::to_string(w) + "x" + std::to_string(h) + " on disk, registry says " +
                                               std::to_string(s.width) + "x" + std::to_string(s.height));
        }
    }
    // One Wikidata item for several entities: the dataset cites an article about
    // something else (a union, a dynasty); its symbols cannot be matched safely.
    for (const auto& [item, ids] : by_item) {
        if (ids.size() < 2) continue;
        std::string list;
        for (const std::string& i : ids) list += (list.empty() ? "" : ", ") + i;
        log.warn("heraldry.shared_external_id", item + ": the same Wikidata item for " + list + " (association to review)");
        cov.suspicious += ids.size();
    }
    // Images on disk that no record names: left over from a rejected symbol, or misplaced.
    std::set<std::string> named;
    for (const auto& [id, rec] : registry.records)
        for (const Symbol& s : rec.symbols) named.insert(s.file);
    std::error_code ec;
    const fs::path assets = options.root / "assets/heraldry";
    for (fs::recursive_directory_iterator it(assets, ec), end; !ec && it != end; it.increment(ec)) {
        if (!it->is_regular_file()) continue;
        const std::string rel = fs::relative(it->path(), options.root, ec).generic_string();
        const std::string ext = it->path().extension().string();
        if ((ext == ".png" || ext == ".jpg") && !named.contains(rel)) log.warn("heraldry.orphan_file", rel + ": not in the registry");
    }
    return cov;
}

std::string coverage_report(const Registry& registry, const Coverage& c, const std::vector<std::string>& entities) {
    auto pct = [&](std::size_t n) {
        char b[16];
        std::snprintf(b, sizeof b, "%.1f%%", c.entities ? 100.0 * static_cast<double>(n) / static_cast<double>(c.entities) : 0.0);
        return std::string(b);
    };
    std::ostringstream o;
    o << "# Copertura araldica — scenario " << registry.start_date << "\n\n"
      << "Generato da `aeternum_heraldry check`. Non modificare a mano.\n\n"
      << "| | nazioni | % |\n|---|---:|---:|\n"
      << "| Nazioni dello scenario | " << c.entities << " | 100% |\n"
      << "| Con simbolo (candidato documentato) | " << c.with_symbol << " | " << pct(c.with_symbol) << " |\n"
      << "| — simbolo dello Stato | " << c.state_symbol << " | " << pct(c.state_symbol) << " |\n"
      << "| — solo simbolo della casa regnante | " << c.house_only << " | " << pct(c.house_only) << " |\n"
      << "| Verificate da una persona | " << c.verified << " | " << pct(c.verified) << " |\n"
      << "| Senza simbolo (segnaposto provvisorio) | " << c.missing << " | " << pct(c.missing) << " |\n\n"
      << "Certezza del simbolo principale: alta " << c.certainty_high << ", media " << c.certainty_medium << ", bassa "
      << c.certainty_low << ".\n\nImmagini: " << c.images << "; immagini esaminate e scartate: " << c.rejected << ".\n\n";
    o << "## Stato storico per il " << registry.start_date.substr(0, 4)
      << "\n\nDel simbolo principale di ogni nazione. I controlli automatici verificano file, identificativi, provenienza e licenze, "
         "non l'autenticità storica: solo una persona porta un simbolo a VERIFICATO_STORICAMENTE.\n\n"
         "| stato | significato | nazioni | % |\n|---|---|---:|---:|\n";
    for (const HistoricalStatus h : {HistoricalStatus::VerifiedHistorically, HistoricalStatus::DocumentedReconstruction, HistoricalStatus::UncertainPeriod,
                                     HistoricalStatus::Unverified, HistoricalStatus::Missing}) {
        const auto it = c.by_historical.find(std::string(to_string(h)));
        const std::size_t n = it == c.by_historical.end() ? 0 : it->second;
        o << "| " << to_string(h) << " | " << label_it(h) << " | " << n << " | " << pct(n) << " |\n";
    }
    o << "\nIdentificativi esterni: " << c.with_wikidata << " nazioni con un elemento Wikidata, " << c.flags_repository_matches
      << " con voci nel Flags Repository; associazioni da rivedere (stesso elemento per più nazioni): " << c.suspicious << ".\n\n";
    o << "## Licenze\n\n| licenza | immagini |\n|---|---:|\n";
    for (const auto& [l, n] : c.by_license) o << "| " << l << " | " << n << " |\n";
    o << "\n## Tipi\n\n| tipo | immagini |\n|---|---:|\n";
    for (const auto& [k, n] : c.by_kind) o << "| " << k << " | " << n << " |\n";
    o << "\n## Nazioni da verificare\n\nTutte le nazioni con simbolo sono *candidate*: il simbolo deve essere approvato da una "
         "persona prima di passare a *verified*.\n\n| id | nazione | simbolo principale | certezza | periodo |\n|---|---|---|---|---|\n";
    for (const std::string& id : entities) {
        const Record* r = registry.find(id);
        if (!r) continue;
        const Symbol* s = primary_symbol(*r);
        if (!s || s->status == Status::Verified) continue;
        o << "| " << id << " | " << r->name << " | " << label_it(s->kind) << " " << label_it(s->role) << " | " << to_string(s->certainty)
          << " | " << s->period << " |\n";
    }
    o << "\n## Nazioni senza simbolo\n\n| id | nazione | immagini scartate | motivo |\n|---|---|---:|---|\n";
    for (const std::string& id : entities) {
        const Record* r = registry.find(id);
        if (r && primary_symbol(*r)) continue;
        o << "| " << id << " | " << (r ? r->name : std::string("(nessun record)")) << " | " << (r ? r->rejected.size() : 0u) << " | "
          << (r ? r->missing_reason : std::string("nessun record")) << " |\n";
    }
    return o.str();
}

namespace {

struct InventoryRow {
    std::string entity, tag, official, display, wikidata, flags, file, kind, role, period, source, license, certainty, historical, review;
};

std::vector<InventoryRow> inventory_rows(const Registry& registry, const std::vector<NationInfo>& nations) {
    std::vector<InventoryRow> rows;
    for (const NationInfo& n : nations) {
        InventoryRow row;
        row.entity = n.entity;
        row.tag = n.tag;
        row.display = n.display_name;
        const Record* r = registry.find(n.entity);
        row.official = r ? r->name : std::string{};
        if (r) {
            row.wikidata = r->external.wikidata;
            for (const auto& f : r->external.flags_repository) row.flags += (row.flags.empty() ? "" : " ") + f.id + " (" + f.covers_start + ")";
        }
        const Symbol* s = r ? primary_symbol(*r) : nullptr;
        row.historical = std::string(to_string(r ? historical_status(*r) : HistoricalStatus::Missing));
        if (s && s->design == DesignType::AiOriginal) row.historical = "ORIGINALE_AETERNUM";  // Priority 2: never a historical status
        if (s) {
            row.file = s->file;
            row.kind = std::string(to_string(s->kind));
            row.role = std::string(to_string(s->role));
            row.period = !s->used_from.empty() || !s->used_to.empty() ? "uso " + s->used_from + "–" + s->used_to
                         : !s->attested_from.empty() || !s->attested_to.empty() ? "attestato " + s->attested_from + "–" + s->attested_to
                                                                              : s->period;
            row.source = s->source.from_original() ? "emblema originale AETERNUM (" + s->source.design_file + "); simbolo storico: " + r->missing_reason
                                                   : s->source.commons_title;
            row.license = s->source.license;
            row.certainty = std::string(to_string(s->certainty));
            row.review = std::string(to_string(s->status)) + " (" + s->reviewed_by + ")";
        } else {
            row.file = "segnaposto";
            row.period = r ? r->missing_reason : std::string("nessun record");
            row.review = "—";
        }
        rows.push_back(std::move(row));
    }
    return rows;
}

std::string cell(std::string s) {
    for (char& ch : s)
        if (ch == '|' || ch == '\n') ch = ' ';
    return s;
}

std::string csv(const std::string& s) {
    if (s.find_first_of(",\"\n") == std::string::npos) return s;
    std::string out = "\"";
    for (const char ch : s) out += ch == '"' ? std::string("\"\"") : std::string(1, ch);
    return out + "\"";
}

}  // namespace

std::string inventory_markdown(const Registry& registry, const std::vector<NationInfo>& nations) {
    std::ostringstream o;
    o << "# Inventario araldico — scenario " << registry.start_date << "\n\n"
      << "Generato da `aeternum_heraldry check --report`. Una riga per ogni nazione della campagna (" << nations.size()
      << "). Il simbolo è quello principale (scheda e mappa); «segnaposto» = nessun simbolo, con il motivo. "
         "Wikidata: elemento della voce citata dal dataset; Flags Repository: voci con lo stesso elemento e se il loro periodo comprende la data "
         "iniziale (yes, possible, no, unknown).\n\n"
      << "| id | sigla | nome ufficiale | nome visualizzato | Wikidata | Flags Repository | simbolo | tipo | ruolo | periodo | fonte | licenza | "
         "certezza | stato storico | revisione |\n|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|\n";
    for (const InventoryRow& r : inventory_rows(registry, nations))
        o << "| " << cell(r.entity) << " | " << cell(r.tag) << " | " << cell(r.official) << " | " << cell(r.display) << " | " << cell(r.wikidata) << " | "
          << cell(r.flags) << " | " << cell(r.file) << " | " << cell(r.kind) << " | " << cell(r.role) << " | " << cell(r.period) << " | "
          << cell(r.source) << " | " << cell(r.license) << " | " << cell(r.certainty) << " | " << cell(r.historical) << " | " << cell(r.review) << " |\n";
    return o.str();
}

std::string inventory_csv(const Registry& registry, const std::vector<NationInfo>& nations) {
    std::ostringstream o;
    o << "id,tag,official_name,display_name,wikidata,flags_repository,symbol,kind,role,period,source,license,certainty,historical_status,review\n";
    for (const InventoryRow& r : inventory_rows(registry, nations))
        o << csv(r.entity) << ',' << csv(r.tag) << ',' << csv(r.official) << ',' << csv(r.display) << ',' << csv(r.wikidata) << ',' << csv(r.flags) << ','
          << csv(r.file) << ',' << csv(r.kind) << ',' << csv(r.role) << ',' << csv(r.period) << ',' << csv(r.source) << ',' << csv(r.license) << ','
          << csv(r.certainty) << ',' << csv(r.historical) << ',' << csv(r.review) << '\n';
    return o.str();
}

}  // namespace aeternum::heraldry
