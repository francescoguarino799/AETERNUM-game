#include "game/save_catalog.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <thread>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>  // CreateFileW: the lock between processes
#else
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#endif

#include "game/start_screen.hpp"  // fold_for_search

namespace aeternum::game {

namespace {

std::string lower_ascii(std::string s) {
    for (char& c : s)
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    return s;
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
            const std::string hay = fold_for_search(s.meta.name + " " + s.meta.campaign.name + " " + s.meta.player_name + " " + s.meta.player + " " + s.meta.scenario + " " +
                                                    utf8_path(s.path.filename()));
            if (hay.find(needle) == std::string::npos) continue;
        }
        out.push_back(i);
    }
    const auto newer = [&](std::size_t a, std::size_t b) {
        if (saves[a].modified != saves[b].modified) return saves[a].modified > saves[b].modified;  // phase 4.3: the file's time first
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
            case SaveSort::Name: {
                const std::string nx = fold_for_search(save_title(x)), ny = fold_for_search(save_title(y));
                if (nx != ny) return nx < ny;
                break;
            }
            case SaveSort::GameDate:  // ISO dates compare as text; "" (not said) after every date
                if (x.meta.game_date != y.meta.game_date) return y.meta.game_date.empty() || (!x.meta.game_date.empty() && x.meta.game_date > y.meta.game_date);
                break;
            case SaveSort::Size:
                if (x.bytes != y.bytes) return x.bytes > y.bytes;
                break;
            case SaveSort::Newest: break;
        }
        return newer(a, b);
    });
    return out;
}

Compatibility save_compatibility(const sim::SaveInfo& save) {
    Compatibility c;
    const int written = save.loadable ? (save.meta.migrated_from != 0 ? save.meta.migrated_from : save.meta.format) : save.meta.format;
    c.format = written;
    if (save.checking) {  // phase 4.4: the catalog reads it on another thread
        c.status = SaveStatus::Checking;
        c.label = "Verifica in corso";
        c.detail = "Il file viene letto e controllato; si potrà caricare appena la verifica è conclusa.";
        return c;
    }
    if (!save.loadable) {
        const bool unsupported = save.kind == sim::SaveProblem::NewerFormat || save.kind == sim::SaveProblem::UnknownFormat || save.kind == sim::SaveProblem::MissingScenario;
        c.status = unsupported ? SaveStatus::Unsupported : SaveStatus::Invalid;
        c.label = save.kind == sim::SaveProblem::MissingScenario ? "Scenario non disponibile" : unsupported ? "Formato non supportato" : "File non valido o corrotto";
        if (save.kind == sim::SaveProblem::NewerFormat)
            c.detail = "Scritto da una versione più recente di AETERNUM" + (written > 0 ? " (formato " + std::to_string(written) + ")" : std::string()) +
                       ": per aprirlo serve una versione più recente del gioco. Il file non viene modificato.";
        else
            c.detail = save.problem + ". Il file non viene modificato.";
        return c;
    }
    if (written >= sim::kSaveFormat) {
        c.status = SaveStatus::Current;
        c.label = "Compatibile";
        c.detail = "Formato " + std::to_string(written) + ", quello di questa versione: si carica così com'è.";
        return c;
    }
    for (const sim::SaveMigration& m : sim::save_migrations())
        if (m.from >= written && m.may_warn) c.warnings.push_back(m.what);
    c.status = c.warnings.empty() ? SaveStatus::Migrated : SaveStatus::Warnings;
    c.label = c.warnings.empty() ? "Compatibile con migrazione" : "Compatibile con avvisi";
    c.detail = "Formato " + std::to_string(written) + ": viene convertito in memoria al formato " + std::to_string(sim::kSaveFormat) +
               " durante il caricamento. Il file non viene modificato.";
    return c;
}

