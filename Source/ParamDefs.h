#pragma once
// GLIS - every parameter, its range, default and the plain-language tooltip shown when you hover it.
// One table drives the plugin, the screen, presets, snapshots and RANDOMISE.
// The first eight parameters are the CONTROLLER bank, so they land on the knobs of any MIDI keyboard
// that maps a plugin's first eight parameters (an S49 MK3 in Ableton Live, for one).
#include <array>
#include <string>
#include <vector>
#include <algorithm>
#include <cmath>

namespace glis
{
constexpr int kNumPoints = 32;      // points on the time lane, spread over the pattern
constexpr int kNumSteps = 32;       // chop steps, spread over the pattern
constexpr int kNumMoves = 6;        // the hold pads
constexpr int kNumControllerParams = 8;
constexpr int kMaxNodes = 64;       // nodes on the time lane (0.4 and later)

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
        for (int k = 1; k <= kNumSteps; ++k) v.push_back ((k < 10 ? "chop_0" : "chop_") + std::to_string (k));
        return v;
    }();
    return ids[(size_t) std::clamp (i, 0, kNumSteps - 1)];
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

/** Pattern lengths in bars. */
inline int patternBars (int i) { static const int b[] = { 1, 2, 4 }; return b[std::clamp (i, 0, 2)]; }
/** QUANTISE grid in quarter notes (0 = off). */
inline double quantiseQ (int i) { static const double q[] = { 0.0, 0.25, 0.5, 1.0 }; return q[std::clamp (i, 0, 3)]; }
/** Which pad a MIDI note plays, or -1. The six pad keys work in every octave, counted from PAD KEY. */
inline int padForNote (int note, int padKey) noexcept
{
    const int d = ((note - padKey) % 12 + 12) % 12;
    return d < kNumMoves ? d : -1;
}

/** MIDI note names the way Ableton Live writes them (middle C, note 60, is C3). */
inline std::string noteName (int n)
{
    static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    n = std::clamp (n, 0, 127);
    return std::string (names[n % 12]) + std::to_string (n / 12 - 2);
}

struct ParamDef
{
    enum Kind { Float, Bool, Choice, Int };
    std::string id, name;
    Kind kind = Float;
    float min = 0, max = 1, def = 0, centre = 0;   // centre != 0 gives a skewed knob
    std::string unit;
    std::vector<std::string> choices;
    std::string tip;
    int version = 1;
    bool automatable = true;
};

