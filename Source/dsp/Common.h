#pragma once
// GLIS - small DSP building blocks shared by every effect.
#include <cmath>
#include <algorithm>
#include <array>
#include <vector>
#include <cstdint>

namespace glis
{
constexpr float kPi = 3.14159265358979323846f;
constexpr float kTwoPi = 2.0f * kPi;

inline float dbToGain (float db) noexcept { return std::pow (10.0f, db * 0.05f); }
inline float gainToDb (float g, float floorDb = -120.0f) noexcept { return g > 1.0e-6f ? 20.0f * std::log10 (g) : floorDb; }
inline float clampf (float x, float lo, float hi) noexcept { return std::min (hi, std::max (lo, x)); }
inline float clamp01 (float x) noexcept { return clampf (x, 0.0f, 1.0f); }
inline float lerpf (float a, float b, float t) noexcept { return a + (b - a) * t; }

inline float timeToCoeff (float ms, double sr) noexcept
{
    if (ms <= 0.0f || sr <= 0.0) return 0.0f;
    return (float) std::exp (-1.0 / (0.001 * (double) ms * sr));
}

/** Exponential smoother. Lands exactly on its target once close, so a control at 0 really is 0. */
struct Smoother
{
    float value = 0.0f, target = 0.0f, coeff = 0.0f;
    void prepare (double sr, float ms) noexcept { coeff = timeToCoeff (ms, sr); }
    void reset (float v) noexcept { value = target = v; }
    void setTarget (float t) noexcept { target = t; }
    float next() noexcept
    {
        const float before = value;
        value = target + coeff * (value - target);
        // near the target float rounding can stall the approach, so land on it once close or stuck
        if (std::abs (value - target) < 1.0e-6f || ! (std::abs (value - before) > 0.0f)) value = target;
        return value;
    }
};

/** Peak envelope follower. */
struct EnvFollower
{
    float env = 0.0f, att = 0.0f, rel = 0.0f;
    void setTimes (float attackMs, float releaseMs, double sr) noexcept { att = timeToCoeff (attackMs, sr); rel = timeToCoeff (releaseMs, sr); }
    float process (float x) noexcept { const float c = x > env ? att : rel; env = x + c * (env - x); return env; }
    void reset() noexcept { env = 0.0f; }
};

/** Topology-preserving state variable filter (Zavalishin), two channels. */
struct Svf
{
    float g = 0.1f, k = 1.4f, a1 = 0, a2 = 0, a3 = 0;
    float ic1[2] {}, ic2[2] {};
    void reset() noexcept { ic1[0] = ic1[1] = ic2[0] = ic2[1] = 0.0f; }
    void set (double sr, double hz, double q) noexcept
    {
        hz = std::clamp (hz, 10.0, sr * 0.45);
        g = (float) std::tan (3.14159265358979323846 * hz / sr);
        k = (float) (1.0 / std::max (0.3, q));
        a1 = 1.0f / (1.0f + g * (g + k)); a2 = g * a1; a3 = g * a2;
    }
    struct Out { float lp, bp, hp; };
    inline Out process (float x, int ch) noexcept
    {
        const float v3 = x - ic2[ch];
        const float v1 = a1 * ic1[ch] + a2 * v3;
        const float v2 = ic2[ch] + a2 * ic1[ch] + a3 * v3;
        ic1[ch] = 2.0f * v1 - ic1[ch];
        ic2[ch] = 2.0f * v2 - ic2[ch];
        return { v2, v1, x - k * v1 - v2 };
    }
};

/** RBJ biquad, transposed direct form II, two channels. */
struct Biquad
{
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    float z1[2] {}, z2[2] {};
    void reset() noexcept { z1[0] = z1[1] = z2[0] = z2[1] = 0.0f; }
    inline float process (float x, int ch) noexcept
    {
        const float y = b0 * x + z1[ch];
        z1[ch] = b1 * x - a1 * y + z2[ch];
        z2[ch] = b2 * x - a2 * y;
        return y;
    }
    enum class Type { lowpass, highpass };
    void design (Type t, double sr, double freq, double q) noexcept
    {
        freq = std::clamp (freq, 5.0, sr * 0.49);
        const double w0 = 2.0 * 3.14159265358979323846 * freq / sr;
        const double cw = std::cos (w0), alpha = std::sin (w0) / (2.0 * q);
        double B0, B1, B2;
        if (t == Type::lowpass) { B0 = (1 - cw) / 2; B1 = 1 - cw; B2 = B0; }
        else                    { B0 = (1 + cw) / 2; B1 = -(1 + cw); B2 = B0; }
        const double A0 = 1 + alpha, A1 = -2 * cw, A2 = 1 - alpha;
        b0 = (float) (B0 / A0); b1 = (float) (B1 / A0); b2 = (float) (B2 / A0);
        a1 = (float) (A1 / A0); a2 = (float) (A2 / A0);
    }
};

/** One-pole lowpass, two channels. */
struct OnePoleLP
{
    float a = 0.0f, z[2] {};
    void setCutoff (double sr, double hz) noexcept { a = (float) std::exp (-2.0 * 3.14159265358979323846 * std::min (hz, sr * 0.49) / sr); }
    void reset() noexcept { z[0] = z[1] = 0.0f; }
    inline float process (float x, int ch) noexcept { z[ch] = x + a * (z[ch] - x); return z[ch]; }
};

/** One-pole highpass, two channels. */
struct OnePoleHP
{
    OnePoleLP lp;
    void setCutoff (double sr, double hz) noexcept { lp.setCutoff (sr, hz); }
    void reset() noexcept { lp.reset(); }
    inline float process (float x, int ch) noexcept { return x - lp.process (x, ch); }
};

/** Stereo delay line with fractional (cubic) reads. */
struct DelayLine
{
    std::vector<float> buf[2];
    int size = 1, mask = 0, pos = 0;
    void prepare (int maxSamples)
    {
        int s = 1; while (s < maxSamples + 4) s <<= 1;
        size = s; mask = s - 1;
        for (auto& b : buf) b.assign ((size_t) size, 0.0f);
        pos = 0;
    }
    void reset() noexcept { for (auto& b : buf) std::fill (b.begin(), b.end(), 0.0f); pos = 0; }
    inline void write (float l, float r) noexcept { buf[0][(size_t) pos] = l; buf[1][(size_t) pos] = r; }
    inline void advance() noexcept { pos = (pos + 1) & mask; }
    /** Sample written `delay` samples ago (delay >= 1 after advance; 0 = the one just written before advance). */
    inline float read (int ch, float delay) const noexcept
    {
        delay = clampf (delay, 1.0f, (float) (size - 4));
        const float rp = (float) pos - delay;
        const int i = (int) std::floor (rp);
        const float f = rp - (float) i;
        const auto& b = buf[ch];
        const float y0 = b[(size_t) ((i - 1) & mask)], y1 = b[(size_t) (i & mask)];
        const float y2 = b[(size_t) ((i + 1) & mask)], y3 = b[(size_t) ((i + 2) & mask)];
        const float c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3, c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * f + c2) * f + c1) * f + y1;
    }
};

