#include "native/theme.hpp"

#include <cstdio>
#include <fstream>
#include <iostream>

#include <nlohmann/json.hpp>

namespace ui22::native {

std::string Theme::load(const std::filesystem::path& tokens) {
    std::ifstream in(tokens, std::ios::binary);
    if (!in) return "cannot open " + tokens.generic_string();
    try {
        const nlohmann::json j = nlohmann::json::parse(in);
        for (const auto& [k, v] : j.at("color").items()) {
            unsigned r = 0, g = 0, b = 0;
            std::sscanf(v.at("hex").get<std::string>().c_str(), "#%02x%02x%02x", &r, &g, &b);
            colors_[k] = render::Rgba{static_cast<std::uint8_t>(r), static_cast<std::uint8_t>(g), static_cast<std::uint8_t>(b),
                                      static_cast<std::uint8_t>(255.0 * v.value("alpha", 1.0))};
        }
        for (const char* group : {"space", "size"})
            for (const auto& [k, v] : j.at(group).items()) sizes_[k] = v.get<float>();
        for (const auto& [k, v] : j.at("typography").at("size").items()) sizes_[k] = v.get<float>();
    } catch (const std::exception& e) {
        return tokens.generic_string() + ": " + e.what();
    }
    return {};
}

render::Rgba Theme::color(const std::string& token, float alpha) const {
    auto it = colors_.find(token);
    if (it == colors_.end()) {
        std::cerr << "theme: unknown colour token " << token << "\n";
        return render::Rgba{255, 0, 255, 255};  // impossible to miss
    }
    render::Rgba c = it->second;
    c.a = static_cast<std::uint8_t>(static_cast<float>(c.a) * alpha);
    return c;
}

float Theme::size(const std::string& token) const {
    auto it = sizes_.find(token);
    if (it == sizes_.end()) {
        std::cerr << "theme: unknown size token " << token << "\n";
        return 0;
    }
    return it->second;
}

}  // namespace ui22::native
