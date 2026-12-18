#pragma once
// Phase 5.3B: the versioned catalogue of the values allowed by the model of
// political organisations (data/history/vocabulary/political_organizations.json,
// docs/history/POLITICAL_ORGANIZATIONS_ENUMERATIONS.md).
//
// The JSON manifest is the single source: the build embeds it in the validator,
// so the rules and the documented catalogue cannot drift apart. Ids are stable:
// never reused, never renumbered; a deprecated value stays readable, an alias or
// a replaced value is reported with its declared migration, never converted.

#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "geo/issues.hpp"

namespace aeternum::sources {

inline constexpr std::string_view kVocabularySchema = "aeternum-vocabulary/1";

struct VocabularyAlias {
    std::string id;         // the old spelling, never accepted as is
    std::string migration;  // the declared migration that maps it
};

struct VocabularyValue {
    std::string id;
    std::string label;       // display name (Italian)
    std::string definition;
    std::string since;       // phase that introduced it, e.g. "5.3"
    std::string status;      // active | deprecated | replaced
    std::string replaced_by;  // replaced: the value to use
    std::string migration;    // replaced: the migration that maps it
    std::vector<VocabularyAlias> aliases;
    std::optional<bool> political;  // entity_kind only: may carry political characteristics
    std::string notes;
};

struct VocabularySet {
    std::string name;
    std::string description;
    std::string values_from;  // takes the values of another set (institution -> competence)
    std::vector<VocabularyValue> values;
};

struct Vocabulary {
    std::string catalog;
    int version = 0;
    std::string research_schema;
    std::map<std::string, VocabularySet> sets;

    [[nodiscard]] const VocabularySet* find(std::string_view set) const;
    // The set whose values are used (follows values_from).
    [[nodiscard]] const VocabularySet* values_of(std::string_view set) const;
    [[nodiscard]] const VocabularyValue* value(std::string_view set, std::string_view id) const;
};

enum class ValueStatus {
    Active,        // valid
    Deprecated,    // still readable: a warning
    Replaced,      // replaced by an explicit migration: an error naming the new value
    Alias,         // an alias of another value: an error naming the value (no silent conversion)
    Incompatible,  // a value of another vocabulary
    Unknown,       // not in the catalogue: never accepted, never added automatically
};

struct ValueCheck {
    ValueStatus status = ValueStatus::Unknown;
    std::string hint;  // what to write instead, or where the value belongs
};

[[nodiscard]] ValueCheck check_value(const Vocabulary& vocabulary, std::string_view set, std::string_view value);

[[nodiscard]] std::optional<Vocabulary> parse_vocabulary(std::string_view text, std::string_view context, geo::IssueLog& log);

// The catalogue embedded at build time from the manifest.
[[nodiscard]] const Vocabulary& default_vocabulary();

}  // namespace aeternum::sources
