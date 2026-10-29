#include "sim/random.hpp"

namespace aeternum::sim {

namespace {

std::uint64_t splitmix(std::uint64_t& x) {
    std::uint64_t z = (x += 0x9e3779b97f4a7c15ull);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31);
}

constexpr std::uint64_t rotl(std::uint64_t x, int k) { return (x << k) | (x >> (64 - k)); }

}  // namespace

std::uint64_t hash64(std::string_view text, std::uint64_t h) {
    for (const char c : text) {
        h ^= static_cast<unsigned char>(c);
        h *= 0x100000001b3ull;
    }
    return h;
}

Rng::Rng(std::uint64_t seed) {
    for (auto& v : s_) v = splitmix(seed);
}

Rng Rng::stream(std::uint64_t seed, std::string_view key, std::int64_t day) {
    std::uint64_t mixed = seed ^ hash64(key);
    mixed = mixed * 0x9e3779b97f4a7c15ull + static_cast<std::uint64_t>(day);
    return Rng(mixed);
}

std::uint64_t Rng::next() {
    const std::uint64_t result = rotl(s_[1] * 5, 7) * 9;
    const std::uint64_t t = s_[1] << 17;
    s_[2] ^= s_[0];
    s_[3] ^= s_[1];
    s_[1] ^= s_[2];
    s_[0] ^= s_[3];
    s_[2] ^= t;
    s_[3] = rotl(s_[3], 45);
    return result;
}

double Rng::uniform() { return static_cast<double>(next() >> 11) * 0x1.0p-53; }

int Rng::range(int lo, int hi) {
    if (hi <= lo) return lo;
    const std::uint64_t span = static_cast<std::uint64_t>(static_cast<std::int64_t>(hi) - lo) + 1;
    const std::uint64_t limit = ~0ull - (~0ull % span);  // rejection: no modulo bias
    std::uint64_t v = next();
    while (v >= limit) v = next();
    return static_cast<int>(static_cast<std::int64_t>(lo) + static_cast<std::int64_t>(v % span));
}

bool Rng::chance(double p) { return uniform() < p; }

}  // namespace aeternum::sim
