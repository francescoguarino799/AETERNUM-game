#pragma once
// Controlled randomness (docs/simulation.md): xoshiro256** seeded through
// splitmix64. Every system draws from its own stream, derived from the campaign
// seed, the system and the day: the result of a day does not depend on how many
// numbers other systems used, on the order of the frames or on the frame rate.
// The same seed and the same orders give the same campaign.

#include <array>
#include <cstdint>
#include <string_view>

namespace aeternum::sim {

class Rng {
public:
    explicit Rng(std::uint64_t seed = 0x5eed);
    // Independent stream for (seed, key, day): key names the system or event.
    [[nodiscard]] static Rng stream(std::uint64_t seed, std::string_view key, std::int64_t day);

    std::uint64_t next();
    [[nodiscard]] double uniform();            // [0, 1)
    [[nodiscard]] int range(int lo, int hi);   // [lo, hi], unbiased
    [[nodiscard]] bool chance(double p);

    [[nodiscard]] const std::array<std::uint64_t, 4>& raw() const { return s_; }
    void set_raw(const std::array<std::uint64_t, 4>& s) { s_ = s; }

private:
    std::array<std::uint64_t, 4> s_{};
};

[[nodiscard]] std::uint64_t hash64(std::string_view text, std::uint64_t basis = 0xcbf29ce484222325ull);  // FNV-1a

}  // namespace aeternum::sim