inline const std::vector<ParamDef>& paramDefs()
{
    static const std::vector<ParamDef> defs = []
    {
        using P = ParamDef;
        std::vector<P> d;
        auto F = [&] (std::string id, std::string name, float mn, float mx, float df, std::string unit, std::string tip, float centre = 0)
        { P p; p.id = id; p.name = name; p.min = mn; p.max = mx; p.def = df; p.unit = unit; p.tip = tip; p.centre = centre; d.push_back (p); };
        auto B = [&] (std::string id, std::string name, bool df, std::string tip)
        { P p; p.id = id; p.name = name; p.kind = P::Bool; p.max = 1; p.def = df ? 1.0f : 0.0f; p.tip = tip; d.push_back (p); };
        auto C = [&] (std::string id, std::string name, std::vector<std::string> ch, int df, std::string tip)
        { P p; p.id = id; p.name = name; p.kind = P::Choice; p.max = (float) ch.size() - 1; p.def = (float) df; p.choices = ch; p.tip = tip; d.push_back (p); };
        auto I = [&] (std::string id, std::string name, int mn, int mx, int df, std::string tip)
        { P p; p.id = id; p.name = name; p.kind = P::Int; p.min = (float) mn; p.max = (float) mx; p.def = (float) df; p.tip = tip; d.push_back (p); };

        // ---- the CONTROLLER bank: these eight come first, in this order
        F ("speed", "Speed", 0, 200, 100, "%",
           "SPEED: how hard the time lane bends. 0% plays at normal speed, 100% plays the lane as drawn, 200% exaggerates it.");
        F ("size", "Size", 10, 500, 90, "ms",
           "SIZE: how long each grain is. Short grains sound glitchy and tight, long ones smooth and blurred.", 90);
        F ("smooth", "Smooth", 0, 100, 70, "%",
           "SMOOTH: how softly the grains fade into each other. Low is choppy and buzzy, high is silky.");
        F ("scatter", "Scatter", 0, 100, 0, "%",
           "SCATTER: grabs each grain from a slightly random moment, for a smeared, shimmering sound. 0 keeps it tight.");
        F ("pitch", "Pitch", -24, 24, 0, "st", "PITCH: shifts the warped sound up or down, in semitones.");
        F ("tape_amt", "Tape", 0, 100, 35, "%", "TAPE: wow, flutter and warmth on the warped sound. Needs TAPE switched on in COLOUR.");
        F ("filter_amt", "Filter", 0, 100, 50, "%",
           "FILTER: darkens the warped sound as it slows, stops or reverses. Needs FILTER switched on in COLOUR.");
        F ("mix", "Mix", 0, 100, 100, "%", "MIX: the warped sound against your dry track.");

        // ---- the time lane
        C ("pattern", "Pattern", { "1 Bar", "2 Bars", "4 Bars" }, 1,
           "PATTERN: how long the time lane and the chop steps are. They loop in time with your song.");
        C ("glide", "Glide", { "Step", "Glide" }, 1,
           "MOTION: GLIDE slides the speed smoothly from point to point. STEP jumps from one point to the next.");
        C ("keep_key", "Speed Bends Pitch", { "Tape", "Keep Key" }, 0,
           "SPEED BENDS PITCH: TAPE drops the pitch when it slows, like a record. KEEP KEY keeps your track in key, and a stop freezes it.");

        // ---- grains
        F ("regrab", "Regrab", 0, 100, 0, "%",
           "REGRAB: feeds the warped sound back in, so every bend echoes into the next one.");
        F ("width", "Width", 0, 200, 100, "%", "WIDTH: how wide the warped sound is. 0% is mono, 200% is extra wide.");

        // ---- moves
        C ("quantise", "Quantise", { "Off", "1/16", "1/8", "1/4" }, 1,
           "QUANTISE: a pad waits for the next 1/16, 1/8 or 1/4 note so it lands in time. OFF starts it the moment you press.");
        B ("latch", "Latch", false, "LATCH: a press switches a move on and the next press switches it off. Off: a move plays while you hold it.");
        I ("move_key", "Pad Key", 0, 120, 48,
           "PAD KEY: the key that plays SPINBACK. The other five moves follow on the next five keys.");
        for (int m = 0; m < kNumMoves; ++m)
        {
            static const char* tips[] = {
                "SPINBACK: rewinds your track fast, like a DJ spinning the record back.",
                "BRAKE: slows your track to a stop over one beat, like pulling the plug on a turntable.",
                "HALF: plays your track at half speed while you hold it.",
                "REPEAT: loops the last slice over and over. The slice is the QUANTISE length (1/8 when QUANTISE is off).",
                "REVERSE: plays your track backwards while you hold it.",
                "GLITCH: chops your track into tiny stuttering repeats that jump in pitch."
            };
            std::string n = moveName (m);
            std::string nice = n.substr (0, 1) + std::string (n.begin() + 1, n.end());
            for (size_t k = 1; k < nice.size(); ++k) nice[k] = (char) std::tolower ((unsigned char) nice[k]);
            B (moveId (m), nice, false, tips[m]);
        }

        // ---- colour (on the warped sound only)
        B ("tape_on", "Tape On", true, "TAPE: wow, flutter and warmth on the warped sound.");
        B ("crush_on", "Crush On", false, "CRUSH: lowers the bits and the sample rate of the warped sound.");
        F ("crush_amt", "Crush", 0, 100, 40, "%", "CRUSH: how hard the bits and the sample rate come down.");
        B ("filter_on", "Filter On", true, "FILTER: a low-pass filter that closes as the speed drops.");
        B ("echo_on", "Echo On", false, "ECHO: dotted-1/8 repeats of the warped sound, in time with your song.");
        F ("echo_amt", "Echo", 0, 100, 35, "%", "ECHO: how loud the repeats are and how long they keep going.");

        // ---- master
        F ("low_keep", "Low Keep", 0, 400, 0, "Hz",
           "LOW KEEP: everything below this stays dry, so your kick and bass hold steady under the bends. 0 is off.", 120);
        F ("duck", "Duck", 0, 100, 0, "%", "DUCK: drops the dry track while a move plays, so the move stands out. Only matters when MIX is under 100%.");
        F ("tone", "Tone", -12, 12, 0, "dB", "TONE: tilts the warped sound darker to the left, brighter to the right.");
        F ("in_gain", "Input", -24, 24, 0, "dB", "INPUT: level going into GLIS.");
        F ("out_gain", "Output", -24, 24, 0, "dB", "OUTPUT: level coming out of GLIS.");

        // ---- the 32 points of the time lane, then the 32 chop steps
        for (int i = 0; i < kNumPoints; ++i)
            F (laneId (i), "Point " + std::to_string (i + 1), 0, 1, kLaneNormal, "lane",
               "POINT " + std::to_string (i + 1) + ": the speed here. Drag it up for faster, down to slow, stop or reverse.");
        for (int i = 0; i < kNumSteps; ++i)
            C (chopId (i), "Step " + std::to_string (i + 1), chopNames(), 0,
               "STEP " + std::to_string (i + 1) + ": RPT repeats the step before, GATE cuts it, SKIP races through it, GLCH stutters it. Click to change.");

        // ---- added in 0.3 (at the end, so everything before keeps its place)
        const size_t firstNew = d.size();
        C ("grid", "Grid", { "Auto", "1/4", "1/8", "1/16" }, 0,
           "GRID: the note length of each chop step, and what drawing on the lane snaps to. AUTO spreads 32 steps across the pattern.");
        B ("catch_up", "Catch Up", false,
           "CATCH UP: after a slow-down, a stop or a chop, your track drops back in time with the song on the next 1/16. Off lets it run late until the pattern starts again.");
        C ("mode", "Mode", { "Off", "Pure", "Dusty", "Warble", "Haze", "Shred", "Jet", "Ghost" }, 0,
           "MODE: one click sets up the grains and colour for a kind of sound, and the four macro knobs play it. OFF uses your own settings.");
        for (int k = 1; k <= 4; ++k)
            F ("macro_" + std::to_string (k), "Macro " + std::to_string (k), 0, 100, 50, "%",
               "MACRO " + std::to_string (k) + ": what it does depends on the MODE. The middle is the mode's own sound.");
        for (size_t k = firstNew; k < d.size(); ++k) d[k].version = 2;

        // ---- added in 0.4: the time lane's nodes. They're edited on the lane (not automated), so hosts don't
        // list them. With "nodes" at 0 the 32 points above play, which is how every set made before 0.4 sounds.
        const size_t firstNodes = d.size();
        I ("nodes", "Lane Nodes", 0, kMaxNodes, 0, "NODES: how many nodes the time lane has. 0 plays the 32 points instead.");
        for (int i = 0; i < kMaxNodes; ++i)
            F (nodeId ('t', i), "Node " + std::to_string (i + 1) + " Time", 0, 1, 0, "", "Where this node sits in the pattern.");
        for (int i = 0; i < kMaxNodes; ++i)
            F (nodeId ('u', i), "Node " + std::to_string (i + 1) + " Speed", 0, 1, kLaneNormal, "lane", "The speed at this node.");
        for (int i = 0; i < kMaxNodes; ++i)
            F (nodeId ('b', i), "Node " + std::to_string (i + 1) + " Bend", -1, 1, 0, "", "How the speed bends on the way to the next node.");
        for (size_t k = firstNodes; k < d.size(); ++k) { d[k].version = 3; d[k].automatable = false; }
        return d;
    }();
    return defs;
}

inline const ParamDef* findDef (const std::string& id)
{
    for (auto& p : paramDefs()) if (p.id == id) return &p;
    return nullptr;
}

/** The parts RANDOMISE can change, each of which you can lock. */
constexpr int kNumLockGroups = 4;
inline const char* lockName (int g) { static const char* k[] = { "lane", "chops", "grains", "colour" }; return k[std::clamp (g, 0, kNumLockGroups - 1)]; }
} // namespace glis
