#pragma once
// GLIS - factory presets (0.6). Each lists only what differs from the defaults, plus its painted blocks.
// Blocks are written in 1/16 notes: b (row, from, length) puts a block on that effect's row.
// Presets never touch INPUT, OUTPUT, LANDS ON or LATCH: those belong to your session.
#include "ParamDefs.h"
#include "dsp/Blocks.h"

namespace glis
{
struct FactoryPreset
{
    const char* name;
    const char* category;   // BASICS, STOPS, DJ, CHOPS, GLITCH, TEXTURE, LO-FI, MODES or FILLS
    const char* tag;        // short line next to the name
    std::string blocks;     // the painted blocks, as Blocks::toString writes them
    std::vector<std::pair<std::string, float>> values;
};

namespace presetbits
{
using V = std::vector<std::pair<std::string, float>>;
/** A block on effect row `row`, from 1/16 note `from`, `len` 1/16 notes long. */
struct B { int row, from, len; };
inline std::string blocks (std::initializer_list<B> list)
{
    Blocks b;
    for (const auto& x : list) b.addBlock (x.row, x.from * 2, x.len * 2);
    return b.toString();
}
} // namespace presetbits

inline const std::vector<FactoryPreset>& factoryPresets()
{
    using namespace presetbits;
    static const std::vector<FactoryPreset> list = []
    {
        std::vector<FactoryPreset> v;
        auto add = [&v] (const char* name, const char* cat, const char* tag, std::initializer_list<B> bl, V vals)
        {
            v.push_back ({ name, cat, tag, blocks (bl), std::move (vals) });
        };
        // pattern: 0 = 1 bar, 1 = 2 bars, 2 = 4 bars. Choice settings are their place in the list, from 0.
        // stop_len 1/8 1/4 1/2 1 BAR 2 BARS. spin_len 1/8 1/4 1/2 1 BAR. rev_slice 1/16 1/8 1/4 1/2 1 BAR.
        // rep_slice 1/4 1/8 1/16 1/32 1/64. shf_slice 1/8 1/16 1/32. scr_rate 1/4 1/8 1/16 1/32. cr_burst 1/32 1/16 1/8 1/4.
        // glide lists (stop_start, half_glide, frz_fade) Off 1/32 1/16 1/8 1/4 1/2.
        // mode: 1 PURE, 2 DUSTY, 3 WARBLE, 4 HAZE, 5 SHRED, 6 JET, 7 GHOST.

        // ---------------------------------------------------------------- BASICS
        add ("Init", "BASICS", "NOTHING PAINTED YET", {}, {});
        add ("Tape Stop End", "BASICS", "STOPS ON THE LAST HALF BAR", { { fxStop, 24, 8 } }, { { "stop_len", 2 }, { "tape_amt", 45 } });
        add ("Half Time Bar", "BASICS", "BAR TWO AT HALF SPEED", { { fxHalf, 16, 16 } }, { { "tape_amt", 50 } });
        add ("Reverse Tail", "BASICS", "THE LAST BEAT BACKWARDS", { { fxRev, 28, 4 } }, { { "rev_slice", 2 } });
        add ("Quarter Repeat", "BASICS", "THE LAST BEAT LOOPS", { { fxRepeat, 28, 4 } }, { { "rep_slice", 1 } });

        // ---------------------------------------------------------------- STOPS
        add ("Power Cut", "STOPS", "A HARD, FAST STOP", { { fxStop, 28, 4 } }, { { "stop_len", 0 }, { "stop_curve", 30 }, { "stop_start", 0 } });
        add ("Long Brake", "STOPS", "A WHOLE BAR TO GRIND DOWN", { { fxStop, 48, 16 } },
             { { "pattern", 2 }, { "stop_len", 3 }, { "stop_start", 4 }, { "tape_amt", 55 } });
        add ("Stop And Start", "STOPS", "STOPS, THEN SPINS BACK UP", { { fxStop, 8, 4 }, { fxStop, 24, 4 } },
             { { "stop_len", 1 }, { "stop_start", 3 } });
        add ("Wobbly Halt", "STOPS", "A TIRED TAPE GIVING UP", { { fxStop, 24, 8 } }, { { "stop_wobble", 75 }, { "tape_amt", 70 } });
        add ("Soft Landing", "STOPS", "SLOWS WITHOUT SINKING", { { fxStop, 24, 8 } }, { { "stop_pitch", 40 }, { "stop_curve", 25 } });

        // ---------------------------------------------------------------- DJ
        add ("Spinback Exit", "DJ", "PULLED BACK ON THE LAST BEAT", { { fxSpin, 28, 4 } }, { { "spin_len", 1 } });
        add ("Rewind Selecta", "DJ", "A FULL REWIND, WHOOSHING", { { fxSpin, 24, 8 } }, { { "spin_speed", 4 }, { "spin_blur", 55 }, { "spin_len", 2 } });
        add ("Baby Scratch", "DJ", "BACK AND FORTH ON BAR TWO", { { fxScratch, 16, 8 } }, { { "scr_rate", 1 } });
        add ("Chirp Hands", "DJ", "CHIRPS ON THE LAST HALF BAR", { { fxScratch, 24, 8 } }, { { "scr_move", 1 }, { "scr_rate", 2 } });
        add ("Cut Up", "DJ", "CHOPPED STROKES TWICE A BAR", { { fxScratch, 12, 4 }, { fxScratch, 28, 4 } }, { { "scr_move", 2 }, { "scr_rate", 1 } });
        add ("Fader Hands", "DJ", "THE FADER CUTS EVERY PULL", { { fxScratch, 16, 16 } }, { { "scr_fader", 85 }, { "scr_rate", 1 }, { "scr_depth", 75 } });

        // ---------------------------------------------------------------- CHOPS
        add ("Roll Out", "CHOPS", "A ROLL THAT SPEEDS UP", { { fxRepeat, 24, 8 } }, { { "rep_slice", 2 }, { "rep_ramp", 60 } });
        add ("Stutter Steps", "CHOPS", "TINY STUTTERS ON THE OFFBEATS", { { fxRepeat, 6, 1 }, { fxRepeat, 14, 1 }, { fxRepeat, 22, 1 }, { fxRepeat, 30, 1 } },
             { { "rep_slice", 3 } });
        add ("Fading Echo Roll", "CHOPS", "EACH REPEAT QUIETER", { { fxRepeat, 24, 8 } }, { { "rep_slice", 1 }, { "rep_decay", 55 } });
        add ("Riser Roll", "CHOPS", "REPEATS THAT CLIMB", { { fxRepeat, 24, 8 } }, { { "rep_slice", 2 }, { "rep_pitch", 1 }, { "rep_ramp", 40 } });
        add ("Gated Repeats", "CHOPS", "CHOPPY 1/8 LOOPS", { { fxRepeat, 16, 16 } }, { { "rep_slice", 1 }, { "rep_gate", 40 } });
        add ("Shuffle Beat", "CHOPS", "BAR TWO REARRANGED", { { fxShuffle, 16, 16 } }, { { "shf_amount", 60 }, { "shf_lock", 1 } });
        add ("Backwards Shuffle", "CHOPS", "SLICES FLIPPED AROUND", { { fxShuffle, 0, 32 } }, { { "shf_back", 50 }, { "shf_amount", 30 }, { "shf_lock", 1 }, { "shf_seed", 77 } });
        add ("Skip Jumper", "CHOPS", "SLICES DROP OUT", { { fxShuffle, 8, 8 }, { fxShuffle, 24, 8 } }, { { "shf_skip", 60 }, { "shf_amount", 30 } });

        // ---------------------------------------------------------------- GLITCH
        add ("Glitch Fill", "GLITCH", "JUMPS ON THE LAST BEAT", { { fxGlitch, 28, 4 } }, {});
        add ("Sweep Up Glitch", "GLITCH", "RISES AND SPEEDS UP", { { fxGlitch, 24, 8 } }, { { "gl_mode", 2 }, { "gl_accel", 60 } });
        add ("Dive Glitch", "GLITCH", "FALLS THROUGH THE FILTER", { { fxGlitch, 24, 8 } }, { { "gl_mode", 3 }, { "gl_range", 1.5f } });
        add ("Classic Glitch", "GLITCH", "THE FIRST GLIS GLITCH", { { fxGlitch, 20, 4 }, { fxGlitch, 28, 4 } }, { { "gl_mode", 0 } });
        add ("Locked Glitch", "GLITCH", "THE SAME JUMPS EVERY TIME", { { fxGlitch, 12, 4 }, { fxGlitch, 28, 4 } }, { { "gl_lock", 1 }, { "gl_seed", 108 } });
        add ("Glitch Rain", "GLITCH", "WIDE, WILD AND TINY", { { fxGlitch, 16, 16 } }, { { "gl_spread", 100 }, { "gl_chaos", 90 }, { "gl_rate", 0 } });

        // ---------------------------------------------------------------- TEXTURE
        add ("Stretch Out", "TEXTURE", "BAR TWO PULLED LONG", { { fxStretch, 16, 16 } }, {});
        add ("Long Smear", "TEXTURE", "A WIDE, BLURRY STRETCH", { { fxStretch, 24, 8 } }, { { "str_amount", 2 }, { "str_smear", 80 }, { "str_spread", 70 }, { "str_grain", 150 } });
        add ("Drone Freeze", "TEXTURE", "HANGS IN THE AIR", { { fxFreeze, 24, 8 } }, {});
        add ("Buzz Freeze", "TEXTURE", "A GRITTY HOLD", { { fxFreeze, 28, 4 } }, { { "frz_hold", 0 }, { "frz_size", 40 }, { "frz_fade", 0 } });
        add ("Half Time Haze", "TEXTURE", "HALF SPEED, IN A CLOUD", { { fxHalf, 0, 32 } }, { { "mode", 4 } });
        add ("Keep Key Half", "TEXTURE", "SLOWER, BUT IN KEY", { { fxHalf, 16, 16 } }, { { "half_key", 1 }, { "half_smooth", 90 } });

        // ---------------------------------------------------------------- LO-FI
        add ("Crush Bursts", "LO-FI", "1/16 BURSTS OF CRUNCH", { { fxCrush, 16, 16 } }, { { "cr_bits", 5 } });
        add ("Dusty Brake", "LO-FI", "STOPS INTO THE DUST", { { fxStop, 24, 8 }, { fxCrush, 24, 8 } }, { { "mode", 2 }, { "cr_burst", 3 } });
        add ("Eight Bit Roll", "LO-FI", "A CRUNCHY ROLL", { { fxRepeat, 24, 8 }, { fxCrush, 24, 8 } },
             { { "rep_slice", 2 }, { "cr_bits", 4 }, { "cr_burst", 0 }, { "cr_rate", 4000 } });
        add ("Telephone Fill", "LO-FI", "THIN AND GLITCHY", { { fxGlitch, 28, 4 } }, { { "sweep", 72 }, { "mode", 2 } });

        // ---------------------------------------------------------------- MODES
        add ("Pure Tape Stop", "MODES", "A SPOTLESS STOP", { { fxStop, 24, 8 } }, { { "mode", 1 } });
        add ("Jet Brake", "MODES", "A COMB SWEEP INTO A STOP", { { fxStop, 24, 8 } }, { { "mode", 6 } });
        add ("Ghost Reverse", "MODES", "BACKWARDS AND HOVERING", { { fxRev, 16, 16 } }, { { "mode", 7 }, { "rev_slice", 3 }, { "rev_tail", 60 } });
        add ("Warble Spin", "MODES", "A WOBBLY REWIND", { { fxSpin, 28, 4 } }, { { "mode", 3 } });
        add ("Shred Shuffle", "MODES", "SHREDDED AND REARRANGED", { { fxShuffle, 0, 32 } }, { { "mode", 5 }, { "shf_amount", 40 }, { "shf_lock", 1 } });
        add ("Haze Freeze", "MODES", "A FREEZE THAT BLURS AWAY", { { fxFreeze, 24, 8 } }, { { "mode", 4 } });

        // ---------------------------------------------------------------- FILLS
        add ("Build Fill", "FILLS", "ROLLS, GLITCHES AND CRUNCHES IN", { { fxRepeat, 56, 6 }, { fxGlitch, 62, 2 }, { fxCrush, 56, 8 } },
             { { "pattern", 2 }, { "rep_slice", 2 }, { "rep_ramp", 50 } });
        add ("Breakdown", "FILLS", "HALF, BACKWARDS, THEN STOP", { { fxHalf, 32, 16 }, { fxRev, 48, 8 }, { fxStop, 56, 8 } },
             { { "pattern", 2 }, { "rev_slice", 3 } });
        add ("Every Trick", "FILLS", "ONE OF EACH", { { fxStop, 6, 2 }, { fxRepeat, 14, 2 }, { fxShuffle, 16, 8 }, { fxScratch, 24, 4 }, { fxSpin, 28, 4 } },
             { { "shf_lock", 1 } });
        add ("Drop Prep", "FILLS", "STRETCH, FREEZE, SPIN OUT", { { fxStretch, 48, 8 }, { fxFreeze, 56, 4 }, { fxSpin, 60, 4 } }, { { "pattern", 2 } });
        return v;
    }();
    return list;
}
} // namespace glis
