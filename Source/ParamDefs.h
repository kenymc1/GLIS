#pragma once
// GLIS - every parameter, its range, default and the plain-language tooltip shown when you hover it.
// One table drives the plugin, the screen, presets, snapshots and RANDOMISE.
// The first eight parameters are the SOUND knobs, so they land on the knobs of any MIDI keyboard that maps a
// plugin's first eight parameters (an S49 MK3 in Ableton Live, for one): BEND, CHOP, TAPE, DIRT, SPACE,
// FILTER, LOW KEEP and MIX.
//
// 0.6 is the simpler GLIS: eleven effects you paint as blocks on the SEQUENCER or hold on the PADS, each with its
// own settings. The time lane, chop steps and pad rows of 0.1 to 0.5 are gone; sets that used them are turned
// into blocks when they load (see legacy/Convert.h).
#include <array>
#include <string>
#include <vector>
#include <algorithm>
#include <cmath>

namespace glis
{
constexpr int kNumControllerParams = 8;

// ---- the eleven effects, in the order of the SEQUENCER rows and the PADS
constexpr int kNumFx = 11;
constexpr int kNumHeadFx = 10;      // the first ten move the play head; CRUSH plays on top of them
enum Fx { fxStop = 0, fxSpin, fxHalf, fxRev, fxStretch, fxFreeze, fxRepeat, fxShuffle, fxScratch, fxGlitch, fxCrush };
constexpr int kNumTimeFx = 6;       // STOP to FREEZE are the TIME group, REPEAT to CRUSH the CHOP group

inline const char* fxName (int e)
{
    static const char* n[] = { "STOP", "SPINBACK", "HALF", "REVERSE", "STRETCH", "FREEZE", "REPEAT", "SHUFFLE", "SCRATCH", "GLITCH", "CRUSH" };
    return n[std::clamp (e, 0, kNumFx - 1)];
}
/** Each effect's pad, as an on/off parameter a host can record. */
inline const char* fxPadId (int e)
{
    static const char* n[] = { "fx_stop", "fx_spin", "fx_half", "fx_rev", "fx_stretch", "fx_freeze", "fx_repeat", "fx_shuffle", "fx_scratch", "fx_glitch", "fx_crush" };
    return n[std::clamp (e, 0, kNumFx - 1)];
}
/** One line on what each effect does. */
inline const char* fxLine (int e)
{
    static const char* n[] = {
        "slows to a halt like a tape machine", "rewinds like a hand on the record", "drops to a slower speed",
        "plays the slice backwards", "slows down but keeps its pitch", "holds one tiny moment as a drone",
        "loops a slice in time", "reorders the beat's slices", "vinyl back and forth on the slice",
        "wild jumps in pitch and frequency", "bit and sample-rate crunch in bursts" };
    return n[std::clamp (e, 0, kNumFx - 1)];
}

// ---- the SEQUENCER: blocks sit on a grid of 1/32 notes, up to 16 bars of 4/4
constexpr int kCells = 512;
constexpr double kCellQ = 0.125;    // one cell in quarter notes

/** Note lengths for the timing choices, in quarter notes. "Bar" values are filled in for the time signature. */
inline double noteQ (const std::string& name, double barQ) noexcept
{
    if (name == "1/64") return 1.0 / 16.0;
    if (name == "1/32") return 0.125;
    if (name == "1/16") return 0.25;
    if (name == "1/8")  return 0.5;
    if (name == "1/4")  return 1.0;
    if (name == "1/2")  return 2.0;
    if (name == "1 Bar") return barQ;
    if (name == "2 Bars") return 2.0 * barQ;
    return 0.0;   // Off
}

/** Pattern lengths in bars. */
inline int patternBars (int i) { static const int b[] = { 1, 2, 4 }; return b[std::clamp (i, 0, 2)]; }
/** The LENGTH in bars: 8 and 16 sit in their own setting (added in 0.5), so older sets keep theirs. */
inline int lengthBars (int pattern, int longLen) { return longLen == 1 ? 8 : (longLen >= 2 ? 16 : patternBars (pattern)); }
/** LANDS ON (quantise) in quarter notes (0 = off). */
inline double quantiseQ (int i) { static const double q[] = { 0.0, 0.25, 0.5, 1.0 }; return q[std::clamp (i, 0, 3)]; }
/** GLITCH slice lengths, in quarter notes. */
inline double glitchRateQ (int i) noexcept { static const double q[] = { 0.0625, 0.125, 0.25, 0.5 }; return q[std::clamp (i, 0, 3)]; }
/** The SEQUENCER's GRID in cells (1/4, 1/8, 1/16, 1/32). */
inline int gridCells (int i) noexcept { static const int c[] = { 8, 4, 2, 1 }; return c[std::clamp (i, 0, 3)]; }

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

/** The timing lists the effects' settings use. */
namespace times
{
    inline const std::vector<std::string> stopLen   { "1/8", "1/4", "1/2", "1 Bar", "2 Bars" };
    inline const std::vector<std::string> spinLen   { "1/8", "1/4", "1/2", "1 Bar" };
    inline const std::vector<std::string> glide     { "Off", "1/32", "1/16", "1/8", "1/4", "1/2" };
    inline const std::vector<std::string> revSlice  { "1/16", "1/8", "1/4", "1/2", "1 Bar" };
    inline const std::vector<std::string> repSlice  { "1/4", "1/8", "1/16", "1/32", "1/64" };
    inline const std::vector<std::string> shfSlice  { "1/8", "1/16", "1/32" };
    inline const std::vector<std::string> scrRate   { "1/4", "1/8", "1/16", "1/32" };
    inline const std::vector<std::string> burst     { "1/32", "1/16", "1/8", "1/4" };
}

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

