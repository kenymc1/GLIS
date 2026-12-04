#pragma once
// GLIS - factory presets. Each lists only what differs from the defaults; the lane and the chop steps are
// built from short descriptions below. Presets never touch INPUT, OUTPUT, PAD KEY, QUANTISE or LATCH:
// those belong to your session.
#include "ParamDefs.h"
#include "Shapes.h"

namespace glis
{
struct FactoryPreset
{
    const char* name;
    const char* category;   // BASICS, STOPS, CHOPS, GRAINS, LO-FI, a group per MODE, REVERSE, RHYTHM or DJ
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
inline Lane bendRunLane (Lane l, int from, int to, float a, float b, float power) { return shapebits::bendRun (l, from, to, a, b, power); }

/** A lane from the SHAPES library, by name. */
inline Lane shape (const char* name)
{
    for (const auto& sh : shapes()) if (std::string (sh.name) == name) return sh.make();
    return flat (1.0f);
}
/** The same chop on every `every`th step from `from`, up to `to` (inclusive). */
inline std::vector<std::pair<int, int>> every (int every, int from, int to, int kind)
{
    std::vector<std::pair<int, int>> c;
    for (int i = from; i <= to; i += every) c.push_back ({ i, kind });
    return c;
}
inline std::vector<std::pair<int, int>> join (std::vector<std::pair<int, int>> a, const std::vector<std::pair<int, int>>& b)
{
    a.insert (a.end(), b.begin(), b.end());
    return a;
}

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
        v.push_back ({ "Init", "BASICS", "NORMAL SPEED", { { "grid", 3 }, { "catch_up", 1 } } });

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

        // ================================================================ added in 0.3
        // grid: 1 = 1/4, 2 = 1/8, 3 = 1/16. mode: 1 PURE, 2 DUSTY, 3 WARBLE, 4 HAZE, 5 SHRED, 6 JET, 7 GHOST.

        // ---------------------------------------------------------------- PURE
        v.push_back ({ "Clean Brake", "PURE", "SPOTLESS STOP, BACK ON THE ONE",
            make (shape ("End Stop"), {}, { { "mode", 1 }, { "grid", 3 } }) });
        v.push_back ({ "Clean Half Bar", "PURE", "HALF, THEN WHOLE",
            make (shape ("Half Then Whole"), {}, { { "mode", 1 }, { "grid", 3 }, { "glide", 0 } }) });
        v.push_back ({ "Clean Dive", "PURE", "OCTAVE SLIDE, NO COLOUR",
            make (shape ("Octave Dive"), {}, { { "mode", 1 }, { "macro_2", 75 }, { "grid", 3 } }) });
        v.push_back ({ "Mid Bar Brake", "PURE", "STOPS ON BEAT 4, DROPS BACK IN",
            make (shape ("Mid Brake"), {}, { { "mode", 1 }, { "grid", 3 } }) });
        v.push_back ({ "Sink And Rise", "PURE", "DIPS TO HALF AND BACK",
            make (shape ("Sink And Rise"), {}, { { "mode", 1 }, { "macro_3", 70 }, { "grid", 3 } }) });
        v.push_back ({ "Wide Rush", "PURE", "DOUBLE TIME FILL, WIDE",
            make (shape ("Rush"), {}, { { "mode", 1 }, { "macro_3", 85 }, { "glide", 0 }, { "grid", 3 } }) });
        v.push_back ({ "Quarter Stops", "PURE", "STOPS ON THE 1/4 GRID",
            make (flat (1.0f), every (2, 1, 7, chopGate), { { "mode", 1 }, { "grid", 1 } }) });
        v.push_back ({ "Push Pull Clean", "PURE", "LEANS INTO EVERY BAR",
            make (shape ("Push Pull"), {}, { { "mode", 1 }, { "grid", 3 } }) });

