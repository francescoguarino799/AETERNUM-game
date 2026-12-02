#include "game/save_catalog.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <ctime>

#include "game/start_screen.hpp"  // fold_for_search

namespace aeternum::game {

namespace {

std::string lower_ascii(std::string s) {
    for (char& c : s)
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    return s;
}

// The code points of `s`, or nothing when it is not valid UTF-8.
std::optional<std::vector<char32_t>> decode_utf8(std::string_view s) {
    std::vector<char32_t> out;
    for (std::size_t i = 0; i < s.size();) {
        const auto b = static_cast<unsigned char>(s[i]);
        int n = 0;
        char32_t cp = 0;
        if (b < 0x80) n = 1, cp = b;
        else if ((b & 0xE0) == 0xC0) n = 2, cp = b & 0x1F;
        else if ((b & 0xF0) == 0xE0) n = 3, cp = b & 0x0F;
        else if ((b & 0xF8) == 0xF0) n = 4, cp = b & 0x07;
        else return std::nullopt;
        if (i + static_cast<std::size_t>(n) > s.size()) return std::nullopt;
        for (int k = 1; k < n; ++k) {
            const auto c = static_cast<unsigned char>(s[i + static_cast<std::size_t>(k)]);
            if ((c & 0xC0) != 0x80) return std::nullopt;
            cp = (cp << 6) | (c & 0x3F);
        }
        // Overlong forms and surrogates are not text.
        if ((n == 2 && cp < 0x80) || (n == 3 && cp < 0x800) || (n == 4 && (cp < 0x10000 || cp > 0x10FFFF)) || (cp >= 0xD800 && cp <= 0xDFFF))
            return std::nullopt;
        out.push_back(cp);
        i += static_cast<std::size_t>(n);
    }
    return out;
}

bool is_reserved_device(std::string_view name) {
    // Windows refuses these names as files, with or without an extension.
    std::string stem = lower_ascii(std::string(name.substr(0, name.find('.'))));
    while (!stem.empty() && stem.back() == ' ') stem.pop_back();
    static const std::array<const char*, 4> plain{"con", "prn", "aux", "nul"};
    for (const char* r : plain)
        if (stem == r) return true;
    return stem.size() == 4 && (stem.starts_with("com") || stem.starts_with("lpt")) && stem[3] >= '1' && stem[3] <= '9';
}

std::string file_stem_utf8(const std::filesystem::path& p) { return utf8_path(p.stem()); }

}  // namespace

SaveKind save_kind(const sim::SaveMeta& meta) {
    if (meta.kind == "auto") return SaveKind::Auto;
    if (meta.kind == "quick") return SaveKind::Quick;
    if (meta.kind == "script") return SaveKind::Script;
    return SaveKind::Manual;
}

const char* save_kind_label(SaveKind kind) {
    switch (kind) {
        case SaveKind::Manual: return "manuale";
        case SaveKind::Auto: return "automatico";
        case SaveKind::Quick: return "rapido";
        case SaveKind::Script: return "di prova";
    }
    return "manuale";
}

const char* save_kind_id(SaveKind kind) {
    switch (kind) {
        case SaveKind::Manual: return "manual";
        case SaveKind::Auto: return "auto";
        case SaveKind::Quick: return "quick";
        case SaveKind::Script: return "script";
    }
    return "manual";
}

NameCheck check_save_name(std::string_view text) {
    NameCheck out;
    std::size_t a = 0, b = text.size();
    while (a < b && (text[a] == ' ' || text[a] == '\t')) ++a;
    while (b > a && (text[b - 1] == ' ' || text[b - 1] == '\t')) --b;
    const std::string name(text.substr(a, b - a));
    out.name = name;
    if (name.empty()) {
        out.reason = "Il nome è vuoto: scrivi un nome per il salvataggio.";
        return out;
    }
    const auto cps = decode_utf8(name);
    if (!cps) {
        out.reason = "Il nome contiene caratteri non validi.";
        return out;
    }
    if (cps->size() > kMaxSaveNameChars) {
        out.reason = "Il nome è troppo lungo: al massimo " + std::to_string(kMaxSaveNameChars) + " caratteri.";
        return out;
    }
    for (const char32_t c : *cps) {
        if (c < 0x20 || c == 0x7F || (c >= 0x80 && c < 0xA0)) {
            out.reason = "Il nome contiene caratteri di controllo.";
            return out;
        }
        if (c == '/' || c == '\\') {
            out.reason = "Il nome non può contenere / o \\, che separano le cartelle.";
            return out;
        }
        if (c == '<' || c == '>' || c == ':' || c == '"' || c == '|' || c == '?' || c == '*') {
            out.reason = std::string("Il nome non può contenere il carattere «") + static_cast<char>(c) + "».";
            return out;
        }
    }
    if (name.front() == '.') {
        out.reason = "Il nome non può cominciare con un punto.";
        return out;
    }
    if (name.back() == '.') {
        out.reason = "Il nome non può finire con un punto.";
        return out;
    }
    if (is_reserved_device(name)) {
        out.reason = "«" + name + "» è un nome riservato dal sistema operativo.";
        return out;
    }
    const std::string low = lower_ascii(name);
    if (low == "autosave" || low.starts_with("autosave-") || low == "quicksave") {
        out.reason = "Questo nome è riservato ai salvataggi automatici e rapidi.";
        return out;
    }
    out.ok = true;
    return out;
}

std::filesystem::path save_path(const std::filesystem::path& dir, const std::string& name) {
    const std::u8string u8(reinterpret_cast<const char8_t*>(name.data()), name.size());
    return dir / std::filesystem::path(u8 + u8".json");
}

std::string utf8_path(const std::filesystem::path& path) {
    const std::u8string s = path.generic_u8string();
    return std::string(s.begin(), s.end());
}

std::optional<std::size_t> find_save_named(const std::vector<sim::SaveInfo>& saves, const std::string& name) {
    const std::string want = lower_ascii(name + ".json");
    for (std::size_t i = 0; i < saves.size(); ++i)
        if (lower_ascii(utf8_path(saves[i].path.filename())) == want) return i;
    return std::nullopt;
}

std::string suggest_save_name(const std::string& player_name, const std::string& game_date) {
    std::string base = player_name.empty() ? std::string("Osservatore") : player_name;
    std::string out = base + " " + game_date;
    // Never suggest a name that would be refused (a scenario's name with a forbidden sign, an overlong state name).
    NameCheck c = check_save_name(out);
    if (c.ok) return c.name;
    std::string clean;
    for (const char ch : out) clean += (ch == '/' || ch == '\\' || ch == ':' || ch == '*' || ch == '?' || ch == '"' || ch == '<' || ch == '>' || ch == '|') ? '-' : ch;
    c = check_save_name(clean);
    return c.ok ? c.name : std::string("Partita ") + game_date;
}

std::vector<std::size_t> arrange_saves(const std::vector<sim::SaveInfo>& saves, const SaveQuery& query) {
    const std::string needle = fold_for_search(query.text);
    std::vector<std::size_t> out;
    for (std::size_t i = 0; i < saves.size(); ++i) {
        const sim::SaveInfo& s = saves[i];
        if (s.loadable && query.filter != SaveFilter::All) {
            const bool automatic = save_kind(s.meta) == SaveKind::Auto;
            if ((query.filter == SaveFilter::Automatic) != automatic) continue;
        }
        if (!needle.empty()) {
            const std::string hay = fold_for_search(s.meta.name + " " + s.meta.player_name + " " + s.meta.player + " " + s.meta.scenario + " " +
                                                    utf8_path(s.path.filename()));
            if (hay.find(needle) == std::string::npos) continue;
        }
        out.push_back(i);
    }
    const auto newer = [&](std::size_t a, std::size_t b) {
        return saves[a].meta.saved_at != saves[b].meta.saved_at ? saves[a].meta.saved_at > saves[b].meta.saved_at : saves[a].path < saves[b].path;
    };
    std::stable_sort(out.begin(), out.end(), [&](std::size_t a, std::size_t b) {
        const sim::SaveInfo &x = saves[a], &y = saves[b];
        if (x.loadable != y.loadable) return x.loadable;  // the problems after the saves that open
        switch (query.sort) {
            case SaveSort::Scenario:
                if (x.meta.scenario != y.meta.scenario) return x.meta.scenario < y.meta.scenario;
                break;
            case SaveSort::Nation: {
                const std::string nx = fold_for_search(x.meta.player_name), ny = fold_for_search(y.meta.player_name);
                if (nx != ny) return nx < ny;
                break;
            }
            case SaveSort::Newest: break;
        }
        return newer(a, b);
    });
    return out;
}

std::optional<std::size_t> continue_save(const std::vector<sim::SaveInfo>& saves) {
    std::optional<std::size_t> best;
    for (std::size_t i = 0; i < saves.size(); ++i) {
        if (!saves[i].loadable) continue;
        if (!best || saves[i].meta.saved_at > saves[*best].meta.saved_at) best = i;
    }
    return best;
}

std::string autosave_file(const std::vector<sim::SaveInfo>& saves, int slots) {
    std::string oldest;
    std::string oldest_time;
    for (int n = 1; n <= slots; ++n) {
        const std::string file = "autosave-" + std::to_string(n) + ".json";
        const sim::SaveInfo* found = nullptr;
        for (const sim::SaveInfo& s : saves)
            if (lower_ascii(utf8_path(s.path.filename())) == file) found = &s;
        if (!found) return file;           // a free slot first
        if (!found->loadable) continue;    // a file that cannot be loaded is never overwritten
        if (oldest.empty() || found->meta.saved_at < oldest_time) oldest = file, oldest_time = found->meta.saved_at;
    }
    return oldest;
}

std::string save_title(const sim::SaveInfo& save) {
    if (!save.meta.name.empty()) return save.meta.name;
    if (save.loadable) {
        switch (save_kind(save.meta)) {
            case SaveKind::Auto: return "Salvataggio automatico";
            case SaveKind::Quick: return "Salvataggio rapido";
            default: break;
        }
    }
    return file_stem_utf8(save.path);
}

std::string format_play_time(std::int64_t seconds) {
    if (seconds < 0) return "";
    if (seconds < 60) return "meno di un minuto";
    const std::int64_t minutes = seconds / 60;
    if (minutes < 60) return std::to_string(minutes) + " min";
    char b[32];
    std::snprintf(b, sizeof b, "%lld h %02lld min", static_cast<long long>(minutes / 60), static_cast<long long>(minutes % 60));
    return b;
}

std::string local_time_label(const std::string& iso_utc) {
    int y = 0, mo = 0, d = 0, h = 0, mi = 0, s = 0;
    if (std::sscanf(iso_utc.c_str(), "%d-%d-%dT%d:%d:%dZ", &y, &mo, &d, &h, &mi, &s) != 6) return iso_utc;
    std::tm tm{};
    tm.tm_year = y - 1900, tm.tm_mon = mo - 1, tm.tm_mday = d, tm.tm_hour = h, tm.tm_min = mi, tm.tm_sec = s;
#if defined(_WIN32)
    const std::time_t t = _mkgmtime(&tm);
#else
    const std::time_t t = timegm(&tm);
#endif
    if (t == static_cast<std::time_t>(-1)) return iso_utc;
    std::tm local{};
#if defined(_WIN32)
    localtime_s(&local, &t);
#else
    localtime_r(&t, &local);
#endif
    char b[32];
    std::strftime(b, sizeof b, "%d/%m/%Y %H:%M", &local);
    return b;
}

}  // namespace aeternum::game