        // ---- SOUND: these eight come first, in this order, so they land on a keyboard's eight knobs
        F ("s_bend", "Bend", 0, 100, 50, "%",
           "BEND: how hard the effects push. To the right SPINBACK, HALF and SCRATCH go further and each bend feeds into the next. The middle is your sound.");
        F ("s_chop", "Chop", 0, 100, 50, "%",
           "CHOP: shorter, looser grains and a wilder glitch to the right, smoother to the left. The middle is your sound.");
        F ("s_tape", "Tape", 0, 100, 50, "%",
           "TAPE: more wow and warmth, and a filter that closes as it slows, to the right. Cleaner to the left. The middle is your sound.");
        F ("s_dirt", "Dirt", 0, 100, 50, "%",
           "DIRT: crush and a darker tone to the right, cleaner and brighter to the left. The middle is your sound.");
        F ("s_space", "Space", 0, 100, 50, "%",
           "SPACE: synced echo and width to the right, drier and narrower to the left. The middle is your sound.");
        F ("sweep", "Filter", 0, 100, 50, "sweep",
           "FILTER: sweep it by hand. To the left it cuts the highs, to the right the lows. The middle is open.");
        F ("low_keep", "Low Keep", 0, 400, 0, "Hz",
           "LOW KEEP: everything below this stays dry, so your kick and bass hold steady under the effects. 0 is off.", 120);
        F ("mix", "Mix", 0, 100, 100, "%", "MIX: the effects against your dry track.");

        // ---- MODES
        C ("mode", "Mode", { "Off", "Pure", "Dusty", "Warble", "Haze", "Shred", "Jet", "Ghost" }, 0,
           "MODE: one click sets up the grains and colour for a kind of sound, and the four macro knobs play it. OFF uses your own sound.");
        for (int k = 1; k <= 4; ++k)
            F ("macro_" + std::to_string (k), "Macro " + std::to_string (k), 0, 100, 50, "%",
               "MACRO " + std::to_string (k) + ": what it does depends on the MODE. The middle is the mode's own sound.");

