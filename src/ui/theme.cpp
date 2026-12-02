#include "ui/theme.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>
#include <sstream>

#include <nlohmann/json.hpp>

namespace aeternum::ui {

bool parse_hex(std::string_view hex, Rgba& out) {
    if (hex.size() != 7 || hex[0] != '#') return false;
    unsigned v[3] = {};
    for (int c = 0; c < 3; ++c) {
        for (int k = 0; k < 2; ++k) {
            const char ch = hex[static_cast<std::size_t>(1 + c * 2 + k)];
            unsigned d = 0;
            if (ch >= '0' && ch <= '9') d = static_cast<unsigned>(ch - '0');
            else if (ch >= 'a' && ch <= 'f') d = static_cast<unsigned>(ch - 'a' + 10);
            else if (ch >= 'A' && ch <= 'F') d = static_cast<unsigned>(ch - 'A' + 10);
            else return false;
            v[c] = v[c] * 16 + d;
        }
    }
    out = Rgba{static_cast<std::uint8_t>(v[0]), static_cast<std::uint8_t>(v[1]), static_cast<std::uint8_t>(v[2]), 255};
    return true;
}

const std::vector<std::string>& Theme::required() {
    static const std::vector<std::string> tokens = {
        // colours
        "surface.primary", "surface.secondary", "surface.raised", "surface.sunken", "surface.overlay", "surface.document", "ink.document",
        "line.subtle", "accent.gold", "text.primary", "text.secondary", "text.disabled", "text.gold", "status.success", "status.danger",
        "status.warning", "status.info", "button.gold", "button.gold.hover", "button.gold.pressed", "button.secondary",
        "button.secondary.hover", "button.danger", "button.danger.hover", "button.disabled", "focus.ring",
        // type, space, sizes
        "font.xs", "font.sm", "font.md", "font.lg", "font.xl", "space.1", "space.2", "space.3", "space.4", "space.6", "space.8",
        "control.compact", "control.standard", "control.prominent", "icon.sm", "icon.md", "icon.lg", "border.hairline", "border.focus",
        "radius.control", "radius.panel", "radius.modal"};
    return tokens;
}

std::string Theme::load(const std::filesystem::path& tokens) {
    std::ifstream in(tokens, std::ios::binary);
    if (!in) return "cannot open " + tokens.generic_string();
    std::ostringstream text;
    text << in.rdbuf();
    return load_text(text.str(), tokens.generic_string());
}

std::string Theme::load_text(const std::string& json, const std::string& source) {
    std::map<std::string, Rgba, std::less<>> colors;
    std::map<std::string, float, std::less<>> sizes, lines;
    std::map<std::string, std::string, std::less<>> fonts;
    std::vector<float> steps;
    try {
        const nlohmann::json j = nlohmann::json::parse(json);
        for (const auto& [k, v] : j.at("color").items()) {
            Rgba c;
            if (!parse_hex(v.at("hex").get<std::string>(), c)) return source + ": colour " + k + " is not #RRGGBB";
            c.a = static_cast<std::uint8_t>(std::lround(255.0 * std::clamp(v.value("alpha", 1.0), 0.0, 1.0)));
            colors[k] = c;
        }
        for (const char* group : {"space", "size"}) {
            for (const auto& [k, v] : j.at(group).items()) sizes[k] = v.get<float>();
        }
        const auto& type = j.at("typography");
        for (const auto& [k, v] : type.at("size").items()) sizes[k] = v.get<float>();
        for (const auto& [k, v] : type.at("line_height").items()) lines[k] = v.get<float>();
        for (const auto& [k, v] : type.at("family").items()) fonts[k] = v.at("file").get<std::string>();
        if (j.contains("scale")) steps = j.at("scale").value("user_steps", std::vector<float>{});
        // References inside the file.
        if (j.contains("contrast_pairs")) {
            for (const auto& p : j.at("contrast_pairs")) {
                for (const char* side : {"fg", "bg"}) {
                    const std::string ref = p.at(side).get<std::string>();
                    if (!colors.contains(ref)) return source + ": contrast pair names the unknown colour " + ref;
                }
            }
        }
    } catch (const std::exception& e) {
        return source + ": " + e.what();
    }
    for (const std::string& t : required()) {
        if (!colors.contains(t) && !sizes.contains(t)) return source + ": missing token " + t;
    }
    for (const char* family : {"ui", "ui.semibold", "historic", "historic.caps"}) {
        if (!fonts.contains(family)) return source + ": missing typography family " + std::string(family);
    }
    colors_ = std::move(colors);
    sizes_ = std::move(sizes);
    line_heights_ = std::move(lines);
    fonts_ = std::move(fonts);
    scale_steps_ = std::move(steps);
    unknown_.clear();
    return {};
}

Rgba Theme::color(std::string_view token, float alpha) const {
    const auto it = colors_.find(token);
    if (it == colors_.end()) {
        if (unknown_.emplace(token).second) std::cerr << "AETERNUM: unknown colour token " << token << "\n";
        return Rgba{255, 0, 255, 255};
    }
    Rgba c = it->second;
    c.a = static_cast<std::uint8_t>(std::lround(static_cast<float>(c.a) * std::clamp(alpha, 0.0f, 1.0f)));
    return c;
}

float Theme::size(std::string_view token) const {
    const auto it = sizes_.find(token);
    if (it == sizes_.end()) {
        if (unknown_.emplace(token).second) std::cerr << "AETERNUM: unknown size token " << token << "\n";
        return 0;
    }
    return it->second;
}

bool Theme::has(std::string_view token) const { return colors_.contains(token) || sizes_.contains(token); }

float Theme::line_height(std::string_view kind) const {
    const auto it = line_heights_.find(kind);
    return it == line_heights_.end() ? 1.35f : it->second;
}

std::string Theme::font_file(std::string_view family) const {
    const auto it = fonts_.find(family);
    return it == fonts_.end() ? std::string() : it->second;
}

}  // namespace aeternum::ui
