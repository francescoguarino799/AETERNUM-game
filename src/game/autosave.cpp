#include "game/autosave.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <random>
#include <sstream>
#include <tuple>

#include <nlohmann/json.hpp>

#include "game/save_catalog.hpp"
#include "sim/simulation.hpp"

namespace aeternum::game {

namespace fs = std::filesystem;
using json = nlohmann::json;

namespace {

bool is_hex8(std::string_view s) {
    return s.size() == 8 && std::all_of(s.begin(), s.end(), [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); });
}

double ms_since(std::chrono::steady_clock::time_point t) {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count();
}

fs::path marker_path(const fs::path& saves_dir) { return autosave_dir(saves_dir) / fs::path(std::string(kSessionMarkerFile)); }

}  // namespace

fs::path autosave_dir(const fs::path& saves_dir) { return saves_dir / fs::path(std::string(kAutosaveFolder)); }

AutosaveScheduler::Decision AutosaveScheduler::at_safe_point(std::uint64_t months_run, int every_months, bool busy) {
    if (every_months <= 0) {
        owed = false;
        return Decision::None;
    }
    const auto every = static_cast<std::uint64_t>(every_months);
    if (months_run >= mark + every) {
        mark += (months_run - mark) / every * every;  // on the calendar's deadlines: crossing three of them in one step is one save
        if (busy) {
            owed = true;
            ++skipped;
            return Decision::Busy;
        }
        owed = false;
        return Decision::Save;
    }
    if (owed && !busy) {
        owed = false;
        return Decision::Save;
    }
    return Decision::None;
}

std::string new_stream_id() {
    std::random_device device;
    std::uint64_t x = (static_cast<std::uint64_t>(device()) << 32) ^ device() ^
                      static_cast<std::uint64_t>(std::chrono::high_resolution_clock::now().time_since_epoch().count());
    x ^= x >> 33, x *= 0xff51afd7ed558ccdULL, x ^= x >> 33;  // mixed, so ids made close in time differ in every digit
    char out[9];
    std::snprintf(out, sizeof out, "%08x", static_cast<unsigned>(x & 0xffffffffu));
    return out;
}

std::string autosave_file_name(const std::string& stream, std::uint32_t sequence, const std::string& date_iso) {
    char seq[16];
    std::snprintf(seq, sizeof seq, "%06u", sequence);
    return "auto-" + stream + "-" + seq + "-" + date_iso + ".json";
}

std::optional<AutosaveName> parse_autosave_name(const std::string& file_name) {
    // auto-<8 hex>-<digits>-<date>.json
    if (!file_name.starts_with("auto-") || !file_name.ends_with(".json") || file_name.size() < 5 + 8 + 1 + 1 + 1 + 1 + 5) return std::nullopt;
    const std::string_view body = std::string_view(file_name).substr(5, file_name.size() - 5 - 5);
    if (!is_hex8(body.substr(0, 8)) || body[8] != '-') return std::nullopt;
    const std::string_view rest = body.substr(9);
    const std::size_t dash = rest.find('-');
    if (dash == 0 || dash == std::string_view::npos || dash > 9) return std::nullopt;
    const std::string_view digits = rest.substr(0, dash), date = rest.substr(dash + 1);
    if (!std::all_of(digits.begin(), digits.end(), [](char c) { return c >= '0' && c <= '9'; })) return std::nullopt;
    if (date.empty() || !std::all_of(date.begin(), date.end(), [](char c) { return (c >= '0' && c <= '9') || c == '-'; })) return std::nullopt;
    AutosaveName out;
    out.stream = std::string(body.substr(0, 8));
    out.sequence = static_cast<std::uint32_t>(std::stoul(std::string(digits)));
    out.date = std::string(date);
    return out;
}

std::vector<fs::path> stream_files(const fs::path& dir, const std::string& stream) {
    std::vector<std::tuple<std::uint32_t, std::string, fs::path>> found;
    std::error_code ec;
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code fe;
        const fs::file_status st = it->symlink_status(fe);
        if (fe || fs::is_symlink(st) || !fs::is_regular_file(st)) continue;  // a link is never followed, a folder never counted
        const std::string name = utf8_path(it->path().filename());
        const auto parsed = parse_autosave_name(name);
        if (parsed && parsed->stream == stream) found.emplace_back(parsed->sequence, name, it->path());
    }
    std::sort(found.begin(), found.end());
    std::vector<fs::path> out;
    for (auto& [seq, name, path] : found) out.push_back(std::move(path));
    return out;
}

std::uint32_t next_sequence(const fs::path& dir, const std::string& stream, std::uint32_t at_least) {
    std::uint32_t last = at_least;
    for (const fs::path& p : stream_files(dir, stream))
        if (const auto parsed = parse_autosave_name(utf8_path(p.filename()))) last = std::max(last, parsed->sequence);
    return last + 1;
}

Rotation rotate_autosaves(const fs::path& dir, const std::string& stream, int copies, const fs::path& keep) {
    Rotation out;
    const auto limit = static_cast<std::size_t>(std::clamp(copies, kAutosaveCopiesMin, kAutosaveCopiesMax));
    const std::vector<fs::path> files = stream_files(dir, stream);
    std::size_t excess = files.size() > limit ? files.size() - limit : 0;
    for (const fs::path& f : files) {  // oldest first
        if (excess == 0) break;
        if (f.filename() == keep.filename()) continue;  // the save just written is never the one to go
        --excess;
        std::string error;
        if (!delete_save(dir, f, error)) {
            out.errors.push_back(error);
            continue;
        }
        out.deleted.push_back(utf8_path(f.filename()));
        fs::path preview = f;
        preview.replace_extension(".preview.bmp");  // the picture beside it (Application::write_preview_file)
        std::error_code ec;
        if (fs::is_regular_file(fs::symlink_status(preview, ec))) fs::remove(preview, ec);
    }
    return out;
}