        // ---------------------------------------------------------------- DUSTY
        v.push_back ({ "Dusty Loop", "DUSTY", "OLD SAMPLER, HALF-TIME TAIL",
            make (shape ("Whole Then Half"), {}, { { "mode", 2 }, { "grid", 3 }, { "glide", 0 } }) });
        v.push_back ({ "Crate Digger", "DUSTY", "MUFFLED AND CRUNCHED",
            make (flat (1.0f), { { 30, chopRepeat }, { 31, chopRepeat } }, { { "mode", 2 }, { "macro_1", 70 }, { "macro_3", 70 }, { "grid", 3 } }) });
        v.push_back ({ "Dust Stop", "DUSTY", "LO-FI STOP ON THE LAST BEAT",
            make (shape ("End Stop"), {}, { { "mode", 2 }, { "macro_2", 70 }, { "grid", 3 } }) });
        v.push_back ({ "Bitter Drag", "DUSTY", "THREE-QUARTER SPEED, GRITTY",
            make (flat (0.75f), {}, { { "mode", 2 }, { "macro_1", 85 }, { "pattern", 0 } }) });
        v.push_back ({ "Boom Bap Chop", "DUSTY", "1/8 REPEATS, KICK STAYS DRY",
            make (flat (1.0f), { { 3, chopRepeat }, { 7, chopRepeat }, { 14, chopRepeat }, { 15, chopRepeat } },
                  { { "mode", 2 }, { "grid", 2 }, { "low_keep", 130 } }) });
        v.push_back ({ "Dust Freeze", "DUSTY", "FREEZES ON BEAT 2",
            make (shape ("Freeze Frame"), {}, { { "mode", 2 }, { "glide", 0 }, { "grid", 3 } }) });
        v.push_back ({ "Telephone Tape", "DUSTY", "THIN, CRUSHED, DRAGGING",
            make (shape ("Drunk Walk"), {}, { { "mode", 2 }, { "macro_1", 60 }, { "macro_2", 90 }, { "tone", 6 }, { "glide", 0 } }) });
        v.push_back ({ "Stutter Dust", "DUSTY", "GATED 1/16S WITH GRIT",
            make (flat (1.0f), every (4, 2, 30, chopGate), { { "mode", 2 }, { "grid", 3 } }) });

        // ---------------------------------------------------------------- WARBLE
        v.push_back ({ "Melted Cassette", "WARBLE", "WOBBLES ALL OVER",
            make (flat (1.0f), {}, { { "mode", 3 }, { "macro_1", 80 } }) });
        v.push_back ({ "Warble Stop", "WARBLE", "WOBBLES, THEN STOPS",
            make (shape ("End Stop"), {}, { { "mode", 3 }, { "grid", 3 } }) });
        v.push_back ({ "Seasick Tape", "WARBLE", "SLOW WAVE, WARM ECHO",
            make (shape ("Seasick"), {}, { { "mode", 3 }, { "macro_3", 50 } }) });
        v.push_back ({ "Warped Record", "WARBLE", "FAST WOW, LIKE A BENT VINYL",
            make (shape ("Wow Ride"), {}, { { "mode", 3 }, { "macro_1", 35 } }) });
        v.push_back ({ "Woozy Half", "WARBLE", "HALF SPEED, SWAYING",
            make (flat (0.5f), {}, { { "mode", 3 }, { "macro_1", 65 }, { "macro_2", 70 } }) });
        v.push_back ({ "Lullaby Drift", "WARBLE", "SOFT, SLOW, SLEEPY",
            make (shape ("Slow Fade Stop"), {}, { { "mode", 3 }, { "macro_2", 90 }, { "macro_3", 40 }, { "pattern", 2 } }) });
        v.push_back ({ "Wobble Gate", "WARBLE", "WARBLE WITH 1/8 CUTS",
            make (flat (1.0f), every (2, 1, 15, chopGate), { { "mode", 3 }, { "grid", 2 } }) });

