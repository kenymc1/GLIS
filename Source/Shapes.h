#pragma once
// GLIS - the SHAPES library: ready-made speed curves to drop onto the time lane in one click.
// Each is 32 speeds across the pattern (1 = normal, 0.5 = half, 0 = stopped, -1 = reverse, 2 = double).
#include <array>
#include <cmath>
#include <functional>
#include <vector>
#include "ParamDefs.h"

namespace glis
{
using LaneSpeeds = std::array<float, kNumPoints>;

struct Shape
{
    const char* name;
    const char* group;   // STOPS, SPEED, REVERSE, RHYTHM or DRIFT
    const char* line;    // what it does, in a few words
    std::function<LaneSpeeds()> make;
};

namespace shapebits
{
inline LaneSpeeds flat (float s) { LaneSpeeds l; l.fill (s); return l; }
/** points from..to (inclusive) bend from a to b; power > 1 starts gently, < 1 starts fast. */
inline LaneSpeeds bendRun (LaneSpeeds l, int from, int to, float a, float b, float power = 1.0f)
{
    for (int i = from; i <= to; ++i)
    {
        float x = to > from ? (float) (i - from) / (float) (to - from) : 1.0f;
        x = std::pow (x, power);
        l[(size_t) i] = a + (b - a) * x;
    }
    return l;
}
inline LaneSpeeds hold (LaneSpeeds l, int from, int to, float s) { return bendRun (l, from, to, s, s); }
} // namespace shapebits

inline const std::vector<Shape>& shapes()
{
    using namespace shapebits;
    static const std::vector<Shape> list = []
    {
        std::vector<Shape> v;
        // ---- STOPS
        v.push_back ({ "End Stop", "STOPS", "runs normal, then grinds to a halt on the last beat",
                       [] { return hold (bendRun (flat (1.0f), 24, 30, 1.0f, 0.0f, 0.6f), 31, 31, 0.0f); } });
        v.push_back ({ "Mid Brake", "STOPS", "a stop at the end of bar one, then straight back in",
                       [] { return bendRun (flat (1.0f), 10, 15, 1.0f, 0.0f, 0.7f); } });
        v.push_back ({ "Power Cut", "STOPS", "drops dead on the last half beat",
                       [] { return hold (flat (1.0f), 30, 31, 0.0f); } });
        v.push_back ({ "Slow Fade Stop", "STOPS", "sinks the whole pattern down to nothing",
                       [] { return bendRun (flat (1.0f), 0, 31, 1.0f, 0.0f, 2.2f); } });
        v.push_back ({ "Stall And Start", "STOPS", "stalls on beat 3, then spins back up",
                       [] { return bendRun (bendRun (flat (1.0f), 8, 11, 1.0f, 0.0f, 0.7f), 12, 15, 0.0f, 1.0f, 1.6f); } });
        // ---- SPEED
        v.push_back ({ "Climb From Zero", "SPEED", "starts stopped and climbs up to speed",
                       [] { return bendRun (flat (1.0f), 0, 7, 0.0f, 1.0f, 1.8f); } });
        v.push_back ({ "Half Then Whole", "SPEED", "half speed for bar one, normal for bar two",
                       [] { return hold (flat (1.0f), 0, 15, 0.5f); } });
        v.push_back ({ "Whole Then Half", "SPEED", "normal for bar one, half speed for bar two",
                       [] { return hold (flat (1.0f), 16, 31, 0.5f); } });
        v.push_back ({ "Sink And Rise", "SPEED", "dips to half speed and comes back up",
                       [] { auto l = bendRun (flat (1.0f), 0, 15, 1.0f, 0.5f); return bendRun (l, 16, 31, 0.5f, 1.0f); } });
        v.push_back ({ "Rush", "SPEED", "double time on the last beat",
                       [] { return hold (flat (1.0f), 28, 31, 2.0f); } });
        v.push_back ({ "Octave Dive", "SPEED", "slides down an octave over the pattern",
                       [] { return bendRun (flat (1.0f), 0, 31, 1.0f, 0.5f); } });
        // ---- REVERSE
        v.push_back ({ "Tail Flip", "REVERSE", "the last beat plays backwards",
                       [] { return hold (flat (1.0f), 28, 31, -1.0f); } });
        v.push_back ({ "Flip Flop", "REVERSE", "every other beat backwards",
                       [] { LaneSpeeds l = flat (1.0f); for (int b = 1; b < 8; b += 2) l = hold (l, b * 4, b * 4 + 3, -1.0f); return l; } });
        v.push_back ({ "Swell Back", "REVERSE", "reverse that slows into the bar line",
                       [] { return bendRun (flat (1.0f), 24, 31, -1.0f, 0.0f, 0.8f); } });
        v.push_back ({ "Rewind Burst", "REVERSE", "a fast rewind on beat 4",
                       [] { return hold (flat (1.0f), 12, 15, -2.0f); } });
        // ---- RHYTHM
        v.push_back ({ "Scratch Run", "RHYTHM", "forward-back scratches through the last bar",
                       [] { LaneSpeeds l = flat (1.0f); for (int i = 16; i < 32; ++i) l[(size_t) i] = (i % 2 == 0) ? 2.0f : -1.0f; return l; } });
        v.push_back ({ "Gallop", "RHYTHM", "long-short pushes and pulls on every beat",
                       [] { LaneSpeeds l = flat (1.0f); for (int b = 0; b < 8; ++b) { l[(size_t) (b * 4)] = 1.6f; l[(size_t) (b * 4 + 1)] = 1.3f; l[(size_t) (b * 4 + 3)] = 0.5f; } return l; } });
        v.push_back ({ "Stutter Stops", "RHYTHM", "tiny stops on every offbeat",
                       [] { LaneSpeeds l = flat (1.0f); for (int b = 0; b < 8; ++b) l[(size_t) (b * 4 + 2)] = 0.0f; return l; } });
        v.push_back ({ "Push Pull", "RHYTHM", "speeds up into each bar and eases off after",
                       [] { auto l = bendRun (flat (1.0f), 0, 15, 0.7f, 1.4f); return bendRun (l, 16, 31, 0.7f, 1.4f); } });
        v.push_back ({ "Heartbeat", "RHYTHM", "two quick lurches, then a rest, every bar",
                       [] { LaneSpeeds l = flat (1.0f); for (int b : { 0, 16 }) { l[(size_t) b] = 2.0f; l[(size_t) (b + 2)] = 2.0f; l = hold (l, b + 8, b + 11, 0.5f); } return l; } });
        // ---- DRIFT
        v.push_back ({ "Seasick", "DRIFT", "a slow wave around normal speed",
                       [] { LaneSpeeds l; for (int i = 0; i < 32; ++i) l[(size_t) i] = 1.0f + 0.35f * (float) std::sin (2.0 * 3.141592653589793 * i / 32.0); return l; } });
        v.push_back ({ "Drunk Walk", "DRIFT", "lurches a little faster and slower",
                       [] { LaneSpeeds l; const float w[] = { 1.0f, 1.1f, 0.9f, 0.8f, 1.15f, 1.0f, 0.85f, 1.2f };
                            for (int i = 0; i < 32; ++i) l[(size_t) i] = w[(i / 4) % 8]; return l; } });
        v.push_back ({ "Wow Ride", "DRIFT", "fast wobbles, like a warped record",
                       [] { LaneSpeeds l; for (int i = 0; i < 32; ++i) l[(size_t) i] = 1.0f + 0.25f * (float) std::sin (2.0 * 3.141592653589793 * i / 4.0); return l; } });
        v.push_back ({ "Freeze Frame", "DRIFT", "holds still for beat 2 of each bar",
                       [] { return hold (hold (flat (1.0f), 4, 7, 0.0f), 20, 23, 0.0f); } });
        return v;
    }();
    return list;
}
} // namespace glis
