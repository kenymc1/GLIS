#pragma once
// GLIS - factory presets. Each lists only what differs from the defaults; the lane and the chop steps are
// built from short descriptions below. Presets never touch INPUT, OUTPUT, PAD KEY, QUANTISE or LATCH:
// those belong to your session.
#include "ParamDefs.h"

namespace glis
{
struct FactoryPreset
{
    const char* name;
    const char* category;   // BASICS, STOPS, CHOPS, GRAINS or LO-FI
    const char* tag;        // short line next to the name
    std::vector<std::pair<std::string, float>> values;
};

namespace presetbits
{
using V = std::vector<std::pair<std::string, float>>;
using Lane = std::array<float, kNumPoints>;   // speeds, 1 = normal

inline Lane flat (float s) { Lane l; l.fill (s); return l; }
/** Sets points from..to (inclusive) to a straight run from speed a to speed b. */
inline Lane ramp (Lane l, int from, int to, float a, float b)
{
    for (int i = from; i <= to; ++i)
    {
        const float x = to > from ? (float) (i - from) / (float) (to - from) : 1.0f;
        l[(size_t) i] = a + (b - a) * x;
    }
    return l;
}
inline Lane set (Lane l, int from, int to, float s) { return ramp (l, from, to, s, s); }

inline V make (const Lane& lane, std::vector<std::pair<int, int>> chops, V rest)
{
    V v;
    for (int i = 0; i < kNumPoints; ++i) v.push_back ({ laneId (i), speedToLane (lane[(size_t) i]) });
    for (auto [step, kind] : chops) v.push_back ({ chopId (step), (float) kind });
    v.insert (v.end(), rest.begin(), rest.end());
    return v;
}
} // namespace presetbits

inline const std::vector<FactoryPreset>& factoryPresets()
{
    using namespace presetbits;
    static const std::vector<FactoryPreset> list = []
    {
        std::vector<FactoryPreset> v;
        v.push_back ({ "Init", "BASICS", "NORMAL SPEED", {} });

        // ---------------------------------------------------------------- BASICS
        v.push_back ({ "Half Time Haze", "BASICS", "HALF SPEED, WARM TAPE",
            make (flat (0.5f), {}, { { "tape_amt", 55 }, { "filter_amt", 45 }, { "size", 140 } }) });
        v.push_back ({ "Double Dutch", "BASICS", "2X BURSTS ON THE OFFBEATS",
            make (set (set (flat (1.0f), 12, 15, 2.0f), 28, 31, 2.0f), {}, { { "glide", 0 }, { "size", 60 } }) });
        v.push_back ({ "Slow Down 4 Bars", "BASICS", "SLIDES DOWN AN OCTAVE",
            make (ramp (flat (1.0f), 0, 31, 1.0f, 0.5f), {}, { { "pattern", 2 }, { "tape_amt", 40 } }) });
        v.push_back ({ "Wobble Tape", "BASICS", "WOWED-OUT CASSETTE",
            make ([] { Lane l; for (int i = 0; i < kNumPoints; ++i) l[(size_t) i] = 1.0f + 0.12f * (float) std::sin (i * 0.785398f); return l; }(),
                  {}, { { "tape_amt", 90 }, { "filter_amt", 35 }, { "pattern", 0 } }) });

        // ---------------------------------------------------------------- STOPS
        v.push_back ({ "Tape Stop Bar", "STOPS", "STOPS ON THE LAST HALF BAR",
            make (ramp (flat (1.0f), 24, 31, 1.0f, 0.0f), {}, { { "tape_amt", 45 }, { "filter_amt", 60 } }) });
        v.push_back ({ "Spin Up", "STOPS", "SPINS UP EVERY TWO BARS",
            make (ramp (flat (1.0f), 0, 7, 0.0f, 1.0f), {}, { { "tape_amt", 40 } }) });
        v.push_back ({ "Backspin Tail", "STOPS", "REVERSE ON THE LAST BEAT",
            make (set (flat (1.0f), 28, 31, -1.0f), {}, { { "glide", 0 }, { "filter_amt", 40 } }) });
        v.push_back ({ "Stop Start", "STOPS", "STOP, THEN SPIN BACK UP",
            make (ramp (ramp (flat (1.0f), 8, 13, 1.0f, 0.0f), 14, 19, 0.0f, 1.0f), {}, { { "tape_amt", 50 }, { "filter_amt", 55 } }) });

        // ---------------------------------------------------------------- CHOPS
        v.push_back ({ "Stutter Gate", "CHOPS", "GATED 1/16 CHOPS",
            make (flat (1.0f), { { 3, chopGate }, { 7, chopGate }, { 11, chopGate }, { 14, chopGate }, { 19, chopGate },
                                 { 23, chopGate }, { 27, chopGate }, { 29, chopGate }, { 30, chopGate } }, { { "tape_on", 0 } }) });
        v.push_back ({ "Repeat Fill", "CHOPS", "ROLLS INTO THE NEXT PATTERN",
            make (flat (1.0f), { { 24, chopRepeat }, { 25, chopRepeat }, { 26, chopRepeat }, { 27, chopRepeat },
                                 { 28, chopRepeat }, { 29, chopRepeat }, { 30, chopGlitch }, { 31, chopGlitch } },
                  { { "tape_on", 0 }, { "size", 40 } }) });
        v.push_back ({ "Scratch Hands", "CHOPS", "SCRATCHES ON BAR TWO",
            make ([] { Lane l = flat (1.0f); for (int i = 16; i < 32; ++i) l[(size_t) i] = (i / 2) % 2 == 0 ? 1.8f : -1.0f; return l; }(),
                  { { 24, chopRepeat } }, { { "glide", 1 }, { "size", 50 }, { "tape_on", 0 } }) });
        v.push_back ({ "Skip Jumper", "CHOPS", "DRAGS, THEN CATCHES UP",
            make (set (flat (1.0f), 0, 15, 0.75f), { { 16, chopSkip }, { 17, chopSkip }, { 20, chopGate }, { 28, chopSkip } },
                  { { "glide", 0 } }) });
        v.push_back ({ "Bass Safe Chop", "CHOPS", "KICK AND BASS STAY DRY",
            make (set (flat (1.0f), 28, 31, 0.5f), { { 6, chopGate }, { 14, chopRepeat }, { 22, chopGate }, { 30, chopGlitch } },
                  { { "low_keep", 150 }, { "glide", 0 } }) });

        // ---------------------------------------------------------------- GRAINS
        v.push_back ({ "Frozen Keys", "GRAINS", "FREEZES, STAYS IN KEY",
            make (set (flat (1.0f), 12, 19, 0.0f), {}, { { "keep_key", 1 }, { "size", 220 }, { "smooth", 100 }, { "scatter", 25 }, { "glide", 0 } }) });
        v.push_back ({ "Octave Ghost", "GRAINS", "SHIMMER ECHOES AN OCTAVE UP",
            make (flat (1.0f), {}, { { "keep_key", 1 }, { "pitch", 12 }, { "regrab", 35 }, { "echo_on", 1 }, { "echo_amt", 40 },
                                     { "mix", 45 }, { "scatter", 20 }, { "size", 160 }, { "width", 160 } }) });
        v.push_back ({ "Reverse Swell", "GRAINS", "THE WHOLE PATTERN BACKWARDS",
            make (flat (-1.0f), {}, { { "keep_key", 1 }, { "size", 300 }, { "smooth", 100 }, { "echo_on", 1 }, { "echo_amt", 30 }, { "pattern", 0 } }) });
        v.push_back ({ "Glitch Cascade", "GRAINS", "GRAIN BURSTS + CRUSH",
            make (set (flat (1.0f), 20, 23, 1.5f), { { 5, chopGlitch }, { 13, chopGlitch }, { 21, chopGlitch }, { 29, chopGlitch }, { 30, chopGlitch } },
                  { { "scatter", 40 }, { "size", 45 }, { "smooth", 35 }, { "crush_on", 1 }, { "crush_amt", 35 }, { "tape_on", 0 } }) });

        // ---------------------------------------------------------------- LO-FI
        v.push_back ({ "Lo-Fi Drag", "LO-FI", "SLOW AND CRUSHED",
            make (flat (0.75f), {}, { { "crush_on", 1 }, { "crush_amt", 55 }, { "filter_amt", 70 }, { "tape_amt", 70 } }) });
        v.push_back ({ "Dusty Brake", "LO-FI", "BRAKES INTO A DUSTY ECHO",
            make (ramp (flat (1.0f), 20, 31, 1.0f, 0.0f), {}, { { "crush_on", 1 }, { "crush_amt", 30 }, { "echo_on", 1 }, { "echo_amt", 45 },
                                                               { "tape_amt", 65 }, { "filter_amt", 75 } }) });
        return v;
    }();
    return list;
}
} // namespace glis