        // ---------------------------------------------------------------- HAZE
        v.push_back ({ "Morning Haze", "HAZE", "A SOFT BLUR",
            make (flat (1.0f), {}, { { "mode", 4 }, { "mix", 70 } }) });
        v.push_back ({ "Slow Smear", "HAZE", "HALF SPEED, SMEARED",
            make (flat (0.5f), {}, { { "mode", 4 }, { "macro_1", 70 } }) });
        v.push_back ({ "Hazy Freeze", "HAZE", "HOLDS ON BEAT 2 AND HANGS",
            make (shape ("Freeze Frame"), {}, { { "mode", 4 }, { "macro_2", 65 }, { "glide", 0 } }) });
        v.push_back ({ "Trails Behind", "HAZE", "ECHOES THAT FOLLOW YOU",
            make (shape ("Mid Brake"), {}, { { "mode", 4 }, { "macro_2", 85 }, { "mix", 75 } }) });
        v.push_back ({ "Reverse Mist", "HAZE", "BACKWARDS AND BLURRED",
            make (flat (-1.0f), {}, { { "mode", 4 }, { "pattern", 0 }, { "mix", 60 } }) });
        v.push_back ({ "Cloud Drop", "HAZE", "SINKS INTO A CLOUD",
            make (shape ("Slow Fade Stop"), {}, { { "mode", 4 }, { "macro_3", 80 }, { "pattern", 2 } }) });
        v.push_back ({ "Sunlit Swell", "HAZE", "BRIGHT, WIDE AND DREAMY",
            make (shape ("Sink And Rise"), {}, { { "mode", 4 }, { "macro_3", 95 }, { "macro_2", 40 } }) });

        // ---------------------------------------------------------------- SHRED
        v.push_back ({ "Shred Fill", "SHRED", "GLITCHES INTO THE NEXT BAR",
            make (shape ("Rush"), join (every (1, 28, 31, chopGlitch), {}), { { "mode", 5 }, { "grid", 3 } }) });
        v.push_back ({ "Buzz Saw", "SHRED", "TINY GRAINS, A BUZZING EDGE",
            make (flat (1.0f), {}, { { "mode", 5 }, { "macro_1", 95 }, { "macro_4", 30 } }) });
        v.push_back ({ "Scatter Brain", "SHRED", "RANDOM GRAINS EVERYWHERE",
            make (shape ("Drunk Walk"), {}, { { "mode", 5 }, { "macro_2", 90 }, { "glide", 0 } }) });
        v.push_back ({ "Fifth Shards", "SHRED", "SHARDS A FIFTH UP",
            make (flat (1.0f), every (4, 3, 31, chopGlitch), { { "mode", 5 }, { "macro_3", 83 }, { "grid", 3 }, { "mix", 70 } }) });
        v.push_back ({ "Broken Radio", "SHRED", "CRUNCHED AND STUTTERING",
            make (shape ("Stutter Stops"), {}, { { "mode", 5 }, { "macro_4", 80 }, { "glide", 0 } }) });
        v.push_back ({ "Octave Down Shred", "SHRED", "SHREDS AN OCTAVE DOWN",
            make (flat (1.0f), { { 6, chopGlitch }, { 14, chopGlitch }, { 22, chopGlitch }, { 30, chopGlitch } },
                  { { "mode", 5 }, { "macro_3", 0 }, { "grid", 3 } }) });
        v.push_back ({ "Data Rain", "SHRED", "1/8 GLITCHES, CRUSHED",
            make (flat (1.0f), every (2, 1, 15, chopGlitch), { { "mode", 5 }, { "macro_4", 60 }, { "grid", 2 } }) });

