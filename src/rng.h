// Deterministic, seed-based randomness. Everything about the scene (tree shape,
// ornament placement and colours, light colours, presents, snow) is derived
// from a single 64-bit seed, so the same seed always renders the same tree.
#pragma once

#include <cstdint>

#include "math3d.h"

class Rng {
public:
    explicit Rng(std::uint64_t seed = 0x9e3779b97f4a7c15ull) { reseed(seed); }

    void reseed(std::uint64_t seed) {
        state_ = 0u;
        inc_ = (seed << 1u) | 1u;
        nextU32();
        state_ += 0x853c49e6748fea9bull ^ seed;
        nextU32();
    }

    // PCG32 (XSH-RR): tiny, fast, and far better distributed than an LCG.
    std::uint32_t nextU32() {
        std::uint64_t old = state_;
        state_ = old * 6364136223846793005ull + inc_;
        std::uint32_t xorshifted = static_cast<std::uint32_t>(((old >> 18u) ^ old) >> 27u);
        std::uint32_t rot = static_cast<std::uint32_t>(old >> 59u);
        return (xorshifted >> rot) | (xorshifted << ((~rot + 1u) & 31u));
    }

    // Uniform in [0,1).
    float unit() { return static_cast<float>(nextU32() >> 8) * (1.0f / 16777216.0f); }
    // Uniform in [a,b).
    float range(float a, float b) { return a + (b - a) * unit(); }
    // Uniform in [-s,s).
    float sym(float s) { return range(-s, s); }
    int rangeI(int a, int b) { return a + static_cast<int>(nextU32() % static_cast<std::uint32_t>(b - a + 1)); }
    bool chance(float p) { return unit() < p; }

    // Unit vector inside a cone of half-angle `spread` around `axis`.
    m3::Vec3 inCone(const m3::Vec3& axis, float spread) {
        m3::Vec3 t = m3::perpendicular(axis);
        m3::Vec3 b = m3::cross(axis, t);
        float cosMax = std::cos(spread);
        float cz = range(cosMax, 1.0f);
        float sz = std::sqrt(m3::maxf(0.0f, 1.0f - cz * cz));
        float phi = range(0.0f, m3::kTwoPi);
        return m3::normalize(axis * cz + t * (sz * std::cos(phi)) + b * (sz * std::sin(phi)));
    }

private:
    std::uint64_t state_ = 0;
    std::uint64_t inc_ = 1;
};

// Cheap hash-based value noise, used for gentle non-repeating bends along
// trunks and branches.
inline float valueHash(int x) {
    std::uint32_t h = static_cast<std::uint32_t>(x) * 0x9e3779b9u;
    h ^= h >> 15; h *= 0x85ebca6bu; h ^= h >> 13;
    return static_cast<float>(h >> 8) * (1.0f / 16777216.0f) * 2.0f - 1.0f;
}

inline float noise1(float x, int seedOffset = 0) {
    int i = static_cast<int>(std::floor(x));
    float f = x - static_cast<float>(i);
    float a = valueHash(i + seedOffset * 7919);
    float b = valueHash(i + 1 + seedOffset * 7919);
    float t = f * f * (3.0f - 2.0f * f);
    return m3::lerpf(a, b, t);
}
