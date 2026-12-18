#include "sources/vocabulary.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <iostream>
#include <nlohmann/json.hpp>
#include <set>

#include "sources/vocabulary_embedded.hpp"

namespace aeternum::sources {

using nlohmann::json;

const VocabularySet* Vocabulary::find(std::string_view set) const {
    const auto it = sets.find(std::string(set));
    return it == sets.end() ? nullptr : &it->second;
}

const VocabularySet* Vocabulary::values_of(std::string_view set) const {
    const VocabularySet* s = find(set);
    if (s != nullptr && !s->values_from.empty()) return find(s->values_from);
    return s;
}

const VocabularyValue* Vocabulary::value(std::string_view set, std::string_view id) const {
    const VocabularySet* s = values_of(set);
    if (s == nullptr) return nullptr;
    for (const VocabularyValue& v : s->values) {
        if (v.id == id) return &v;
    }
    return nullptr;
}

ValueCheck check_value(const Vocabulary& vocabulary, std::string_view set, std::string_view value) {
    const VocabularySet* s = vocabulary.values_of(set);
    if (s == nullptr) return {ValueStatus::Unknown, "no vocabulary '" + std::string(set) + "'"};
    for (const VocabularyValue& v : s->values) {
        if (v.id == value) {
            if (v.status == "deprecated") return {ValueStatus::Deprecated, v.notes};
            if (v.status == "replaced") {
                return {ValueStatus::Replaced, "write '" + v.replaced_by + "' (migration '" + v.migration + "')"};
            }
            return {ValueStatus::Active, ""};
        }
        for (const VocabularyAlias& a : v.aliases) {
            if (a.id == value) return {ValueStatus::Alias, "write '" + v.id + "' (migration '" + a.migration + "')"};
        }
    }
    for (const auto& [name, other] : vocabulary.sets) {
        if (&other == s || !other.values_from.empty()) continue;
        for (const VocabularyValue& v : other.values) {
            if (v.id == value) return {ValueStatus::Incompatible, "'" + std::string(value) + "' is a value of '" + name + "'"};
        }
    }
    return {ValueStatus::Unknown, ""};
}

namespace {

std::string text(const json& o, const char* key) {
    const auto it = o.find(key);
    return it != o.end() && it->is_string() ? it->get<std::string>() : std::string();
}

}  // namespace

std::optional<Vocabulary> parse_vocabulary(std::string_view source, std::string_view context, geo::IssueLog& log) {
    const std::string where(context);
    json root;
    try {
        root = json::parse(source);
    } catch (const json::exception& e) {
        log.error("vocabulary.json", where + ": " + e.what());
        return std::nullopt;
    }
    if (!root.is_object() || text(root, "schema") != kVocabularySchema) {
        log.error("vocabulary.schema", where + ": schema must be '" + std::string(kVocabularySchema) + "'");
        return std::nullopt;
    }
    Vocabulary vocabulary;
    vocabulary.catalog = text(root, "catalog");
    vocabulary.research_schema = text(root, "research_schema");
    if (root.contains("version") && root["version"].is_number_integer()) vocabulary.version = root["version"].get<int>();
    if (vocabulary.version < 1) log.error("vocabulary.version", where + ": 'version' is a positive integer");
    if (!root.contains("vocabularies") || !root["vocabularies"].is_object()) {
        log.error("vocabulary.schema", where + ": 'vocabularies' is required");
        return std::nullopt;
    }
    std::set<std::string> migrations;
    if (root.contains("migrations") && root["migrations"].is_array()) {
        for (const json& m : root["migrations"]) {
            const std::string id = text(m, "id");
            if (id.empty() || !migrations.insert(id).second) log.error("vocabulary.migration", where + ": migration id empty or repeated");
            if (text(m, "description").empty()) log.error("vocabulary.migration", where + ": migration '" + id + "' explains itself");
        }
    }
    for (const auto& [name, body] : root["vocabularies"].items()) {
        VocabularySet set;
        set.name = name;
        set.description = text(body, "description");
        set.values_from = text(body, "values_from");
        const std::string at = where + " vocabulary '" + name + "'";
        if (set.description.empty()) log.error("vocabulary.incomplete", at + ": no description");
        std::set<std::string> ids;
        for (const json& item : body.value("values", json::array())) {
            VocabularyValue v;
            v.id = text(item, "id");
            v.label = text(item, "label");
            v.definition = text(item, "definition");
            v.since = text(item, "since");
            v.status = text(item, "status");
            v.replaced_by = text(item, "replaced_by");
            v.migration = text(item, "migration");
            v.notes = text(item, "notes");
            if (item.contains("political") && item["political"].is_boolean()) v.political = item["political"].get<bool>();
            for (const json& a : item.value("aliases", json::array())) v.aliases.push_back({text(a, "id"), text(a, "migration")});
            const std::string vat = at + " value '" + v.id + "'";
            if (v.id.empty() || v.label.empty() || v.definition.empty() || v.since.empty()) {
                log.error("vocabulary.incomplete", vat + ": id, label, definition and since are required");
            }
            if (!ids.insert(v.id).second) log.error("vocabulary.duplicate", vat + ": id defined twice");
            if (v.status != "active" && v.status != "deprecated" && v.status != "replaced") {
                log.error("vocabulary.status", vat + ": status is active, deprecated or replaced");
            }
            if (v.status == "replaced" && (v.replaced_by.empty() || !migrations.contains(v.migration))) {
                log.error("vocabulary.migration", vat + ": a replaced value names its successor and a declared migration");
            }
            if (v.status == "deprecated" && v.notes.empty()) log.error("vocabulary.incomplete", vat + ": a deprecation is explained in 'notes'");
            for (const VocabularyAlias& a : v.aliases) {
                if (a.id.empty() || !migrations.contains(a.migration)) {
                    log.error("vocabulary.migration", vat + ": alias '" + a.id + "' needs a declared migration");
                }
            }
            set.values.push_back(std::move(v));
        }
        for (const VocabularyValue& v : set.values) {
            for (const VocabularyAlias& a : v.aliases) {
                if (ids.contains(a.id)) log.error("vocabulary.duplicate", at + ": alias '" + a.id + "' is also a value");
            }
            if (v.status == "replaced") {
                const auto next = std::find_if(set.values.begin(), set.values.end(),
                                               [&v](const VocabularyValue& x) { return x.id == v.replaced_by; });
                if (next == set.values.end() || next->status != "active") {
                    log.error("vocabulary.migration", at + " value '" + v.id + "': successor '" + v.replaced_by + "' is not an active value");
                }
            }
        }
        vocabulary.sets.emplace(name, std::move(set));
    }
    for (const auto& [name, set] : vocabulary.sets) {
        if (!set.values_from.empty() && vocabulary.find(set.values_from) == nullptr) {
            log.error("vocabulary.schema", where + " vocabulary '" + name + "': values_from '" + set.values_from + "' does not exist");
        }
    }
    return vocabulary;
}

const Vocabulary& default_vocabulary() {
    static const Vocabulary vocabulary = [] {
        geo::IssueLog log;
        const std::string_view text(reinterpret_cast<const char*>(detail::kEmbeddedVocabulary), detail::kEmbeddedVocabularySize);
        std::optional<Vocabulary> parsed = parse_vocabulary(text, "embedded vocabulary", log);
        if (!parsed || log.has_errors()) {
            // The manifest is checked by the tests; a broken build must not validate anything.
            for (const auto& issue : log.items()) std::cerr << issue.code << ": " << issue.message << "\n";
            std::abort();
        }
        return *parsed;
    }();
    return vocabulary;
}

}  // namespace aeternum::sources
