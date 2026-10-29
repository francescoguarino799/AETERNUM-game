#include "provinces/report.hpp"

#include <algorithm>
#include <cstdio>
#include <map>
#include <tuple>
#include <nlohmann/json.hpp>
#include <ostream>

namespace aeternum::provinces {

std::string_view to_string(Level level) {
    switch (level) {
        case Level::Error: return "error";
        case Level::Warning: return "warning";
        case Level::Review: return "review";
        case Level::Exception: return "exception";
    }
    return "?";
}

Issue& Report::add(Level level, std::string code, std::string set, std::string province, std::string message) {
    Issue issue;
    issue.level = level;
    issue.code = std::move(code);
    issue.set = std::move(set);
    issue.province = std::move(province);
    issue.message = std::move(message);
    issues_.push_back(std::move(issue));
    return issues_.back();
}

IssueInfo issue_info(std::string_view code) {
    struct Entry {
        std::string_view code;
        IssueInfo info;
    };
    // Specific codes first, then categories by prefix.
    static const Entry specific[] = {
        {"geometry.self_intersection", {"geometry", "edges of one ring cross: hand edit, spike or bad source", "move the vertices in the editor so the ring does not cross itself"}},
        {"geometry.ring_unclosed", {"geometry", "first and last position differ (serialization)", "repair --apply closes rings safely"}},
        {"geometry.duplicate_vertex", {"geometry", "the same vertex twice in a row", "repair --apply removes it (shape unchanged)"}},
        {"geometry.duplicate_segment", {"geometry", "the same edge appears twice in one province", "remove the repeated part or ring in the editor"}},
        {"geometry.orientation", {"geometry", "ring wound against the RFC 7946 convention", "repair --apply reorders it (shape unchanged)"}},
        {"geometry.spike", {"geometry", "zero-width spike (out and back to the same point)", "repair --apply removes it when the area does not change"}},
        {"coordinates.crs", {"coordinates", "the file declares a coordinate system other than WGS84 lon/lat", "convert the data to EPSG:4326 before importing"}},
        {"coordinates.projection_roundtrip", {"coordinates", "the map projection does not return the vertex it was given", "report it: this is a bug of the projection code"}},
        {"overlap.area", {"overlap", "two provinces claim the same land", "move the shared border so that it is drawn once"}},
        {"overlap.duplicate", {"duplicate", "one province is (almost) the other: duplicated feature or id", "retire one of them (aeternum_provinces retire)"}},
        {"overlap.numeric", {"overlap", "overlap below the tolerance: rounding of shared vertices", "nothing to do unless it grows"}},
        {"duplicate.geometry", {"duplicate", "two provinces have exactly the same geometry", "retire the copy; keep the id that other data uses"}},
        {"gap.land", {"gap", "land inside the set that no province covers", "assign the land to a neighbour with the editor"}},
        {"gap.sliver", {"gap", "thin gap along a border or coast: different source precision", "snap the border to the neighbour; harmless at map scale"}},
        {"gap.island", {"gap", "a whole island without province", "add it as a part of the nearest province or as a new province"}},
        {"gap.lake", {"gap", "the gap lies in a lake: not missing land", "nothing to do"}},
        {"gap.unclassified", {"gap", "could not tell whether this is missing land", "look at it in the diagnostics map mode"}},
        {"border.not_coincident", {"border", "the two provinces run side by side without sharing vertices", "snap one border onto the other (Alt-drag in the editor moves one side only)"}},
        {"border.near_vertex", {"border", "vertices of neighbours a few metres apart instead of shared", "snap them together in the editor"}},
        {"multipart.distant_fragment", {"multipart", "a tiny part far from the rest of the province", "check whether the fragment belongs to a neighbour"}},
        {"multipart.parts_touch", {"multipart", "two parts of one province share an edge: they should be one polygon", "repair merges nothing automatically: join them in the editor"}},
        {"graph.unknown_id", {"graph", "an adjacency refers to an id that does not exist", "fix the link in set.json or the saved graph"}},
        {"graph.asymmetric", {"graph", "A borders B but B does not border A", "re-import the map (aeternum_import)"}},
        {"graph.mismatch", {"graph", "the saved adjacency differs from the one the geometries give", "re-import the map or regenerate the graph"}},
        {"graph.duplicate", {"graph", "the same adjacency is listed twice", "remove the duplicate"}},
        {"render.missing", {"render", "a province is not in the imported map", "run aeternum_import"}},
        {"render.area_mismatch", {"render", "the drawn shape differs from the saved one (repair at import or stale map)", "run aeternum_import; if it persists, check the import report"}},
        {"render.stale", {"render", "the imported map is older than the province files", "run aeternum_import"}},
        {"repair.rejected", {"repair", "an automatic repair would change area or shape", "fix it by hand; the finding stays for manual review"}},
        {"sea.overlap", {"sea", "two sea zones claim the same water", "regenerate the zones (generate --set mari) or fix the edited zone"}},
        {"sea.overlap_numeric", {"sea", "overlap below the tolerance: rounding along a shared boundary", "nothing to do unless it grows"}},
        {"sea.on_land", {"sea", "part of a sea zone lies on land (an island swallowed by the zone)", "regenerate, or cut the island out of the zone in the editor"}},
        {"sea.gap", {"sea", "water that belongs to no sea zone", "regenerate the zones; if the water is enclosed, it is not sea"}},
        {"sea.isolated", {"sea", "a sea zone without navigable passage", "declare it isolated in set.json (with a reason) or fix its boundary"}},
        {"sea.unreachable", {"sea", "a group of sea zones not connected to the world ocean", "check the straits around it at 1:10m"}},
        {"sea.point_contact", {"sea", "two zones touch at a point or along less than 1 km: not a passage", "nothing to do unless a passage is expected there"}},
        {"sea.passage_on_land", {"sea", "the point of a passage lies on land", "regenerate the zones; report it if it persists"}},
        {"sea.strait_on_land", {"sea", "the strait's position is on land at 1:10m", "move the point into the water of the strait"}},
        {"sea.strait_not_connected", {"sea", "the zones of a strait share no passage", "fix the zones listed by the strait or the zone boundaries"}},
        {"sea.strait_far", {"sea", "the strait's point is far from the passage between its zones", "check that the strait connects the right zones"}},
        {"sea.strait_width_unknown", {"sea", "the shores of the strait were not found", "check the position of the strait"}},
        {"sea.graph_missing", {"sea", "navigation.json is missing", "run aeternum_provinces navigation --write"}},
        {"sea.graph_mismatch", {"sea", "navigation.json differs from what the geometries give", "run aeternum_provinces navigation --write"}},
        {"sea.coast_mismatch", {"sea", "saved coasts differ from what the geometries give", "run aeternum_provinces navigation --write"}},
    };
    for (const Entry& e : specific) {
        if (e.code == code) return e.info;
    }
    static const Entry prefixes[] = {
        {"geometry.", {"geometry", "invalid polygon structure", "fix the ring in the editor"}},
        {"coverage.", {"coverage", "province outside the expected land or the set extent", "compare with the land reference and correct the border"}},
        {"relations.", {"overlap", "provinces of the same partition overlap", "move the shared border"}},
        {"adjacency.", {"adjacency", "border or contact needing a decision", "declare a link in set.json or adjust the border"}},
        {"links.", {"adjacency", "declared link inconsistent with the geometry", "fix the link in set.json"}},
        {"schema.", {"schema", "file structure or required field", "fix the file"}},
        {"metadata.", {"metadata", "metadata inconsistent with the history", "use the tools instead of hand edits"}},
        {"revision.", {"revision", "review history inconsistent with the geometry", "record the edit or the review with the tools"}},
        {"geometry_", {"geometry", "", ""}},
        {"sources.", {"sources", "provenance of the geometry", "cite a registered source"}},
        {"lineage.", {"lineage", "retired ids and successors", "fix predecessors / successors"}},
        {"id.", {"schema", "id reused or invalid", "give the province a new id"}},
        {"seed.", {"schema", "draft seed", "move or remove the seed"}},
        {"kind.", {"schema", "zone type not supported yet", "nothing to do now"}},
        {"generate.", {"schema", "draft generation", "see the generation report"}},
        {"sea.", {"sea", "sea zone or navigation network", "see docs/seas.md"}},
    };
    for (const Entry& e : prefixes) {
        if (code.rfind(e.code, 0) == 0) return e.info;
    }
    return {"other", "", ""};
}

void Report::sort() {
    auto key = [](const Issue& i) {
        return std::make_tuple(i.set, i.province, i.code, i.at ? i.at->lon : 0.0, i.at ? i.at->lat : 0.0, i.other, i.polygon,
                               i.ring, i.vertex, i.message);
    };
    std::stable_sort(issues_.begin(), issues_.end(), [&](const Issue& a, const Issue& b) { return key(a) < key(b); });
}

void Report::apply_exceptions(const ProvinceSetDefinition& set) {
    for (Issue& issue : issues_) {
        if (issue.set != set.id || issue.level == Level::Exception) continue;
        for (const DocumentedException& e : set.exceptions) {
            if (e.code == issue.code && (e.province.empty() || e.province == issue.province)) {
                issue.level = Level::Exception;
                issue.message += " [documented exception: " + e.note + "]";
                break;
            }
        }
    }
}

std::size_t Report::count(Level level) const {
    std::size_t n = 0;
    for (const Issue& i : issues_) n += i.level == level ? 1u : 0u;
    return n;
}

std::size_t Report::count(const std::string& code) const {
    std::size_t n = 0;
    for (const Issue& i : issues_) n += i.code == code ? 1u : 0u;
    return n;
}

bool Report::has_issue(const std::string& code, const std::string& province) const {
    for (const Issue& i : issues_) {
        if (i.code == code && i.province == province) return true;
    }
    return false;
}

void Report::append(const Report& other) {
    issues_.insert(issues_.end(), other.issues_.begin(), other.issues_.end());
    lines_.insert(lines_.end(), other.lines_.begin(), other.lines_.end());
}

namespace {

std::string location(const Issue& i) {
    std::string out;
    if (i.polygon >= 0) out += " polygon " + std::to_string(i.polygon);
    if (i.ring >= 0) out += " ring " + std::to_string(i.ring);
    if (i.vertex >= 0) out += " vertex " + std::to_string(i.vertex);
    if (i.at) {
        char buffer[64];
        std::snprintf(buffer, sizeof buffer, " at [%.5f, %.5f]", i.at->lon, i.at->lat);
        out += buffer;
    }
    return out;
}

}  // namespace

void Report::write_text(std::ostream& out) const {
    for (const Issue& i : issues_) {
        out << to_string(i.level) << "  " << i.code << "  " << i.set << (i.province.empty() ? "" : "/" + i.province)
            << location(i) << ": " << i.message << "\n";
    }
    for (const std::string& line : lines_) out << line << "\n";
    out << count(Level::Error) << " errors, " << count(Level::Warning) << " warnings, " << count(Level::Review)
        << " for human review, " << count(Level::Exception) << " documented exceptions\n";
}

void Report::write_json(std::ostream& out) const {
    nlohmann::ordered_json root;
    root["errors"] = count(Level::Error);
    root["warnings"] = count(Level::Warning);
    root["review"] = count(Level::Review);
    root["exceptions"] = count(Level::Exception);
    nlohmann::ordered_json list = nlohmann::ordered_json::array();
    for (const Issue& i : issues_) {
        nlohmann::ordered_json j;
        j["level"] = std::string(to_string(i.level));
        j["code"] = i.code;
        j["set"] = i.set;
        j["province"] = i.province;
        j["message"] = i.message;
        if (i.at) j["at"] = {i.at->lon, i.at->lat};
        if (i.polygon >= 0) j["polygon"] = i.polygon;
        if (i.ring >= 0) j["ring"] = i.ring;
        if (i.vertex >= 0) j["vertex"] = i.vertex;
        if (!i.other.empty()) j["other"] = i.other;
        if (i.value) {
            j["value"] = *i.value;
            j["unit"] = i.unit;
        }
        const IssueInfo info = issue_info(i.code);
        j["category"] = std::string(info.category);
        if (!info.cause.empty()) j["cause"] = std::string(info.cause);
        if (!info.suggestion.empty()) j["suggestion"] = std::string(info.suggestion);
        list.push_back(j);
    }
    root["issues"] = list;
    root["summary"] = lines_;
    out << root.dump(2) << "\n";
}

void Report::write_markdown(std::ostream& out, const std::string& title,
                            const std::vector<std::pair<std::string, std::string>>& region_of) const {
    std::map<std::string, std::string> regions(region_of.begin(), region_of.end());
    out << "# " << title << "\n\n";
    out << "| Livello | Segnalazioni |\n|---|---|\n";
    out << "| errori bloccanti | " << count(Level::Error) << " |\n| avvisi | " << count(Level::Warning) << " |\n"
        << "| da verificare a mano | " << count(Level::Review) << " |\n| eccezioni documentate | " << count(Level::Exception) << " |\n\n";
    std::map<std::string, std::map<std::string, std::size_t>> by_category;  // category -> level -> count
    std::map<std::string, std::map<std::string, std::size_t>> by_region;
    for (const Issue& i : issues_) {
        by_category[std::string(issue_info(i.code).category)][std::string(to_string(i.level))]++;
        const auto it = regions.find(i.province);
        by_region[it != regions.end() ? it->second : (i.province.empty() ? std::string("(intero set)") : std::string("(senza regione)"))]
                 [std::string(to_string(i.level))]++;
    }
    out << "## Per categoria\n\n| Categoria | Errori | Avvisi | Da verificare | Eccezioni |\n|---|---|---|---|---|\n";
    for (auto& [c, m] : by_category) out << "| " << c << " | " << m["error"] << " | " << m["warning"] << " | " << m["review"] << " | " << m["exception"] << " |\n";
    if (!regions.empty()) {
        out << "\n## Per regione\n\n| Regione | Errori | Avvisi | Da verificare |\n|---|---|---|---|\n";
        for (auto& [r, m] : by_region) out << "| " << r << " | " << m["error"] << " | " << m["warning"] << " | " << m["review"] << " |\n";
    }
    for (const Level level : {Level::Error, Level::Warning, Level::Review, Level::Exception}) {
        if (count(level) == 0) continue;
        static const char* titles[] = {"Errori bloccanti", "Avvisi", "Da verificare a mano", "Eccezioni documentate"};
        out << "\n## " << titles[static_cast<int>(level)] << "\n\n| Codice | Provincia | Altra | Dove | Valore | Messaggio | Causa probabile | Suggerimento |\n|---|---|---|---|---|---|---|---|\n";
        std::size_t shown = 0;
        for (const Issue& i : issues_) {
            if (i.level != level) continue;
            if (++shown > 400) {
                out << "| … | | | | | altre " << (count(level) - 400) << " nel rapporto JSON | | |\n";
                break;
            }
            const IssueInfo info = issue_info(i.code);
            char value[48] = "";
            if (i.value) std::snprintf(value, sizeof value, "%.4g %s", *i.value, i.unit.c_str());
            std::string where = location(i);
            out << "| " << i.code << " | " << i.set << (i.province.empty() ? "" : "/" + i.province) << " | " << i.other << " | " << where
                << " | " << value << " | " << i.message << " | " << info.cause << " | " << info.suggestion << " |\n";
        }
    }
    if (!lines_.empty()) {
        out << "\n## Riepilogo\n\n";
        for (const std::string& line : lines_) out << "    " << line << "\n";
    }
}

void Report::write_github(std::ostream& out) const {
    for (const Issue& i : issues_) {
        if (i.level != Level::Error && i.level != Level::Warning && i.level != Level::Review) continue;
        out << (i.level == Level::Error ? "::error" : (i.level == Level::Warning ? "::warning" : "::notice"))
            << " title=" << i.code << "::" << i.set << (i.province.empty() ? "" : "/" + i.province) << location(i)
            << ": " << i.message << "\n";
    }
}

}  // namespace aeternum::provinces