        // ---- the SEQUENCER and the PADS
        C ("pattern", "Pattern", { "1 Bar", "2 Bars", "4 Bars" }, 1, "LENGTH: how long the pattern is. It loops in time with your song.");
        C ("long_len", "Long Length", { "Off", "8 Bars", "16 Bars" }, 0, "LENGTH: 8 or 16 bars. Off uses 1, 2 or 4.");
        C ("seq_grid", "Grid", { "1/4", "1/8", "1/16", "1/32" }, 2, "GRID: what painting a block snaps to, and how long a block you click is.");
        B ("catch_up", "Catch Up", true,
           "CATCH UP: after an effect, your track drops back in time with the song on the next 1/16. Off lets it run late until the pattern starts again.");
        C ("quantise", "Lands On", { "Off", "1/16", "1/8", "1/4" }, 1,
           "LANDS ON: a pad waits for the next 1/16, 1/8 or 1/4 note so it lands in time. OFF starts it the moment you press.");
        B ("latch", "Latch", false, "LATCH: a press switches a pad on and the next press switches it off. Off: a pad plays while you hold it.");

        {
            static const char* tips[] = {
                "STOP: slows your track to a halt like a tape machine, the pitch dropping with it.",
                "SPINBACK: rewinds your track fast, like a hand pulling the record back.",
                "HALF: drops your track to a slower speed while you hold it.",
                "REVERSE: plays each slice backwards.",
                "STRETCH: slows your track right down but keeps its pitch.",
                "FREEZE: holds one tiny moment as a drone.",
                "REPEAT: loops the last slice in time.",
                "SHUFFLE: plays the beat's slices in a new order.",
                "SCRATCH: moves the record back and forth under your hand.",
                "GLITCH: chops your track into slices that jump in pitch and frequency.",
                "CRUSH: bursts of bit and sample-rate crunch." };
            for (int e = 0; e < kNumFx; ++e)
            {
                std::string n = fxName (e);
                std::string nice = n.substr (0, 1);
                for (size_t k = 1; k < n.size(); ++k) nice += (char) std::tolower ((unsigned char) n[k]);
                B (fxPadId (e), nice + " Pad", false, std::string (tips[e]) + " Hold the pad to play it.");
            }
        }

        // ---- each effect's own settings (the pad's ••• card). They shape its pads and its painted blocks alike.
        C ("stop_len", "Stop Length", times::stopLen, 2, "LENGTH: how long the tape takes to come to a halt.");
        F ("stop_curve", "Stop Curve", 0, 100, 70, "curve", "CURVE: to the left it drops fast then eases in, to the right it holds on then drops away.");
        F ("stop_pitch", "Stop Pitch", 0, 100, 100, "pitch", "PITCH: how far the pitch falls with the speed. All the way is a real tape stop.");
        C ("stop_start", "Stop Start Up", times::glide, 3, "START UP: when the block or the pad ends, the tape speeds back up over this long. OFF drops straight back in.");
        F ("stop_wobble", "Stop Wobble", 0, 100, 15, "%", "WOBBLE: the tape wavers as it slows.");

        C ("spin_len", "Spinback Length", times::spinLen, 1, "LENGTH: how long one tap of the pad rewinds. Hold it longer and it keeps going.");
        F ("spin_speed", "Spinback Speed", 1, 4, 3, "x", "SPEED: how fast the hand pulls the record back.");
        F ("spin_curve", "Spinback Curve", 0, 100, 40, "%", "CURVE: how long the hand takes to get up to speed.");
        F ("spin_blur", "Spinback Blur", 0, 100, 20, "%", "BLUR: smears the rewind into a whoosh.");

