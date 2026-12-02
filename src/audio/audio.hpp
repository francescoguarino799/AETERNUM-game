#pragma once
// The game's sound (GUI phase 2.14, docs/reports/gui/PHASE_2_14_AUDIO.md). Pure logic, no SDL: reading WAV files into
// clips at the device's format, and the mixer that sums the voices of the buses with their volumes. The device (SDL3
// audio stream and its callback) is the application's (src/app/audio_device.*), which calls Mixer::mix from the audio
// thread; everything the main thread changes goes through the mixer's lock.
//
// Buses: music, interface effects, game effects, ambience. Master multiplies them all. "Mute effects" silences the
// three effect buses, "mute music" the music, "mute" everything; a muted bus keeps its volume for when it comes back.

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace aeternum::audio {

inline constexpr int kRate = 48000;   // the device's rate: clips are converted to it once, when loaded
inline constexpr int kChannels = 2;   // stereo, interleaved float

// A sound ready to play: interleaved stereo float at kRate.
struct Clip {
    std::string name;
    std::vector<float> samples;
    [[nodiscard]] std::size_t frames() const { return samples.size() / kChannels; }
    [[nodiscard]] double seconds() const { return static_cast<double>(frames()) / kRate; }
};

// A WAV file (PCM 8, 16, 24, 32 bit or float 32; mono or stereo; any rate) as a clip. Nothing on error, with the reason
// ("file mancante", "non è un file WAV", "formato non supportato: ...").
[[nodiscard]] std::optional<Clip> load_wav(const std::filesystem::path& file, std::string& error);
[[nodiscard]] std::optional<Clip> decode_wav(std::string_view bytes, std::string& error);

enum class Bus { Music = 0, Ui = 1, Game = 2, Ambient = 3 };
inline constexpr std::size_t kBuses = 4;
[[nodiscard]] const char* bus_name(Bus bus);  // "musica", "interfaccia", "gioco", "ambiente"

struct Volumes {  // 0..1
    float master = 0.8f;
    std::array<float, kBuses> bus{0.6f, 0.7f, 0.8f, 0.6f};
    bool mute = false, mute_music = false, mute_effects = false;
};
// What a sample of `bus` is multiplied by: master x bus, 0 when muted.
[[nodiscard]] float bus_gain(const Volumes& v, Bus bus);

class Mixer {
public:
    static constexpr std::size_t kVoices = 16;           // at most: an old voice gives way to a new one
    static constexpr double kRetriggerSeconds = 0.06;    // the same clip again within this: not started (sober repeats)

    void set_volumes(const Volumes& v);
    [[nodiscard]] Volumes volumes() const;
    // Starts `clip` on `bus` at `gain` (0..1). The clip must outlive its voice (the application keeps the clips for the
    // whole run). False when it was not started (a repeat too close, no clip).
    bool play(std::shared_ptr<const Clip> clip, Bus bus, float gain = 1.0f);
    void stop(Bus bus);
    void stop_all();
    // Music: the clips of a playlist, one after the other, then from the first again. Empty: no music.
    void set_playlist(std::vector<std::shared_ptr<const Clip>> clips);
    [[nodiscard]] std::size_t playlist_size() const;
    // Fills `out` with `frames` stereo frames (overwritten, not added to). Called on the audio thread: no allocation,
    // the lock held for the length of one buffer.
    void mix(float* out, std::size_t frames);
    [[nodiscard]] std::size_t active_voices() const;
    [[nodiscard]] std::uint64_t frames_mixed() const;

private:
    struct Voice {
        std::shared_ptr<const Clip> clip;
        Bus bus = Bus::Ui;
        float gain = 1.0f;
        std::size_t position = 0;  // in frames
        std::uint64_t started = 0;  // frames_ when it started
        std::uint64_t serial = 0;   // the order of the plays: the oldest gives way first
    };
    mutable std::mutex lock_;
    Volumes volumes_;
    std::array<Voice, kVoices> voices_{};
    std::vector<std::shared_ptr<const Clip>> playlist_;
    std::size_t playlist_index_ = 0;
    std::uint64_t frames_ = 0;
    std::uint64_t serial_ = 0;
};

// The cues the game plays (data/audio/sounds.json): an id ("ui.press"), its file, its bus and its gain.
struct Cue {
    std::string id;
    std::filesystem::path file;
    Bus bus = Bus::Ui;
    float gain = 1.0f;
    std::string description;
};
// Reads the list of cues; the reasons of the entries refused go in `errors` (the others are kept).
[[nodiscard]] std::vector<Cue> load_cues(const std::filesystem::path& file, std::vector<std::string>& errors);

}  // namespace aeternum::audio