bool delete_save(const std::filesystem::path& dir, const std::filesystem::path& file, std::string& error) {
    namespace fs = std::filesystem;
    const std::string shown = "«" + utf8_path(file.filename()) + "»";
    std::error_code ec;
    const fs::file_status st = fs::symlink_status(file, ec);
    if (ec || !fs::exists(st)) {
        error = "il file " + shown + " non esiste più nella cartella dei salvataggi";
        return false;
    }
    if (fs::is_symlink(st)) {
        error = shown + " è un collegamento, non un salvataggio: non viene eliminato";
        return false;
    }
    if (fs::is_directory(st)) {
        error = shown + " è una cartella, non un salvataggio: non viene eliminata";
        return false;
    }
    if (!fs::is_regular_file(st) || file.extension() != ".json") {
        error = shown + " non è un file di salvataggio: non viene eliminato";
        return false;
    }
    // The folder and the file's own folder, both resolved (links, "..", case of the drive): the same folder or nothing.
    const fs::path folder = fs::canonical(dir, ec);
    if (ec) {
        error = "la cartella dei salvataggi non è accessibile: niente è stato eliminato";
        return false;
    }
    const fs::path parent = fs::canonical(file, ec).parent_path();
    if (ec || parent != folder) {
        error = shown + " non è nella cartella dei salvataggi: non viene eliminato";
        return false;
    }
    if (!fs::remove(file, ec) || ec) {
        error = "impossibile eliminare " + shown + (ec ? " (" + ec.message() + ")" : std::string()) + ": il file è rimasto com'era";
        return false;
    }
    return true;
}

std::string size_label(std::uintmax_t bytes) {
    char b[32];
    if (bytes >= 1024 * 1024) std::snprintf(b, sizeof b, "%.1f MB", static_cast<double>(bytes) / (1024.0 * 1024.0));
    else if (bytes >= 1024) std::snprintf(b, sizeof b, "%llu KB", static_cast<unsigned long long>((bytes + 512) / 1024));
    else std::snprintf(b, sizeof b, "%llu byte", static_cast<unsigned long long>(bytes));
    std::string s = b;
    if (const auto dot = s.find('.'); dot != std::string::npos) s[dot] = ',';  // Italian decimal comma
    return s;
}

std::optional<std::size_t> continue_save(const std::vector<sim::SaveInfo>& saves) {
    std::optional<std::size_t> best;
    for (std::size_t i = 0; i < saves.size(); ++i) {
        if (!saves[i].loadable) continue;
        if (!best || saves[i].meta.saved_at > saves[*best].meta.saved_at) best = i;
    }
    return best;
}