        C ("half_speed", "Half Speed", { "1/2", "1/3", "1/4", "2x" }, 0, "SPEED: the speed it drops to. 2x races ahead instead.");
        C ("half_key", "Half Key", { "Tape", "Keep Key" }, 0, "TAPE gets lower as it slows. KEEP KEY stays in key.");
        C ("half_glide", "Half Glide In", times::glide, 2, "GLIDE IN: how long it takes to slide down to the new speed.");
        F ("half_smooth", "Half Smooth", 0, 100, 60, "%", "SMOOTH: how softly the grains blend. Low is grainy, high is silky.");
        F ("half_tone", "Half Tone", -12, 12, 0, "dB", "TONE: darker to the left, brighter to the right, while HALF plays.");

        C ("rev_slice", "Reverse Slice", times::revSlice, 2, "SLICE: how long each backwards slice is.");
        F ("rev_fade", "Reverse Fade", 0, 100, 10, "%", "FADE: softens the start and end of each slice.");
        F ("rev_pitch", "Reverse Pitch", -12, 12, 0, "st", "PITCH: shifts the backwards sound up or down, in semitones.");
        F ("rev_tail", "Reverse Tail", 0, 100, 30, "%", "TAIL: lets the backwards sound ring past the block.");

        C ("str_amount", "Stretch Amount", { "2x", "4x", "8x", "16x" }, 1, "AMOUNT: how many times slower it plays. The pitch stays put.");
        F ("str_grain", "Stretch Grain", 10, 300, 60, "ms", "GRAIN: the size of the grains that smear the slice out.", 60);
        F ("str_smear", "Stretch Smear", 0, 100, 50, "%", "SMEAR: grabs each grain from a looser moment, for a blurrier stretch.");
        F ("str_spread", "Stretch Spread", 0, 100, 30, "%", "SPREAD: throws the grains between left and right.");

        C ("frz_hold", "Freeze Hold", { "Buzz", "Drone" }, 1, "BUZZ is short and gritty, DRONE is smooth and wide.");
        F ("frz_size", "Freeze Size", 10, 300, 80, "ms", "SIZE: how big the frozen moment is.", 80);
        F ("frz_drift", "Freeze Drift", 0, 100, 25, "%", "DRIFT: lets the frozen moment wander a little in time and pitch.");
        F ("frz_tone", "Freeze Tone", -12, 12, 2, "dB", "TONE: darker to the left, brighter to the right.");
        C ("frz_fade", "Freeze Fade In", times::glide, 2, "FADE IN: how long it takes to slide into the freeze.");

        C ("rep_slice", "Repeat Slice", times::repSlice, 2, "SLICE: the slice that loops.");
        F ("rep_decay", "Repeat Decay", 0, 100, 20, "%", "DECAY: each repeat a little quieter than the last.");
        F ("rep_pitch", "Repeat Pitch Step", -12, 12, 0, "st", "PITCH STEP: each repeat steps up or down by this much.");
        F ("rep_ramp", "Repeat Ramp", 0, 100, 0, "ramp", "RAMP: the repeats speed up as they go, like a drum roll. All the way left is off.");
        F ("rep_gate", "Repeat Gate", 0, 100, 100, "%", "GATE: cuts each repeat short. 100% plays the whole slice.");

        C ("shf_slice", "Shuffle Slice", times::shfSlice, 1, "SLICE: how long each shuffled slice is.");
        F ("shf_amount", "Shuffle Amount", 0, 100, 50, "%", "AMOUNT: how many slices move to a new place.");
        F ("shf_back", "Shuffle Backwards", 0, 100, 20, "%", "BACKWARDS: how many slices play backwards.");
        F ("shf_skip", "Shuffle Skip", 0, 100, 10, "%", "SKIP: how many slices drop out.");
        I ("shf_seed", "Shuffle Seed", 1, 999, 41, "SEED: the shuffle's dice roll. With LOCK on, the same seed plays the same order every time.");
        B ("shf_lock", "Shuffle Lock", false, "LOCK: the shuffle keeps the same order every loop. Off deals a new one every time.");

