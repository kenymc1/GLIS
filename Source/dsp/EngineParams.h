#pragma once
// GLIS - everything the engine needs for one block, read from the parameters once per block.
#include <array>
#include <cstdint>
#include <cmath>
#include "../ParamDefs.h"
#include "LaneNodes.h"

namespace glis
{
struct EngineParams
{
    float speedDepth = 1.0f;                 // 0..2
    float sizeMs = 90.0f, smooth = 0.7f, scatter = 0.0f, pitchSt = 0.0f, regrab = 0.0f, width = 1.0f;
    int pattern = 1;
    int bars = 0;                            // the LENGTH in bars (1, 2, 4, 8 or 16); 0 follows pattern
    int grid = 0;                            // 0 AUTO (32 steps across the pattern), 1 = 1/4, 2 = 1/8, 3 = 1/16
    bool catchUp = false;                    // after a bend or a chop, drop back in time with the song
    bool glide = true, keepKey = false;
    int quantise = 1;
    bool latch = false;
    int moveKey = 48;
    std::array<bool, kNumMoves> movePressed {};   // pads held on the screen or by automation

    bool tapeOn = true;  float tapeAmt = 0.35f;
    bool crushOn = false; float crushAmt = 0.4f;
    bool filterOn = true; float filterAmt = 0.5f;
    bool echoOn = false; float echoAmt = 0.35f;
    float wowScale = 1.0f;                   // how far TAPE's wow and flutter swing (the WARBLE mode pushes it)
    float jetAmt = 0.0f, jetReso = 0.0f;     // the JET mode's sweeping comb; 0 = off
    double jetRateQ = 4.0;                   // one sweep up and down, in quarter notes

    float lowKeepHz = 0.0f, duck = 0.0f, tone = 0.0f, mix = 1.0f, inGainDb = 0.0f, outGainDb = 0.0f;

    std::array<float, kNumPoints> lane {};   // 0..1 heights (see laneToSpeed), played when there are no nodes
    LaneNodes nodes;                         // the lane's nodes (0.4): when there are any, they play instead
    std::array<int, kMaxSteps> chop {};
    int chopLen = kNumSteps;                 // 32, or 64 once the steps past 32 are used (0.5)

    // ---- 0.5
    std::array<LaneNodes, kNumFxLanes> fx;   // FAST, SLOW, STOP, REVERSE: heights 0 (no effect) to 1 (all of it)
    std::array<std::array<uint16_t, kPadRowWords>, kNumMoves> padRows {};   // 1/8 steps that fire each pad
    std::array<bool, kNumMoves> padRowOn {};
    std::array<int, 5> hold {};              // HOLD choice for the first five pads (0 = AUTO)
    int glMode = 0;                          // 0 CLASSIC, 1 JUMP, 2 SWEEP UP, 3 SWEEP DOWN
    float glChaos = 0.7f, glRange = 1.0f, glAccel = 0.4f, glSpread = 0.6f, glLo = 80.0f, glHi = 8000.0f;
    int glRate = 1, glSeed = 27;
    bool glLock = false;

    EngineParams() { lane.fill (kLaneNormal); }
};

/** Where the song is, from the host (or GLIS's own clock when nothing is playing). */
struct Transport
{
    bool hasHost = false, playing = false;
    double bpm = 120.0, ppq = 0.0;
    bool hasBarStart = false;                // the host said where the current bar began
    double barStartPpq = 0.0;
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

/** How long one chop step is, in quarter notes: the GRID setting, or AUTO's 32 steps across the pattern. */
inline double gridStepQ (int grid, double patternQ) noexcept
{
    switch (grid)
    {
        case 1: return 1.0;
        case 2: return 0.5;
        case 3: return 0.25;
        default: return patternQ / kNumSteps;
    }
}

/** How many grid steps fit in the pattern (a short last one counts). More than 32 means the 32 steps play again. */
inline int gridStepCount (int grid, double patternQ) noexcept
{
    return std::max (1, (int) std::ceil (patternQ / gridStepQ (grid, patternQ) - 1.0e-6));
}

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

/** The lane's speed at a point in the pattern: its nodes, or the 32 points of a set made before 0.4. */
inline float baseSpeedAt (const EngineParams& p, double phase) noexcept
{
    return p.nodes.n > 0 ? nodeSpeedAt (p.nodes, p.glide, phase) : laneSpeedAt (p.lane, p.glide, phase);
}

/** What one of the 0.5 lanes does to the speed at height u (0 = nothing, 1 = all of it):
    FAST up to 2x, SLOW down to a quarter, STOP down to a standstill, REVERSE all the way to backwards. */
inline float fxFactor (int lane, float u) noexcept
{
    u = std::clamp (u, 0.0f, 1.0f);
    switch (lane)
    {
        case 0:  return 1.0f + u;
        case 1:  return 1.0f - 0.75f * u;
        case 2:  return 1.0f - u;
        default: return 1.0f - 2.0f * u;
    }
}

/** The lane's speed at a point in the pattern, with the FAST, SLOW, STOP and REVERSE lanes on top. */
inline float laneSpeedAt (const EngineParams& p, double phase) noexcept
{
    float s = baseSpeedAt (p, phase);
    for (int k = 0; k < kNumFxLanes; ++k)
        if (p.fx[(size_t) k].n > 0) s *= fxFactor (k, nodeValueAt (p.fx[(size_t) k], p.glide, phase));
    return s;
}

/** Whether pad m's step row fires on 1/8 step i. */
inline bool padRowHit (const EngineParams& p, int m, int i) noexcept
{
    if (m < 0 || m >= kNumMoves || i < 0 || i >= kPadRowSteps || ! p.padRowOn[(size_t) m]) return false;
    return ((p.padRows[(size_t) m][(size_t) (i >> 4)] >> (i & 15)) & 1) != 0;
}
} // namespace glis