        // ---------------------------------------------------------------- JET
        v.push_back ({ "Jet Pass", "JET", "A SLOW 4-BAR SWEEP",
            make (flat (1.0f), {}, { { "mode", 6 }, { "macro_3", 0 } }) });
        v.push_back ({ "Jet Brake", "JET", "SWEEPS INTO A STOP",
            make (shape ("End Stop"), {}, { { "mode", 6 }, { "macro_2", 60 }, { "grid", 3 } }) });
        v.push_back ({ "Metal Comb", "JET", "RINGING, FAST SWEEP",
            make (flat (1.0f), {}, { { "mode", 6 }, { "macro_2", 92 }, { "macro_3", 80 } }) });
        v.push_back ({ "Takeoff", "JET", "CLIMBS FROM ZERO, SWEEPING",
            make (shape ("Climb From Zero"), {}, { { "mode", 6 }, { "macro_1", 90 } }) });
        v.push_back ({ "Jet Scratch", "JET", "SCRATCHES THROUGH A COMB",
            make (shape ("Scratch Run"), {}, { { "mode", 6 }, { "macro_3", 100 }, { "glide", 1 } }) });
        v.push_back ({ "Phase Drift", "JET", "GENTLE SWEEP, SLOW WAVE",
            make (shape ("Seasick"), {}, { { "mode", 6 }, { "macro_1", 40 }, { "macro_2", 30 }, { "macro_3", 20 } }) });
        v.push_back ({ "Hollow Half", "JET", "HALF SPEED IN A TUBE",
            make (flat (0.5f), {}, { { "mode", 6 }, { "macro_2", 75 }, { "pattern", 0 } }) });

        // ---------------------------------------------------------------- GHOST
        v.push_back ({ "Ghost Octave", "GHOST", "AN OCTAVE UP, HOVERING",
            make (flat (1.0f), {}, { { "mode", 7 }, { "macro_1", 100 }, { "mix", 55 } }) });
        v.push_back ({ "Low Ghost", "GHOST", "AN OCTAVE DOWN, IN KEY",
            make (flat (1.0f), {}, { { "mode", 7 }, { "macro_1", 0 }, { "mix", 60 } }) });
        v.push_back ({ "Frozen Choir", "GHOST", "FREEZES IN KEY, A FIFTH UP",
            make (shape ("Freeze Frame"), {}, { { "mode", 7 }, { "macro_1", 83 }, { "macro_2", 60 }, { "glide", 0 } }) });
        v.push_back ({ "Ghost Stop", "GHOST", "STOPS WITHOUT DROPPING PITCH",
            make (shape ("End Stop"), {}, { { "mode", 7 }, { "grid", 3 } }) });
        v.push_back ({ "Haunted Half", "GHOST", "HALF SPEED, STILL IN KEY",
            make (flat (0.5f), {}, { { "mode", 7 }, { "macro_2", 50 }, { "macro_3", 70 } }) });
        v.push_back ({ "Reverse Spirit", "GHOST", "BACKWARDS, IN KEY, AIRY",
            make (shape ("Flip Flop"), {}, { { "mode", 7 }, { "macro_3", 85 }, { "glide", 0 } }) });
        v.push_back ({ "Fourth Below", "GHOST", "A FOURTH DOWN, FLOATING",
            make (flat (1.0f), {}, { { "mode", 7 }, { "macro_1", 33 }, { "macro_2", 45 }, { "mix", 50 } }) });

        // ---------------------------------------------------------------- REVERSE
        v.push_back ({ "Flip Flop", "REVERSE", "EVERY OTHER BEAT BACKWARDS",
            make (shape ("Flip Flop"), {}, { { "glide", 0 }, { "grid", 3 }, { "tape_on", 0 } }) });
        v.push_back ({ "Swell Back", "REVERSE", "REVERSE INTO THE BAR LINE",
            make (shape ("Swell Back"), {}, { { "grid", 3 }, { "filter_amt", 40 } }) });
        v.push_back ({ "Rewind Burst", "REVERSE", "FAST REWIND ON BEAT 4",
            make (shape ("Rewind Burst"), {}, { { "glide", 0 }, { "grid", 3 } }) });
        v.push_back ({ "Tail Flip", "REVERSE", "LAST BEAT FLIPS",
            make (shape ("Tail Flip"), {}, { { "glide", 0 }, { "grid", 3 }, { "echo_on", 1 }, { "echo_amt", 30 } }) });
        v.push_back ({ "Backwards Bar", "REVERSE", "BAR TWO PLAYS BACKWARDS",
            make (set (flat (1.0f), 16, 31, -1.0f), {}, { { "glide", 0 }, { "grid", 3 }, { "keep_key", 1 }, { "size", 180 } }) });
        v.push_back ({ "Mirror Quarters", "REVERSE", "1/4 FORWARD, 1/4 BACK",
            make (shape ("Flip Flop"), {}, { { "glide", 0 }, { "grid", 1 }, { "pattern", 0 }, { "tape_on", 0 } }) });

