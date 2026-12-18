#include "app/preferences.hpp"

#include <algorithm>
#include <fstream>
#include <sstream>
#include <system_error>

#include <nlohmann/json.hpp>

namespace aeternum::app {
namespace fs = std::filesystem;
using nlohmann::json;

const std::vector<WindowSize>& window_sizes() {
    static const std::vector<WindowSize> sizes{{1280, 720}, {1366, 768}, {1600, 900}, {1920, 1080}, {2560, 1440}};
    return sizes;
}

const std::vector<int>& autosave_choices() {
    static const std::vector<int> months{1, 3, 12, 60};
    return months;
}

const std::vector<int>& autosave_copy_choices() {
    static const std::vector<int> copies{2, 3, 4, 5, 6, 7, 8, 9, 10};
    return copies;
}

const std::vector<int>& ui_scale_choices() {
    static const std::vector<int> percent{85, 90, 95, 100, 105, 110, 115, 120, 130, 140, 150};
    return percent;
}

namespace {

bool one_of(const std::vector<int>& choices, int v) { return std::find(choices.begin(), choices.end(), v) != choices.end(); }

// The window must fit the interface at its smallest (docs/interface.md) and stay a real size.
constexpr int kMinWidth = 1024, kMinHeight = 600, kMaxWidth = 7680, kMaxHeight = 4320;

const json* member(const json& object, const char* section, const char* key) {
    const auto s = object.find(section);
    if (s == object.end() || !s->is_object()) return nullptr;
    const auto k = s->find(key);
    return k == s->end() ? nullptr : &*k;
}

void read_bool(const json& j, const char* section, const char* key, bool& out, std::vector<std::string>& warnings) {
    const json* v = member(j, section, key);
    if (!v) return;  // missing: the default, silently (an older file)
    if (v->is_boolean()) out = v->get<bool>();
    else warnings.push_back(std::string(section) + "." + key + ": non è vero o falso, uso il valore predefinito");
}

// An integer satisfying `valid`; anything else leaves the default.
template <class Valid>
void read_int(const json& j, const char* section, const char* key, int& out, Valid valid,
              std::vector<std::string>& warnings) {
    const json* v = member(j, section, key);
    if (!v) return;
    if (v->is_number_integer()) {
        const auto n = v->get<long long>();
        if (n >= -1'000'000 && n <= 1'000'000 && valid(static_cast<int>(n))) {
            out = static_cast<int>(n);
            return;
        }
    }
    warnings.push_back(std::string(section) + "." + key + ": valore non valido (" + v->dump() +
                       "), uso il valore predefinito");
}

}  // namespace

json to_json(const Preferences& p) {
    return json{
        {"schema", Preferences::kSchema},
        {"display", {{"fullscreen", p.fullscreen}, {"width", p.width}, {"height", p.height}, {"vsync", p.vsync}}},
        {"interface",
         {{"ui_scale_percent", p.ui_scale_percent},
          {"map_names", p.map_names},
          {"emblems", p.emblems},
          {"rivers", p.rivers},
          {"animations", p.animations}}},
        {"game", {{"autosave", p.autosave}, {"autosave_months", p.autosave_months}, {"autosave_copies", p.autosave_copies}}},
        {"audio",
         {{"master", p.volume_master},
          {"music", p.volume_music},
          {"ui", p.volume_ui},
          {"game", p.volume_game},
          {"ambient", p.volume_ambient},
          {"mute", p.mute},
          {"mute_music", p.mute_music},
          {"mute_effects", p.mute_effects}}},
    };
}

Preferences preferences_from_json(const json& j, std::vector<std::string>& warnings) {
    Preferences p;
    if (!j.is_object()) return p;
    read_bool(j, "display", "fullscreen", p.fullscreen, warnings);
    // Width and height go together: one invalid, both default, so the window keeps a meaningful shape.
    Preferences size;
    std::vector<std::string> size_warnings;
    read_int(j, "display", "width", size.width, [](int w) { return w >= kMinWidth && w <= kMaxWidth; }, size_warnings);
    read_int(j, "display", "height", size.height, [](int h) { return h >= kMinHeight && h <= kMaxHeight; },
             size_warnings);
    if (size_warnings.empty()) {
        p.width = size.width;
        p.height = size.height;
    } else {
        warnings.insert(warnings.end(), size_warnings.begin(), size_warnings.end());
    }
    read_bool(j, "display", "vsync", p.vsync, warnings);
    read_int(j, "interface", "ui_scale_percent", p.ui_scale_percent, [](int s) { return one_of(ui_scale_choices(), s); }, warnings);
    read_bool(j, "interface", "map_names", p.map_names, warnings);
    read_bool(j, "interface", "emblems", p.emblems, warnings);
    read_bool(j, "interface", "rivers", p.rivers, warnings);
    read_bool(j, "interface", "animations", p.animations, warnings);
    // A file of before 4.4 (no "autosave" key) had months 0 (off), 1, 6 or 12: 0 means off, 6 every 3 months, not errors.
    const json* months = member(j, "game", "autosave_months");
    if (months && !member(j, "game", "autosave") && (*months == 0 || *months == 6)) {
        p.autosave = *months != 0;
        if (*months == 6) p.autosave_months = 3;
    } else {
        read_int(j, "game", "autosave_months", p.autosave_months, [](int m) { return one_of(autosave_choices(), m); }, warnings);
    }
    read_bool(j, "game", "autosave", p.autosave, warnings);
    read_int(j, "game", "autosave_copies", p.autosave_copies, [](int c) { return one_of(autosave_copy_choices(), c); }, warnings);
    const auto percent = [](int v) { return v >= 0 && v <= 100; };
    read_int(j, "audio", "master", p.volume_master, percent, warnings);
    read_int(j, "audio", "music", p.volume_music, percent, warnings);
    read_int(j, "audio", "ui", p.volume_ui, percent, warnings);
    read_int(j, "audio", "game", p.volume_game, percent, warnings);
    read_int(j, "audio", "ambient", p.volume_ambient, percent, warnings);
    read_bool(j, "audio", "mute", p.mute, warnings);
    read_bool(j, "audio", "mute_music", p.mute_music, warnings);
    read_bool(j, "audio", "mute_effects", p.mute_effects, warnings);
    return p;
}

PrefsLoad load_preferences(const fs::path& file) {
    PrefsLoad out;
    std::error_code ec;
    if (!fs::exists(file, ec)) {
        out.status = ec ? PrefsStatus::Unreadable : PrefsStatus::Missing;
        if (ec) out.warnings.push_back("cartella delle preferenze non accessibile: " + ec.message());
        return out;
    }
    std::ifstream in(file, std::ios::binary);
    if (!in) {
        out.status = PrefsStatus::Unreadable;
        out.warnings.push_back("file delle preferenze non leggibile");
        return out;
    }
    std::stringstream text;
    text << in.rdbuf();
    in.close();
    const json j = json::parse(text.str(), nullptr, /*allow_exceptions=*/false);
    if (j.is_discarded() || !j.is_object()) {
        out.status = PrefsStatus::Damaged;
        out.warnings.push_back("file delle preferenze danneggiato: uso i valori predefiniti");
        // Kept aside for whoever wants to look at it; the next save writes a clean file.
        fs::path aside = file;
        aside += ".damaged";
        fs::remove(aside, ec);
        fs::rename(file, aside, ec);
        if (!ec) out.set_aside = aside;
        return out;
    }
    out.prefs = preferences_from_json(j, out.warnings);
    out.status = PrefsStatus::Loaded;
    const auto schema = j.find("schema");
    if (schema != j.end() && schema->is_number_integer() && schema->get<long long>() > Preferences::kSchema) {
        out.status = PrefsStatus::Newer;
        out.warnings.push_back("preferenze scritte da una versione più recente del gioco: non vengono sovrascritte");
    } else if (schema == j.end() || !schema->is_number_integer() || schema->get<long long>() < 1) {
        out.warnings.push_back("versione dello schema assente o non valida: letto come versione 1");
    }
    return out;
}

std::string save_preferences(const fs::path& file, const Preferences& prefs) {
    std::error_code ec;
    if (file.has_parent_path()) {
        fs::create_directories(file.parent_path(), ec);
        if (ec) return "cartella non disponibile: " + ec.message();
    }
    fs::path tmp = file;
    tmp += ".tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) return "impossibile scrivere " + tmp.filename().string();
        out << to_json(prefs).dump(2) << '\n';
        out.flush();
        if (!out) {
            out.close();
            fs::remove(tmp, ec);
            return "scrittura interrotta";
        }
    }
    fs::rename(tmp, file, ec);  // replaces the old file in one step
    if (ec) {
        std::error_code ignore;
        fs::remove(tmp, ignore);
        return "impossibile sostituire il file: " + ec.message();
    }
    return {};
}

}  // namespace aeternum::app