std::string save_title(const sim::SaveInfo& save) {
    // Phase 4.9: a file that does not load is shown by its own name: the name written inside it is not to be trusted (three
    // damaged copies of one save were three rows called alike).
    if (!save.loadable && !save.checking) return file_stem_utf8(save.path);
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


std::uint64_t file_stamp(const std::filesystem::path& p) {
    std::error_code ec;
    const auto time = std::filesystem::last_write_time(p, ec);
    const std::uint64_t t = ec ? 0 : static_cast<std::uint64_t>(time.time_since_epoch().count());
    const std::uint64_t size = std::filesystem::file_size(p, ec);
    return (t * 1315423911ull) ^ (ec ? 0 : size);
}

FileVersion file_version(const std::filesystem::path& p) {
    FileVersion v;
    std::error_code ec;
    if (!std::filesystem::exists(p, ec) || ec) return v;
    v.exists = true;
    std::ifstream in(p, std::ios::binary);
    if (!in) {
        v.readable = false;
        return v;
    }
    std::uint64_t h = 1469598103934665603ull;  // FNV-1a 64
    std::vector<char> buf(1 << 20);
    while (in) {
        in.read(buf.data(), static_cast<std::streamsize>(buf.size()));
        const std::streamsize n = in.gcount();
        for (std::streamsize i = 0; i < n; ++i) h = (h ^ static_cast<unsigned char>(buf[static_cast<std::size_t>(i)])) * 1099511628211ull;
        v.size += static_cast<std::uint64_t>(n);
    }
    if (in.bad()) v.readable = false;
    v.hash = h;
    return v;
}

bool save_unchanged(const std::filesystem::path& file, const FileVersion& expected, std::string& error) {
    const FileVersion now = file_version(file);
    if (now == expected && now.readable) return true;
    const std::string name = utf8_path(file.filename());
    error = !expected.exists ? "«" + name + "» è comparso nel frattempo (un'altra sessione del gioco?): non è stato sovrascritto"
            : !now.exists    ? "«" + name + "» è stato spostato o eliminato nel frattempo: non è stato ricreato"
            : !now.readable  ? "«" + name + "» non si può leggere per controllarlo: non è stato sovrascritto"
                             : "«" + name + "» è stato cambiato da un'altra sessione dopo che questa l'aveva letto o scritto: non è stato sovrascritto";
    return false;
}

ProcessLock::~ProcessLock() {
#ifdef _WIN32
    if (handle_ != -1) CloseHandle(reinterpret_cast<HANDLE>(handle_));
#else
    if (handle_ != -1) ::close(static_cast<int>(handle_));
#endif
}

std::unique_ptr<ProcessLock> ProcessLock::acquire(const std::filesystem::path& file, int wait_ms) {
    std::error_code ec;
    std::filesystem::create_directories(file.parent_path(), ec);
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(std::max(0, wait_ms));
    for (;;) {
#ifdef _WIN32
        // No sharing: a second open fails while this one lives; deleted when the last handle closes (also when the
        // process is killed: the system closes its handles).
        const HANDLE h = CreateFileW(file.c_str(), GENERIC_READ | GENERIC_WRITE | DELETE, 0, nullptr, OPEN_ALWAYS,
                                     FILE_ATTRIBUTE_HIDDEN | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
        if (h != INVALID_HANDLE_VALUE) {
            std::unique_ptr<ProcessLock> lock(new ProcessLock());
            lock->handle_ = reinterpret_cast<std::intptr_t>(h);
            return lock;
        }
        const DWORD e = GetLastError();
        if (e != ERROR_SHARING_VIOLATION && e != ERROR_ACCESS_DENIED) return nullptr;  // not a lock held: a folder that does not work
#else
        const int fd = ::open(file.c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0644);
        if (fd < 0) return nullptr;
        if (::flock(fd, LOCK_EX | LOCK_NB) == 0) {
            std::unique_ptr<ProcessLock> lock(new ProcessLock());
            lock->handle_ = fd;
            return lock;
        }
        ::close(fd);
#endif
        if (std::chrono::steady_clock::now() >= deadline) return nullptr;
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
}

bool write_save_guarded(const std::string& text, const std::filesystem::path& file, const std::optional<FileVersion>& expected, FileVersion& written,
                        std::string& error, int wait_ms) {
    // shortcut: only sessions of this game take the lock; a file changed by another program in the same instant is not
    // seen. Bounded wait: another session's write of the whole world takes about 2 s.
    const auto lock = ProcessLock::acquire(file.parent_path() / kWriteLockFile, wait_ms);
    if (!lock) {
        error = "la cartella dei salvataggi è occupata da un'altra sessione del gioco (o non è scrivibile): niente è stato scritto";
        return false;
    }
    if (expected && !save_unchanged(file, *expected, error)) return false;
    if (!sim::write_save_text(text, file, error)) return false;
    written = file_version(file);
    return true;
}

SaveScan::Pass SaveScan::list(const std::vector<std::filesystem::path>& dirs) {
    namespace fs = std::filesystem;
    Pass out;
    std::map<std::string, Entry> kept;
    for (const fs::path& dir : dirs) {
        std::error_code ec;
        for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
            const fs::path p = it->path();
            std::error_code fe;
            if (p.extension() != ".json" || !it->is_regular_file(fe)) continue;
            const std::string key = utf8_path(p);
            const std::uint64_t stamp = file_stamp(p);
            if (const auto found = cache_.find(key); found != cache_.end() && found->second.first == stamp) {
                out.listed.push_back(found->second.second);
                kept.emplace(key, found->second);
                continue;
            }
            out.unread.emplace_back(p, stamp);
            sim::SaveInfo info;
            info.path = p;
            info.checking = true;
            info.bytes = fs::file_size(p, fe);
            out.listed.push_back(std::move(info));
        }
    }
    cache_ = std::move(kept);
    return out;
}

std::vector<std::pair<std::string, SaveScan::Entry>> SaveScan::read(const std::vector<std::pair<std::filesystem::path, std::uint64_t>>& unread,
                                                                    const std::filesystem::path& root) {
    std::vector<std::pair<std::string, Entry>> out;
    for (const auto& [p, stamp] : unread) out.push_back({utf8_path(p), {stamp, sim::read_save_info(p, root)}});
    return out;
}

void SaveScan::store(std::vector<std::pair<std::string, Entry>> read) {
    for (auto& [key, entry] : read) cache_[key] = std::move(entry);
}

}  // namespace aeternum::game