        // ---------------------------------------------------------------- RHYTHM
        v.push_back ({ "Gallop", "RHYTHM", "PUSH AND PULL ON EVERY BEAT",
            make (shape ("Gallop"), {}, { { "glide", 0 }, { "grid", 3 }, { "tape_on", 0 } }) });
        v.push_back ({ "Heartbeat", "RHYTHM", "TWO LURCHES AND A REST",
            make (shape ("Heartbeat"), {}, { { "glide", 0 }, { "grid", 3 } }) });
        v.push_back ({ "Offbeat Holds", "RHYTHM", "TINY STOPS ON THE OFFBEATS",
            make (shape ("Stutter Stops"), {}, { { "glide", 0 }, { "grid", 3 }, { "tape_on", 0 } }) });
        v.push_back ({ "Eighth Gate", "RHYTHM", "1/8 ON, 1/8 OFF",
            make (flat (1.0f), every (2, 1, 15, chopGate), { { "grid", 2 }, { "tape_on", 0 }, { "filter_on", 0 } }) });
        v.push_back ({ "Quarter Repeat", "RHYTHM", "REPEATS BEAT 4",
            make (flat (1.0f), { { 3, chopRepeat }, { 7, chopRepeat } }, { { "grid", 1 }, { "tape_on", 0 } }) });
        v.push_back ({ "Triplet Trip", "RHYTHM", "SKIPS AND DRAGS",
            make (shape ("Drunk Walk"), { { 5, chopSkip }, { 11, chopSkip }, { 21, chopSkip }, { 27, chopSkip } }, { { "grid", 3 }, { "glide", 0 } }) });
        v.push_back ({ "Roll Out", "RHYTHM", "1/16 ROLL INTO THE NEXT BAR",
            make (flat (1.0f), every (1, 24, 31, chopRepeat), { { "grid", 3 }, { "tape_on", 0 }, { "size", 40 } }) });
        v.push_back ({ "Eighth Roll", "RHYTHM", "1/8 ROLL ON THE LAST BAR",
            make (flat (1.0f), every (1, 12, 15, chopRepeat), { { "grid", 2 }, { "tape_on", 0 } }) });
        v.push_back ({ "Skip Rope", "RHYTHM", "SKIPS EVERY THIRD 1/16",
            make (flat (1.0f), every (3, 2, 29, chopSkip), { { "grid", 3 }, { "tape_on", 0 } }) });

        // ---------------------------------------------------------------- DJ
        v.push_back ({ "DJ Brake", "DJ", "PULL THE PLUG ON THE LAST BAR",
            make (bendRunLane (flat (1.0f), 16, 31, 1.0f, 0.0f, 0.5f), {}, { { "grid", 3 }, { "tape_amt", 30 }, { "filter_amt", 70 } }) });
        v.push_back ({ "Rewind Selecta", "DJ", "REWIND, THEN BACK IN",
            make (set (flat (1.0f), 24, 31, -2.5f), {}, { { "glide", 0 }, { "grid", 3 }, { "tape_amt", 30 } }) });
        v.push_back ({ "Stall And Start", "DJ", "STALLS, THEN SPINS BACK UP",
            make (shape ("Stall And Start"), {}, { { "grid", 3 }, { "tape_amt", 45 } }) });
        v.push_back ({ "Power Cut", "DJ", "DROPS DEAD AT THE END",
            make (shape ("Power Cut"), {}, { { "glide", 0 }, { "grid", 3 }, { "tape_amt", 20 } }) });
        v.push_back ({ "Baby Scratch", "DJ", "QUICK SCRATCHES ON BAR TWO",
            make (shape ("Scratch Run"), {}, { { "grid", 3 }, { "size", 45 }, { "tape_on", 0 } }) });
        v.push_back ({ "Spinback Exit", "DJ", "SPINS BACK ON THE LAST BEAT",
            make (set (flat (1.0f), 28, 31, -3.0f), {}, { { "glide", 0 }, { "grid", 3 }, { "filter_amt", 60 } }) });
        v.push_back ({ "Turntable Start", "DJ", "THE PLATTER COMES UP TO SPEED",
            make (shape ("Climb From Zero"), {}, { { "grid", 3 }, { "tape_amt", 35 }, { "filter_amt", 55 } }) });
        v.push_back ({ "Half Drop", "DJ", "DROPS TO HALF ON BAR TWO",
            make (shape ("Whole Then Half"), {}, { { "glide", 0 }, { "grid", 3 }, { "tape_amt", 40 } }) });

