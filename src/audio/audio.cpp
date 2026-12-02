#include "audio/audio.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <sstream>

#include <nlohmann/json.hpp>

namespace aeternum::audio {

namespace {

std::uint32_t u32(std::string_view b, std::size_t at) {
    std::uint32_t v = 0;
    for (int i = 3; i >= 0; --i) v = (v << 8) | static_cast<unsigned char>(b[at + static_cast<std::size_t>(i)]);
    return v;
}
std::uint16_t u16(std::string_view b, std::size_t at) {
    return static_cast<std::uint16_t>(static_cast<unsigned char>(b[at]) | (static_cast<unsigned char>(b[at + 1]) << 8));
}

}  // namespace

std::optional<Clip> decode_wav(std::string_view b, std::string& error) {
    if (b.size() < 12 || b.substr(0, 4) != "RIFF" || b.substr(8, 4) != "WAVE") {
        error = "non è un file WAV";
        return std::nullopt;
    }
    int format = 0, channels = 0, rate = 0, bits = 0;
    std::string_view data;
    for (std::size_t at = 12; at + 8 <= b.size();) {
        const std::string_view id = b.substr(at, 4);
        const std::size_t size = u32(b, at + 4);
        const std::size_t body = at + 8;
        if (body + size > b.size()) {
            error = "file WAV troncato";
            return std::nullopt;
        }
        if (id == "fmt " && size >= 16) {
            format = u16(b, body);
            channels = u16(b, body + 2);
            rate = static_cast<int>(u32(b, body + 4));
            bits = u16(b, body + 14);
            if (format == 0xFFFE && size >= 26) format = u16(b, body + 24);  // WAVE_FORMAT_EXTENSIBLE: the sub-format
        } else if (id == "data") {
            data = b.substr(body, size);
        }
        at = body + size + (size & 1u);
    }
    if (channels < 1 || channels > 2 || rate < 8000 || rate > 192000) {
        error = "formato non supportato: " + std::to_string(channels) + " canali a " + std::to_string(rate) + " Hz";
        return std::nullopt;
    }
    const bool pcm = format == 1 && (bits == 8 || bits == 16 || bits == 24 || bits == 32);
    const bool flt = format == 3 && bits == 32;
    if (!pcm && !flt) {
        error = "formato non supportato: codifica " + std::to_string(format) + " a " + std::to_string(bits) + " bit";
        return std::nullopt;
    }
    if (data.empty()) {
        error = "file WAV senza dati";
        return std::nullopt;
    }
    const std::size_t bytes = static_cast<std::size_t>(bits / 8);
    const std::size_t frames = data.size() / (bytes * static_cast<std::size_t>(channels));
    std::vector<float> in(frames * kChannels);
    for (std::size_t f = 0; f < frames; ++f) {
        for (int c = 0; c < kChannels; ++c) {
            const std::size_t at = (f * static_cast<std::size_t>(channels) + static_cast<std::size_t>(std::min(c, channels - 1))) * bytes;
            float v = 0;
            if (flt) {
                std::memcpy(&v, data.data() + at, 4);
            } else if (bits == 8) {
                v = (static_cast<float>(static_cast<unsigned char>(data[at])) - 128.0f) / 128.0f;
            } else if (bits == 16) {
                v = static_cast<float>(static_cast<std::int16_t>(u16(data, at))) / 32768.0f;
            } else if (bits == 24) {
                std::int32_t s = static_cast<unsigned char>(data[at]) | (static_cast<unsigned char>(data[at + 1]) << 8) | (static_cast<std::int8_t>(data[at + 2]) * 65536);
                v = static_cast<float>(s) / 8388608.0f;
            } else {
                v = static_cast<float>(static_cast<std::int32_t>(u32(data, at))) / 2147483648.0f;
            }
            in[f * kChannels + static_cast<std::size_t>(c)] = std::clamp(v, -1.0f, 1.0f);
        }
    }
    Clip clip;
    if (rate == kRate) {
        clip.samples = std::move(in);
        return clip;
    }
    // Linear resampling to the device's rate, once, when the file is loaded.
    const double step = static_cast<double>(rate) / kRate;
    const std::size_t out_frames = static_cast<std::size_t>(std::floor(static_cast<double>(frames - 1) / step)) + 1;
    clip.samples.resize(out_frames * kChannels);
    for (std::size_t f = 0; f < out_frames; ++f) {
        const double pos = static_cast<double>(f) * step;
        const std::size_t i = static_cast<std::size_t>(pos);
        const float t = static_cast<float>(pos - static_cast<double>(i));
        const std::size_t j = std::min(i + 1, frames - 1);
        for (int c = 0; c < kChannels; ++c)
            clip.samples[f * kChannels + static_cast<std::size_t>(c)] =
                in[i * kChannels + static_cast<std::size_t>(c)] * (1.0f - t) + in[j * kChannels + static_cast<std::size_t>(c)] * t;
    }
    return clip;
}

std::optional<Clip> load_wav(const std::filesystem::path& file, std::string& error) {
    std::ifstream in(file, std::ios::binary);
    if (!in) {
        error = "file mancante";
        return std::nullopt;
    }
    std::ostringstream s;
    s << in.rdbuf();
    auto clip = decode_wav(s.str(), error);
    if (clip) {
        const std::u8string n = file.stem().u8string();
        clip->name.assign(n.begin(), n.end());
    }
    return clip;
}

const char* bus_name(Bus bus) {
    switch (bus) {
        case Bus::Music: return "musica";
        case Bus::Ui: return "interfaccia";
        case Bus::Game: return "gioco";
        case Bus::Ambient: return "ambiente";
    }
    return "?";
}

float bus_gain(const Volumes& v, Bus bus) {
    if (v.mute) return 0.0f;
    if (bus == Bus::Music ? v.mute_music : v.mute_effects) return 0.0f;
    return std::clamp(v.master, 0.0f, 1.0f) * std::clamp(v.bus[static_cast<std::size_t>(bus)], 0.0f, 1.0f);
}

void Mixer::set_volumes(const Volumes& v) {
    std::lock_guard<std::mutex> g(lock_);
    volumes_ = v;
}

Volumes Mixer::volumes() const {
    std::lock_guard<std::mutex> g(lock_);
    return volumes_;
}

bool Mixer::play(std::shared_ptr<const Clip> clip, Bus bus, float gain) {
    if (!clip || clip->frames() == 0) return false;
    std::lock_guard<std::mutex> g(lock_);
    Voice* slot = nullptr;
    for (Voice& v : voices_) {
        if (v.clip == clip && frames_ - v.started < static_cast<std::uint64_t>(kRetriggerSeconds * kRate)) return false;
        if (!v.clip && !slot) slot = &v;
    }
    if (!slot) {  // all busy: the oldest non-music voice gives way
        for (Voice& v : voices_)
            if (v.bus != Bus::Music && (!slot || v.serial < slot->serial)) slot = &v;
        if (!slot) return false;
    }
    *slot = Voice{std::move(clip), bus, std::clamp(gain, 0.0f, 1.0f), 0, frames_, ++serial_};
    return true;
}

void Mixer::stop(Bus bus) {
    std::lock_guard<std::mutex> g(lock_);
    for (Voice& v : voices_)
        if (v.clip && v.bus == bus) v = Voice{};
}

void Mixer::stop_all() {
    std::lock_guard<std::mutex> g(lock_);
    for (Voice& v : voices_) v = Voice{};
}

void Mixer::set_playlist(std::vector<std::shared_ptr<const Clip>> clips) {
    std::lock_guard<std::mutex> g(lock_);
    for (Voice& v : voices_)
        if (v.clip && v.bus == Bus::Music) v = Voice{};
    playlist_ = std::move(clips);
    playlist_index_ = 0;
}

std::size_t Mixer::playlist_size() const {
    std::lock_guard<std::mutex> g(lock_);
    return playlist_.size();
}

void Mixer::mix(float* out, std::size_t frames) {
    std::fill(out, out + frames * kChannels, 0.0f);
    std::lock_guard<std::mutex> g(lock_);
    // The music: the next clip of the playlist when none is playing.
    if (!playlist_.empty()) {
        bool playing = false;
        for (const Voice& v : voices_) playing = playing || (v.clip && v.bus == Bus::Music);
        if (!playing) {
            for (Voice& v : voices_) {
                if (v.clip) continue;
                v = Voice{playlist_[playlist_index_ % playlist_.size()], Bus::Music, 1.0f, 0, frames_, ++serial_};
                playlist_index_ = (playlist_index_ + 1) % playlist_.size();
                break;
            }
        }
    }
    for (Voice& v : voices_) {
        if (!v.clip) continue;
        const float gain = v.gain * bus_gain(volumes_, v.bus);
        const std::size_t left = v.clip->frames() - v.position;
        const std::size_t n = std::min(left, frames);
        if (gain > 0.0f) {
            const float* src = v.clip->samples.data() + v.position * kChannels;
            for (std::size_t i = 0; i < n * kChannels; ++i) out[i] += src[i] * gain;
        }
        v.position += n;  // a muted voice runs on in silence: unmuting does not restart it
        if (v.position >= v.clip->frames()) v = Voice{};
    }
    for (std::size_t i = 0; i < frames * kChannels; ++i) out[i] = std::clamp(out[i], -1.0f, 1.0f);
    frames_ += frames;
}

std::size_t Mixer::active_voices() const {
    std::lock_guard<std::mutex> g(lock_);
    std::size_t n = 0;
    for (const Voice& v : voices_) n += v.clip ? 1 : 0;
    return n;
}

std::uint64_t Mixer::frames_mixed() const {
    std::lock_guard<std::mutex> g(lock_);
    return frames_;
}

std::vector<Cue> load_cues(const std::filesystem::path& file, std::vector<std::string>& errors) {
    std::vector<Cue> out;
    std::ifstream in(file, std::ios::binary);
    if (!in) {
        errors.push_back("elenco dei suoni mancante: " + file.generic_string());
        return out;
    }
    const nlohmann::json j = nlohmann::json::parse(in, nullptr, false);
    if (!j.is_object() || !j.contains("cues") || !j["cues"].is_array()) {
        errors.push_back("elenco dei suoni non valido: " + file.generic_string());
        return out;
    }
    for (const auto& c : j["cues"]) {
        Cue cue;
        cue.id = c.value("id", std::string());
        const std::string f = c.value("file", std::string());
        const std::string bus = c.value("bus", std::string());
        cue.gain = c.value("gain", 1.0f);
        cue.description = c.value("description", std::string());
        if (cue.id.empty() || f.empty()) {
            errors.push_back("suono senza id o file");
            continue;
        }
        if (bus == "ui") cue.bus = Bus::Ui;
        else if (bus == "game") cue.bus = Bus::Game;
        else if (bus == "ambient") cue.bus = Bus::Ambient;
        else if (bus == "music") cue.bus = Bus::Music;
        else {
            errors.push_back(cue.id + ": bus sconosciuto «" + bus + "»");
            continue;
        }
        cue.file = std::filesystem::path(std::u8string(f.begin(), f.end()));
        out.push_back(std::move(cue));
    }
    return out;
}

}  // namespace aeternum::audio
