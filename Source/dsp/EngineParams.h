#pragma once
// GLIS - everything the engine needs for one block, read from the parameters once per block.
#include <array>
#include "../ParamDefs.h"

namespace glis
{
struct EngineParams
{
    float speedDepth = 1.0f;                 // 0..2
    float sizeMs = 90.0f, smooth = 0.7f, scatter = 0.0f, pitchSt = 0.0f, regrab = 0.0f, width = 1.0f;
    int pattern = 1;
    bool glide = true, keepKey = false;
    int quantise = 1;
    bool latch = false;
    int moveKey = 48;
    std::array<bool, kNumMoves> movePressed {};   // pads held on the screen or by automation

    bool tapeOn = true;  float tapeAmt = 0.35f;
    bool crushOn = false; float crushAmt = 0.4f;
    bool filterOn = true; float filterAmt = 0.5f;
    bool echoOn = false; float echoAmt = 0.35f;

    float lowKeepHz = 0.0f, duck = 0.0f, tone = 0.0f, mix = 1.0f, inGainDb = 0.0f, outGainDb = 0.0f;

    std::array<float, kNumPoints> lane {};   // 0..1 heights (see laneToSpeed)
    std::array<int, kNumSteps> chop {};

    EngineParams() { lane.fill (kLaneNormal); }
};

/** Where the song is, from the host (or GLIS's own clock when nothing is playing). */
struct Transport
{
    bool hasHost = false, playing = false;
    double bpm = 120.0, ppq = 0.0;
    int numerator = 4, denominator = 4;
};

/** Pad keys pressed or let go in one block, at sample offsets. */
struct MoveEvents
{
    struct E { int offset, move; bool on; };
    static constexpr int kMax = 64;
    int count = 0;
    std::array<E, kMax> e {};
    void add (int offset, int move, bool on) noexcept { if (count < kMax) e[(size_t) count++] = { offset, move, on }; }
};

/** The speed of the lane at a point in the pattern (phase 0..1), exactly as the engine plays it. */
inline float laneSpeedAt (const std::array<float, kNumPoints>& lane, bool glide, double phase) noexcept
{
    phase -= std::floor (phase);
    const double x = phase * kNumPoints;
    const int i = std::clamp ((int) x, 0, kNumPoints - 1);
    const float s0 = laneToSpeed (lane[(size_t) i]);
    if (! glide) return s0;
    const float s1 = laneToSpeed (lane[(size_t) ((i + 1) % kNumPoints)]);
    const float f = (float) (x - i);
    return s0 + (s1 - s0) * f;
}
} // namespace glis
