#pragma once
// GLIS - the ids, sizes and lane maths of GLIS 0.1 to 0.5. 0.6 has no time lane, chop steps or pad rows;
// these are kept only so sets and presets made before 0.6 can be read and turned into blocks.
#include <array>
#include <string>
#include <vector>
#include <algorithm>
#include <cmath>

namespace glis::legacy
{
constexpr int kNumPoints = 32;      // points on the time lane, spread over the pattern
constexpr int kNumSteps = 32;       // chop steps, spread over the pattern
constexpr int kNumMoves = 6;        // the hold pads
constexpr int kNumControllerParams = 8;
constexpr int kMaxNodes = 64;       // nodes on the time lane (0.4 and later)
constexpr int kMaxSteps = 64;       // chop steps a pattern can hold (0.5): over 32 only when you use them
constexpr int kNumFxLanes = 4;      // FAST, SLOW, STOP, REVERSE (0.5), each with its own nodes
constexpr int kFxNodes = 24;        // nodes on each of those lanes
constexpr int kPadRowSteps = 128;   // pad row steps (1/8 notes): 16 bars of 4/4
constexpr int kPadRowWords = kPadRowSteps / 16;

/** Lane point ids: lane_01 .. lane_32, and chop step ids: chop_01 .. chop_32. */
inline const std::string& laneId (int i)
{
    static const std::vector<std::string> ids = []
    {
        std::vector<std::string> v;
        for (int k = 1; k <= kNumPoints; ++k) v.push_back ((k < 10 ? "lane_0" : "lane_") + std::to_string (k));
        return v;
    }();
    return ids[(size_t) std::clamp (i, 0, kNumPoints - 1)];
}
inline const std::string& chopId (int i)
{
    static const std::vector<std::string> ids = []
    {
        std::vector<std::string> v;
        for (int k = 1; k <= kMaxSteps; ++k) v.push_back ((k < 10 ? "chop_0" : "chop_") + std::to_string (k));
        return v;
    }();
    return ids[(size_t) std::clamp (i, 0, kMaxSteps - 1)];
}

/** Node ids (0.4): "nodes" is how many there are, then for each node its time (nt_01), speed (nu_01) and bend (nb_01). */
inline const std::string& nodeId (char what, int i)
{
    static const std::vector<std::string> ids = []
    {
        std::vector<std::string> v;
        for (const char* pre : { "nt_", "nu_", "nb_" })
            for (int k = 1; k <= kMaxNodes; ++k) v.push_back (pre + std::string (k < 10 ? "0" : "") + std::to_string (k));
        return v;
    }();
    const int g = what == 't' ? 0 : (what == 'u' ? 1 : 2);
    return ids[(size_t) (g * kMaxNodes + std::clamp (i, 0, kMaxNodes - 1))];
}

/** The FAST, SLOW, STOP and REVERSE lanes (0.5). */
inline const char* fxLaneName (int k) { static const char* n[] = { "FAST", "SLOW", "STOP", "REVERSE" }; return n[std::clamp (k, 0, kNumFxLanes - 1)]; }
/** Their ids: "fast_n" is how many nodes, then fast_t01, fast_u01, fast_b01 and so on. */
inline const std::string& fxLaneId (int lane, char what, int i)
{
    static const std::vector<std::string> ids = []
    {
        std::vector<std::string> v;
        for (const char* pre : { "fast", "slow", "stop", "rev" })
        {
            v.push_back (std::string (pre) + "_n");
            for (const char* w : { "_t", "_u", "_b" })
                for (int k = 1; k <= kFxNodes; ++k) v.push_back (pre + std::string (w) + (k < 10 ? "0" : "") + std::to_string (k));
        }
        return v;
    }();
    const int per = 1 + 3 * kFxNodes;
    const int base = std::clamp (lane, 0, kNumFxLanes - 1) * per;
    if (what == 'n') return ids[(size_t) base];
    const int g = what == 't' ? 0 : (what == 'u' ? 1 : 2);
    return ids[(size_t) (base + 1 + g * kFxNodes + std::clamp (i, 0, kFxNodes - 1))];
}
/** Pad rows (0.5): pr_<pad>_<word>, each word holds 16 of the 1/8 steps as bits. */
inline const std::string& padRowId (int move, int word)
{
    static const std::vector<std::string> ids = []
    {
        std::vector<std::string> v;
        for (int m = 0; m < 6; ++m)
            for (int w = 0; w < kPadRowWords; ++w) v.push_back ("pr_" + std::to_string (m) + "_" + std::to_string (w));
        return v;
    }();
    return ids[(size_t) (std::clamp (move, 0, 5) * kPadRowWords + std::clamp (word, 0, kPadRowWords - 1))];
}
inline const std::string& padRowOnId (int move)
{
    static const std::vector<std::string> ids { "pr_on_0", "pr_on_1", "pr_on_2", "pr_on_3", "pr_on_4", "pr_on_5" };
    return ids[(size_t) std::clamp (move, 0, 5)];
}
inline const std::string& holdId (int move)
{
    static const std::vector<std::string> ids { "hold_spin", "hold_brake", "hold_half", "hold_repeat", "hold_reverse", "gl_rate" };
    return ids[(size_t) std::clamp (move, 0, 5)];
}
/** HOLD lengths for the first five pads. AUTO plays the way GLIS did before 0.5. */
inline const std::vector<std::string>& holdNames()
{
    static const std::vector<std::string> t { "AUTO", "1/32", "1/16", "1/8", "1 BEAT", "1/2 BAR", "1 BAR", "2 BARS" };
    return t;
}
/** A HOLD length in quarter notes (0 = AUTO), for a bar this many quarter notes long. */
inline double holdQ (int i, double barQ) noexcept
{
    switch (i)
    {
        case 1: return 0.125; case 2: return 0.25; case 3: return 0.5; case 4: return 1.0;
        case 5: return 0.5 * barQ; case 6: return barQ; case 7: return 2.0 * barQ;
        default: return 0.0;
    }
}

/** The moves, in pad order. */
inline const char* moveId (int m)   { static const char* k[] = { "mv_spin", "mv_brake", "mv_half", "mv_repeat", "mv_reverse", "mv_glitch" }; return k[std::clamp (m, 0, kNumMoves - 1)]; }
inline const char* moveName (int m) { static const char* k[] = { "SPINBACK", "BRAKE", "HALF", "REPEAT", "REVERSE", "GLITCH" }; return k[std::clamp (m, 0, kNumMoves - 1)]; }

/** Chop step kinds. */
enum Chop { chopNone = 0, chopRepeat, chopGate, chopSkip, chopGlitch };
inline const std::vector<std::string>& chopNames()
{
    static const std::vector<std::string> t { "-", "RPT", "GATE", "SKIP", "GLCH" };
    return t;
}

/** The time lane stores each point as a height from 0 to 1, with even room for each kind of speed:
    0 = reverse at normal speed, 0.25 = stopped, 0.5 = half speed, 0.75 = normal speed, 1 = double speed. */
inline float laneToSpeed (float u) noexcept
{
    u = std::clamp (u, 0.0f, 1.0f);
    if (u < 0.25f) return -1.0f + 4.0f * u;
    if (u < 0.75f) return 2.0f * (u - 0.25f);
    return 1.0f + 4.0f * (u - 0.75f);
}
inline float speedToLane (float s) noexcept
{
    s = std::clamp (s, -1.0f, 2.0f);
    if (s < 0.0f) return (s + 1.0f) * 0.25f;
    if (s < 1.0f) return 0.25f + s * 0.5f;
    return 0.75f + (s - 1.0f) * 0.25f;
}
constexpr float kLaneNormal = 0.75f;

/** Which pad a MIDI note plays, or -1. The six pad keys work in every octave, counted from PAD KEY. */
inline int padForNote (int note, int padKey) noexcept
{
    const int d = ((note - padKey) % 12 + 12) % 12;
    return d < kNumMoves ? d : -1;
}


} // namespace glis::legacy