        C ("scr_move", "Scratch Move", { "Back & Forth", "Chirp", "Cuts" }, 0,
           "MOVE: BACK & FORTH rocks the record, CHIRP cuts the pull back, CUTS chops each stroke.");
        C ("scr_rate", "Scratch Rate", times::scrRate, 2, "RATE: how long one back and forth takes.");
        F ("scr_depth", "Scratch Depth", 0, 100, 60, "%", "DEPTH: how far the hand moves the record.");
        F ("scr_fader", "Scratch Fader", 0, 100, 0, "%", "FADER: cuts the sound on the pull back, like a DJ.");

        C ("gl_mode", "Glitch Mode", { "Classic", "Jump", "Sweep Up", "Sweep Down" }, 1,
           "MODE: JUMP lands each slice on a random pitch and frequency, SWEEP UP and SWEEP DOWN rise or fall through them. CLASSIC is the first GLIS glitch.");
        F ("gl_chaos", "Glitch Chaos", 0, 100, 70, "%", "CHAOS: how often a slice repeats and jumps. 0 plays straight through.");
        F ("gl_range", "Glitch Range", 0, 2, 1, "oct", "RANGE: how far the pitch can jump, up and down, in octaves.");
        C ("gl_rate", "Glitch Rate", { "1/64", "1/32", "1/16", "1/8" }, 1, "RATE: how long each glitch slice is.");
        F ("gl_accel", "Glitch Accel", -100, 100, 40, "%", "ACCEL: to the right the slices get shorter as the glitch goes on, like a roll. To the left they get longer.");
        F ("gl_spread", "Glitch Spread", 0, 100, 60, "%", "SPREAD: throws each slice somewhere new between left and right.");
        F ("gl_lo", "Glitch Low", 20, 20000, 80, "Hz", "FREQ JUMP, low: the lowest the glitch filter goes.", 1000);
        F ("gl_hi", "Glitch High", 20, 20000, 8000, "Hz", "FREQ JUMP, high: the highest the glitch filter goes. All the way open on both ends switches the filter off.", 1000);
        I ("gl_seed", "Glitch Seed", 1, 999, 27, "SEED: the glitch's dice roll. With LOCK on, the same seed plays the same glitch every time.");
        B ("gl_lock", "Glitch Lock", false, "LOCK: every glitch plays the same pattern of jumps. Off rolls new ones every time.");

        C ("cr_burst", "Crush Burst", times::burst, 1, "BURST: the crunch comes and goes in bursts this long.");
        F ("cr_bits", "Crush Bits", 1, 16, 6, "bits", "BITS: fewer bits, more crunch.");
        F ("cr_rate", "Crush Rate", 500, 44100, 8000, "Hz", "RATE: a lower sample rate for a grittier, aliased sound.", 6000);
        F ("cr_drive", "Crush Drive", 0, 100, 30, "%", "DRIVE: pushes the sound into the crunch.");
        F ("cr_mix", "Crush Mix", 0, 100, 100, "%", "MIX: how much of the crunch you hear in each burst.");

        F ("in_gain", "Input", -24, 24, 0, "dB", "INPUT: level going into GLIS.");
        F ("out_gain", "Output", -24, 24, 0, "dB", "OUTPUT: level coming out of GLIS.");

