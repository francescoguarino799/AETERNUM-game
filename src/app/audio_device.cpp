#include "app/audio_device.hpp"

#include <fstream>
#include <iostream>

#include <nlohmann/json.hpp>

namespace aeternum::app {

AudioDevice::~AudioDevice() { close(); }

bool AudioDevice::open() {
    if (stream_) return true;
    if (!subsystem_) {
        if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
            status_ = std::string("audio non disponibile: ") + SDL_GetError();
            std::cerr << "audio: " << status_ << "\n";
            return false;
        }
        subsystem_ = true;
    }
    const SDL_AudioSpec spec{SDL_AUDIO_F32, audio::kChannels, audio::kRate};
    constexpr SDL_AudioDeviceID kDefaultPlayback = 0xFFFFFFFFu;  // SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, whose macro is a C cast
    stream_ = SDL_OpenAudioDeviceStream(kDefaultPlayback, &spec, &AudioDevice::callback, this);
    if (!stream_) {
        status_ = std::string("nessun dispositivo audio: ") + SDL_GetError();
        std::cerr << "audio: " << status_ << "\n";
        return false;
    }
    scratch_.assign(static_cast<std::size_t>(audio::kRate) * audio::kChannels / 4, 0.0f);  // 250 ms: more than any buffer asked
    if (!SDL_ResumeAudioStreamDevice(stream_)) {
        status_ = std::string("dispositivo audio non avviato: ") + SDL_GetError();
        SDL_DestroyAudioStream(stream_);
        stream_ = nullptr;
        return false;
    }
    const char* driver = SDL_GetCurrentAudioDriver();
    status_ = std::string("dispositivo predefinito (driver ") + (driver ? driver : "?") + ")";
    std::cout << "audio: " << status_ << "\n";
    return true;
}

void AudioDevice::close() {
    if (stream_) {
        SDL_DestroyAudioStream(stream_);  // stops the device and joins its thread
        stream_ = nullptr;
    }
    if (subsystem_) {
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        subsystem_ = false;
    }
}

void AudioDevice::handle(const SDL_Event& event) {
    if (event.type == SDL_EVENT_AUDIO_DEVICE_REMOVED && stream_ && event.adevice.which == SDL_GetAudioStreamDevice(stream_)) {
        SDL_DestroyAudioStream(stream_);
        stream_ = nullptr;
        mixer_.stop_all();  // what was playing does not resume, stale, when a device comes back
        status_ = "dispositivo audio scollegato: il gioco continua senza suono";
        std::cout << "audio: " << status_ << "\n";
    } else if (event.type == SDL_EVENT_AUDIO_DEVICE_ADDED && !stream_ && subsystem_ && !event.adevice.recording) {
        if (open()) std::cout << "audio: a device is back\n";
    }
}

void SDLCALL AudioDevice::callback(void* user, SDL_AudioStream* stream, int additional, int /*total*/) {
    auto* self = static_cast<AudioDevice*>(user);
    if (additional <= 0) return;
    std::size_t frames = static_cast<std::size_t>(additional) / (sizeof(float) * audio::kChannels);
    while (frames > 0) {  // in pieces of the buffer allocated once: no allocation on the audio thread
        const std::size_t n = std::min(frames, self->scratch_.size() / audio::kChannels);
        self->mixer_.mix(self->scratch_.data(), n);
        (void)SDL_PutAudioStreamData(stream, self->scratch_.data(), static_cast<int>(n * sizeof(float) * audio::kChannels));
        frames -= n;
    }
}

void AudioDevice::load(const std::filesystem::path& root) {
    clips_.clear();
    load_errors_.clear();
    for (const audio::Cue& cue : audio::load_cues(root / "data/audio/sounds.json", load_errors_)) {
        std::string error;
        auto clip = audio::load_wav(root / cue.file, error);
        if (!clip) {
            load_errors_.push_back(cue.id + ": " + error + " (" + cue.file.generic_string() + ")");
            continue;
        }
        clips_[cue.id] = {std::make_shared<const audio::Clip>(std::move(*clip)), cue};
    }
    // Music: only tracks that declare their licence (none today).
    music_ = 0;
    std::vector<std::shared_ptr<const audio::Clip>> playlist;
    std::ifstream in(root / "data/audio/music.json", std::ios::binary);
    const nlohmann::json j = nlohmann::json::parse(in, nullptr, false);
    if (j.is_object() && j.contains("tracks") && j["tracks"].is_array()) {
        for (const auto& t : j["tracks"]) {
            const std::string file = t.value("file", std::string()), licence = t.value("licence", std::string());
            if (file.empty() || licence.empty()) {
                load_errors_.push_back("musica: una traccia senza file o senza licenza non viene suonata");
                continue;
            }
            std::string error;
            if (auto clip = audio::load_wav(root / std::filesystem::path(std::u8string(file.begin(), file.end())), error)) {
                playlist.push_back(std::make_shared<const audio::Clip>(std::move(*clip)));
            } else {
                load_errors_.push_back("musica: " + file + ": " + error);
            }
        }
    }
    music_ = playlist.size();
    mixer_.set_playlist(std::move(playlist));
    for (const std::string& e : load_errors_) std::cerr << "audio: " << e << "\n";
    std::cout << "audio: " << clips_.size() << " sounds loaded, " << music_ << " music tracks\n";
}

bool AudioDevice::play(const std::string& id) {
    if (!stream_) return false;
    const auto it = clips_.find(id);
    if (it == clips_.end()) return false;
    return mixer_.play(it->second.first, it->second.second.bus, it->second.second.gain);
}

}  // namespace aeternum::app