        // ---------------------------------------------------------------- more STOPS, GRAINS and LO-FI
        v.push_back ({ "Quarter Brake", "STOPS", "BRAKES ON THE LAST BEAT",
            make (bendRunLane (flat (1.0f), 28, 31, 1.0f, 0.0f, 0.6f), {}, { { "grid", 1 }, { "tape_amt", 45 } }) });
        v.push_back ({ "Fade To Nothing", "STOPS", "SINKS OVER FOUR BARS",
            make (shape ("Slow Fade Stop"), {}, { { "pattern", 2 }, { "tape_amt", 55 }, { "filter_amt", 70 } }) });
        v.push_back ({ "Double Stop", "STOPS", "STOPS AT THE END OF BOTH BARS",
            make (bendRunLane (bendRunLane (flat (1.0f), 12, 15, 1.0f, 0.0f, 0.7f), 28, 31, 1.0f, 0.0f, 0.7f), {}, { { "grid", 3 } }) });
        v.push_back ({ "Grain Cloud", "GRAINS", "LONG GRAINS, SCATTERED",
            make (flat (1.0f), {}, { { "size", 400 }, { "scatter", 60 }, { "smooth", 100 }, { "width", 180 }, { "mix", 65 } }) });
        v.push_back ({ "Fifth Halo", "GRAINS", "A FIFTH UP, FED BACK",
            make (flat (1.0f), {}, { { "keep_key", 1 }, { "pitch", 7 }, { "regrab", 40 }, { "size", 170 }, { "mix", 40 } }) });
        v.push_back ({ "Grain Freeze Bar", "GRAINS", "BAR TWO FREEZES IN KEY",
            make (set (flat (1.0f), 16, 31, 0.0f), {}, { { "keep_key", 1 }, { "size", 260 }, { "scatter", 30 }, { "glide", 0 }, { "grid", 3 } }) });
        v.push_back ({ "VHS Sway", "LO-FI", "WOBBLY, SOFT, CRUSHED",
            make (shape ("Seasick"), {}, { { "tape_amt", 85 }, { "crush_on", 1 }, { "crush_amt", 25 }, { "tone", -4 } }) });
        v.push_back ({ "Bedroom Tape", "LO-FI", "WARM, SLOW, A LITTLE BROKEN",
            make (flat (0.9f), { { 30, chopGate } }, { { "tape_amt", 75 }, { "filter_amt", 55 }, { "tone", -3 }, { "grid", 3 } }) });
        v.push_back ({ "Eight Bit Brake", "LO-FI", "CRUSHED TO A STOP",
            make (shape ("End Stop"), {}, { { "crush_on", 1 }, { "crush_amt", 70 }, { "tape_on", 0 }, { "grid", 3 } }) });

        // CATCH UP (0.3) keeps every factory preset on the beat after its bends and chops
        for (auto& pr : v)
        {
            bool has = false;
            for (auto& [id, val] : pr.values) has = has || id == "catch_up";
            if (! has) pr.values.push_back ({ "catch_up", 1.0f });
        }
        return v;
    }();
    return list;
}
} // namespace glis
