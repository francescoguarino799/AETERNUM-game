#include "common/i18n.hpp"

#include <fstream>
#include <iostream>

#include <nlohmann/json.hpp>

namespace ui22 {

namespace {
std::string read(const std::filesystem::path& file, std::map<std::string, std::string>& out) {
    std::ifstream in(file, std::ios::binary);
    if (!in) return "cannot open " + file.generic_string();
    try {
        const nlohmann::json j = nlohmann::json::parse(in);
        out.clear();
        for (const auto& [k, v] : j.items())
            if (!k.empty() && k[0] != '$' && v.is_string()) out[k] = v.get<std::string>();
    } catch (const std::exception& e) {
        return file.generic_string() + ": " + e.what();
    }
    return {};
}
}  // namespace

std::string Strings::load(const std::filesystem::path& dir, const std::string& lang) {
    lang_ = lang;
    if (std::string e = read(dir / (lang + ".json"), main_); !e.empty()) return e;
    return read(dir / (lang == "it" ? "en.json" : "it.json"), fallback_);
}

std::string Strings::tr(const std::string& key, const std::map<std::string, std::string>& args) const {
    std::string s;
    if (auto it = main_.find(key); it != main_.end()) s = it->second;
    else if (auto f = fallback_.find(key); f != fallback_.end()) {
        if (missing_.insert(lang_ + ":" + key).second) std::cerr << "i18n: missing " << lang_ << " " << key << " (fallback used)\n";
        s = f->second;
    } else {
        if (missing_.insert(lang_ + ":" + key).second) std::cerr << "i18n: missing " << key << "\n";
        return "[" + key + "]";
    }
    for (const auto& [name, value] : args) {
        const std::string tag = "{" + name + "}";
        for (std::size_t at = s.find(tag); at != std::string::npos; at = s.find(tag, at + value.size())) s.replace(at, tag.size(), value);
    }
    return s;
}

}  // namespace ui22