/** Small deterministic random generator (audio-thread safe). */
struct FastRandom
{
    uint32_t state = 0x12345678u;
    inline float nextBipolar() noexcept
    {
        state ^= state << 13; state ^= state >> 17; state ^= state << 5;
        return (float) (int32_t) state * (1.0f / 2147483648.0f);
    }
    /** 0 to 1. */
    inline float nextUnipolar() noexcept { return 0.5f + 0.5f * nextBipolar(); }
};

/** PolyBLEP sawtooth. */
struct BlepSaw
{
    double phase = 0.0;
    static inline float blep (double t, double dt) noexcept
    {
        if (t < dt) { t /= dt; return (float) (t + t - t * t - 1.0); }
        if (t > 1.0 - dt) { t = (t - 1.0) / dt; return (float) (t * t + t + t + 1.0); }
        return 0.0f;
    }
    inline float next (double hz, double sr) noexcept
    {
        const double dt = std::clamp (hz / sr, 1.0e-6, 0.45);
        float y = (float) (2.0 * phase - 1.0) - blep (phase, dt);
        phase += dt; if (phase >= 1.0) phase -= 1.0;
        return y;
    }
};

/** PolyBLEP square. */
struct BlepSquare
{
    double phase = 0.0;
    inline float next (double hz, double sr) noexcept
    {
        const double dt = std::clamp (hz / sr, 1.0e-6, 0.45);
        float y = phase < 0.5 ? 1.0f : -1.0f;
        y += BlepSaw::blep (phase, dt);
        double t2 = phase + 0.5; if (t2 >= 1.0) t2 -= 1.0;
        y -= BlepSaw::blep (t2, dt);
        phase += dt; if (phase >= 1.0) phase -= 1.0;
        return y;
    }
};

/** Positive modulo for musical positions. */
inline double wrap01 (double x) noexcept { return x - std::floor (x); }
} // namespace glis
