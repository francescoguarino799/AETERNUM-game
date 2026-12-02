#pragma once
// The audio device (GUI phase 2.14, docs/reports/gui/PHASE_2_14_AUDIO.md): SDL3's default playback device as an audio
// stream whose callback asks the mixer (src/audio) for the next buffer. Nothing here is required to play: without a
// device, with a device that goes away, with a file that is missing or broken, the game goes on and says why in the
// options page; every sound only accompanies something written on screen.

#include <map>
#include <memory>
#include <string>
#include <vector>

#include <SDL3/SDL.h>

#include "audio/audio.hpp"

namespace aeternum::app {

class AudioDevice {
public:
    AudioDevice() = default;
    AudioDevice(const AudioDevice&) = delete;
    AudioDevice& operator=(const AudioDevice&) = delete;
    ~AudioDevice();

    // Starts SDL's audio and opens the default playback device. False, with the reason in status(), when there is none:
    // the game goes on in silence.
    bool open();
    void close();  // the stream, then SDL's audio: no thread or handle left
    [[nodiscard]] bool available() const { return stream_ != nullptr; }
    [[nodiscard]] const std::string& status() const { return status_; }
    [[nodiscard]] audio::Mixer& mixer() { return mixer_; }
    // Device events: the device in use removed (unplugged) closes the stream and says so; a device added afterwards
    // reopens the default one.
    void handle(const SDL_Event& event);

    // The cues (data/audio/sounds.json) and their clips, loaded once; the music (data/audio/music.json).
    void load(const std::filesystem::path& root);
    // Plays a cue by id; nothing when unknown, without a clip or without a device.
    bool play(const std::string& id);
    [[nodiscard]] const std::vector<std::string>& load_errors() const { return load_errors_; }
    [[nodiscard]] std::size_t cues_loaded() const { return clips_.size(); }
    [[nodiscard]] std::size_t music_tracks() const { return music_; }
    [[nodiscard]] SDL_AudioDeviceID device_id() const { return stream_ ? SDL_GetAudioStreamDevice(stream_) : 0; }

private:
    static void SDLCALL callback(void* user, SDL_AudioStream* stream, int additional, int total);
    SDL_AudioStream* stream_ = nullptr;
    bool subsystem_ = false;
    std::string status_ = "audio non avviato";
    audio::Mixer mixer_;
    std::vector<float> scratch_;
    std::map<std::string, std::pair<std::shared_ptr<const audio::Clip>, audio::Cue>> clips_;
    std::vector<std::string> load_errors_;
    std::size_t music_ = 0;
};

}  // namespace aeternum::app
