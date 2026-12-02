#pragma once
// Phase 2.2: interface strings from assets/localization/<lang>.json, with a fallback language, named placeholders
// ({name}) and a list of the keys asked for but missing (logged once, shown by the prototypes' checks).

#include <filesystem>
#include <map>
#include <set>
#include <string>

namespace ui22 {

class Strings {
public:
    // "" or the error. The fallback is read too (it for en, en for it).
    std::string load(const std::filesystem::path& dir, const std::string& lang);
    [[nodiscard]] std::string tr(const std::string& key, const std::map<std::string, std::string>& args = {}) const;
    [[nodiscard]] const std::string& lang() const { return lang_; }
    [[nodiscard]] const std::set<std::string>& missing() const { return missing_; }

private:
    std::string lang_;
    std::map<std::string, std::string> main_, fallback_;
    mutable std::set<std::string> missing_;
};

}  // namespace ui22