        // ---- the sound underneath: the grains and colour the SOUND knobs and MODES push one way or the other.
        // They're not on the screen any more; sets made before 0.6 keep their own, presets set them.
        const size_t firstBase = d.size();
        F ("speed", "Speed Depth", 0, 200, 100, "%", "How hard the effects bend the speed.");
        F ("size", "Grain Size", 10, 500, 90, "ms", "How long each grain is.", 90);
        F ("smooth", "Grain Smooth", 0, 100, 70, "%", "How softly the grains fade into each other.");
        F ("scatter", "Grain Scatter", 0, 100, 0, "%", "Grabs each grain from a slightly random moment.");
        F ("pitch", "Pitch", -24, 24, 0, "st", "Shifts the sound up or down, in semitones.");
        F ("regrab", "Regrab", 0, 100, 0, "%", "Feeds the sound back in, so every bend echoes into the next one.");
        F ("width", "Width", 0, 200, 100, "%", "How wide the sound is.");
        C ("keep_key", "Speed Bends Pitch", { "Tape", "Keep Key" }, 0, "TAPE drops the pitch when it slows. KEEP KEY stays in key.");
        B ("tape_on", "Tape On", true, "Tape wow, flutter and warmth.");
        F ("tape_amt", "Tape Amount", 0, 100, 35, "%", "How much tape.");
        B ("crush_on", "Crush On", false, "A constant bit crush.");
        F ("crush_amt", "Crush Amount", 0, 100, 40, "%", "How hard the constant crush is.");
        B ("filter_on", "Speed Filter On", true, "A filter that closes as the speed drops.");
        F ("filter_amt", "Speed Filter", 0, 100, 50, "%", "How far the speed filter closes.");
        B ("echo_on", "Echo On", false, "Dotted-1/8 repeats in time with your song.");
        F ("echo_amt", "Echo Amount", 0, 100, 35, "%", "How loud the repeats are.");
        F ("tone", "Tone", -12, 12, 0, "dB", "Tilts the sound darker or brighter.");
        F ("duck", "Duck", 0, 100, 0, "%", "Drops the dry track while an effect plays. Only matters when MIX is under 100%.");
        for (size_t k = firstBase; k < d.size(); ++k) d[k].automatable = false;

        // ---- REC (0.7): records what you play on the pads into the SEQUENCER. REC and UNDO TAKE are presses
        // (MIDI learn can put them on your keyboard's buttons); ADD or REPLACE is how a pass treats what's there.
        B ("act_rec", "Rec", false,
           "REC: records your pad pushes into the SEQUENCER. It starts at the top of the pattern while your song plays, and every time round adds on. Right-click to put it on a button of your keyboard.");
        B ("act_undo_take", "Undo Take", false,
           "UNDO TAKE: takes back your last pass of REC. Right-click to put it on a button of your keyboard.");
        C ("rec_mode", "Rec Mode", { "Add", "Replace" }, 0,
           "ADD puts what you play on top of the blocks that are there. REPLACE wipes a row the first time you play its pad in a pass.");
        for (const char* id : { "act_rec", "act_undo_take", "rec_mode" })
            for (auto& q : d) if (q.id == id) q.automatable = false;

        // the version a parameter first appeared in (AU hosts use it): new in 0.6 is 5, in 0.7 is 6
        for (auto& p : d)
        {
            static const char* v1[] = { "low_keep", "mix", "pattern", "quantise", "latch", "in_gain", "out_gain", "speed", "size", "smooth",
                                        "scatter", "pitch", "regrab", "width", "keep_key", "tape_on", "tape_amt", "crush_on", "crush_amt",
                                        "filter_on", "filter_amt", "echo_on", "echo_amt", "tone", "duck" };
            p.version = 5;
            for (auto* id : v1) if (p.id == id) p.version = 1;
            if (p.id == "mode" || p.id.rfind ("macro_", 0) == 0 || p.id == "catch_up") p.version = 2;
            if (p.id.rfind ("s_", 0) == 0 || p.id == "long_len" || p.id.rfind ("gl_", 0) == 0) p.version = 4;
            if (p.id == "shf_seed" || p.id == "gl_seed" || p.id == "gl_lo" || p.id == "gl_hi") p.automatable = false;
            if (p.id.rfind ("act_", 0) == 0 || p.id == "rec_mode") p.version = 6;
        }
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
constexpr int kNumLockGroups = 3;
inline const char* lockName (int g) { static const char* k[] = { "sequencer", "pads", "sound" }; return k[std::clamp (g, 0, kNumLockGroups - 1)]; }
} // namespace glis