SaveWriteResult write_autosave(const sim::Simulation& snapshot, const sim::SaveMeta& meta, const fs::path& file, const std::string& stream, int copies,
                               const fs::path& root) {
    SaveWriteResult r;
    auto t = std::chrono::steady_clock::now();
    const auto text = sim::save_text(snapshot, meta, r.error);
    if (!text || !sim::write_save_text(*text, file, r.error)) return r;  // the temporary file is gone, nothing else changed
    r.write_ms = ms_since(t);
    t = std::chrono::steady_clock::now();
    // Loadable, not only written: the same transactional load the player's "Carica" uses, and the same state back.
    std::string error;
    std::vector<std::string> warnings;
    const auto loaded = sim::load_save(file, root, error, warnings);
    r.verify_ms = ms_since(t);
    if (!loaded || loaded->checksum() != snapshot.checksum()) {
        r.error = loaded ? "il file scritto non restituisce lo stato salvato" : "il file scritto non si carica (" + error + ")";
        std::string ignored;
        (void)delete_save(file.parent_path(), file, ignored);  // this save's own new file; the older ones are untouched
        return r;
    }
    r.ok = true;
    t = std::chrono::steady_clock::now();
    r.rotation = rotate_autosaves(file.parent_path(), stream, copies, file);
    r.rotate_ms = ms_since(t);
    return r;
}

MarkerRead read_session_marker(const fs::path& saves_dir, SessionMarker& out) {
    out = SessionMarker{};
    std::error_code ec;
    const fs::path file = marker_path(saves_dir);
    if (!fs::exists(fs::symlink_status(file, ec))) return MarkerRead::Missing;
    std::ifstream in(file, std::ios::binary);
    std::ostringstream text;
    text << in.rdbuf();
    const json j = json::parse(text.str(), nullptr, false);
    if (!in || j.is_discarded() || !j.is_object()) return MarkerRead::Damaged;
    try {
        SessionMarker m;
        m.running = j.at("running").get<bool>();
        m.stream = j.at("stream").get<std::string>();
        m.last_autosave = j.at("last_autosave").get<std::string>();
        m.last_sequence = j.at("last_sequence").get<std::uint32_t>();
        m.pending_recovery = j.at("pending_recovery").get<std::string>();
        m.started = j.at("started").get<std::int64_t>();
        m.updated = j.at("updated").get<std::int64_t>();
        // Only what this module writes: a stream id, a bare autosave name. Anything else (a path, "..") is damage.
        if ((!m.stream.empty() && !is_hex8(m.stream)) || (!m.pending_recovery.empty() && !is_hex8(m.pending_recovery)) ||
            (!m.last_autosave.empty() && !parse_autosave_name(m.last_autosave)))
            return MarkerRead::Damaged;
        out = m;
        return MarkerRead::Ok;
    } catch (const std::exception&) {
        return MarkerRead::Damaged;
    }
}

std::string write_session_marker(const fs::path& saves_dir, const SessionMarker& m) {
    const json j = {{"schema", 1},           {"running", m.running},         {"stream", m.stream},     {"last_autosave", m.last_autosave},
                    {"last_sequence", m.last_sequence}, {"pending_recovery", m.pending_recovery}, {"started", m.started}, {"updated", m.updated}};
    std::string error;
    return sim::write_save_text(j.dump(1), marker_path(saves_dir), error) ? std::string() : error;
}

SessionCheck check_previous_session(const fs::path& saves_dir, const fs::path& root) {
    SessionCheck out;
    out.marker = read_session_marker(saves_dir, out.previous);
    if (out.marker != MarkerRead::Ok) return out;  // first start, or a marker nobody can trust: nothing is guessed from file times
    const SessionMarker& p = out.previous;
    if (p.running) out.interrupted = true, out.stream = !p.stream.empty() ? p.stream : p.pending_recovery;
    else if (!p.pending_recovery.empty()) out.interrupted = true, out.stream = p.pending_recovery;  // closed before answering
    if (!out.interrupted || out.stream.empty()) return out;  // crash before any game: no recovery point
    const fs::path dir = autosave_dir(saves_dir);
    std::vector<fs::path> files = stream_files(dir, out.stream);
    std::reverse(files.begin(), files.end());  // newest first
    for (const fs::path& f : files) {
        sim::SaveInfo info = sim::read_save_info(f, root);
        if (!info.loadable) {
            if (!out.offer) {  // remembered for the question: the newest one, and why it is not offered
                RecoveryOffer pending;
                pending.newest = utf8_path(f.filename());
                pending.newest_problem = info.problem;
                pending.fell_back = true;
                out.offer = std::move(pending);
            }
            continue;
        }
        RecoveryOffer offer = out.offer ? std::move(*out.offer) : RecoveryOffer{};
        offer.file = f;
        offer.info = std::move(info);
        offer.stream = out.stream;
        out.offer = std::move(offer);
        return out;
    }
    out.offer.reset();  // every file of the stream is damaged (or there is none): no recovery point
    return out;
}

SessionMarker starting_marker(const SessionCheck& previous, std::int64_t now) {
    SessionMarker m;
    m.running = true;
    m.started = m.updated = now;
    if (previous.interrupted && previous.offer) m.pending_recovery = previous.stream;  // asked again if this session ends too
    return m;
}

}  // namespace aeternum::game
