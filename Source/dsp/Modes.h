#pragma once
// GLIS - MODES: one click sets up the whole engine for a kind of sound, and four macro knobs play it.
// A mode works on top of your settings while it's on: it takes over the parts it names (grains, colour) and
// leaves the blocks and pads to you. OFF leaves everything exactly as you set it.
#include <array>
#include <cmath>
#include "EngineParams.h"

namespace glis
{
constexpr int kNumModes = 8;   // OFF and seven modes

struct ModeInfo
{
    const char* name;
    const char* line;                       // one line under the mode buttons
    std::array<const char*, 4> macros;      // the four knob names
    std::array<const char*, 4> tips;        // what each knob does
};

inline const ModeInfo& modeInfo (int m)
{
    static const ModeInfo modes[kNumModes] = {
        { "OFF", "your own settings, nothing on top",
          { { "MACRO 1", "MACRO 2", "MACRO 3", "MACRO 4" } },
          { { "Pick a mode to bring the macros to life.", "Pick a mode to bring the macros to life.",
              "Pick a mode to bring the macros to life.", "Pick a mode to bring the macros to life." } } },
        { "PURE", "a clean varispeed, nothing added",
          { { "BEND", "GRAIN", "SPACE", "TONE" } },
          { { "BEND: how hard the effects bend. Middle plays them as set.",
              "GRAIN: short and tight to the left, long and smooth to the right.",
              "SPACE: narrow to wide.",
              "TONE: darker to the left, brighter to the right." } } },
        { "DUSTY", "an old sampler, crunchy and muffled",
          { { "GRIT", "AGE", "MUFFLE", "BEND" } },
          { { "GRIT: fewer bits and a lower sample rate.",
              "AGE: tape wear and a darker top end.",
              "MUFFLE: how far the filter closes as the speed drops.",
              "BEND: how hard the effects bend. Middle plays them as set." } } },
        { "WARBLE", "a stretched cassette that won't sit still",
          { { "WOBBLE", "WARMTH", "ECHO", "BEND" } },
          { { "WOBBLE: how far the tape swings in pitch.",
              "WARMTH: tape saturation and a softer top.",
              "ECHO: synced repeats under the warble. All the way left is off.",
              "BEND: how hard the effects bend. Middle plays them as set." } } },
        { "HAZE", "a slow blur that smears into itself",
          { { "BLUR", "TRAILS", "SHINE", "BEND" } },
          { { "BLUR: longer grains from looser moments.",
              "TRAILS: feeds the haze back in and adds echoes.",
              "SHINE: wider and brighter.",
              "BEND: how hard the effects bend. Middle plays them as set." } } },
        { "SHRED", "tiny grains that stutter and jump",
          { { "CHOP", "CHAOS", "SHIFT", "CRUNCH" } },
          { { "CHOP: smaller grains to the right, down to a buzz.",
              "CHAOS: grabs each grain from a random moment.",
              "SHIFT: steps the pitch down or up, in fifths and octaves. Middle is none.",
              "CRUNCH: bit crush on the shreds." } } },
        { "JET", "a sweeping comb, like a jet passing over",
          { { "SWEEP", "RESO", "RATE", "BEND" } },
          { { "SWEEP: how deep the comb sweeps.",
              "RESO: how much the comb rings.",
              "RATE: a slow 4-bar sweep to the left, a fast 1/8 to the right, always in time.",
              "BEND: how hard the effects bend. Middle plays them as set." } } },
        { "GHOST", "your track in key, shifted and hovering",
          { { "SHIFT", "FEED", "AIR", "BEND" } },
          { { "SHIFT: moves it down or up, in fifths and octaves, staying in key. Middle is none.",
              "FEED: feeds it back in, so it hangs in the air.",
              "AIR: brighter and wider.",
              "BEND: how hard the effects bend. Middle plays them as set." } } },
    };
    return modes[std::clamp (m, 0, kNumModes - 1)];
}

namespace modebits
{
inline float lerp (float a, float b, float t) noexcept { return a + (b - a) * t; }
/** BEND: 0 = flat, the middle = as drawn, all the way = twice as hard. */
inline void bend (EngineParams& e, float m) noexcept { e.speedDepth = std::clamp (e.speedDepth * 2.0f * m, 0.0f, 2.0f); }
/** Semitone steps a SHIFT knob lands on. */
inline float shiftSteps (float m) noexcept
{
    static const float st[] = { -12.0f, -7.0f, -5.0f, 0.0f, 5.0f, 7.0f, 12.0f };
    const int i = std::clamp ((int) std::lround (m * 6.0f), 0, 6);
    return st[i];
}
} // namespace modebits

/** Puts a mode on top of the settings. Macros are 0..1, with 0.5 the mode's own sound. */
inline void applyMode (EngineParams& e, int mode, const std::array<float, 4>& macro) noexcept
{
    using namespace modebits;
    const float m1 = std::clamp (macro[0], 0.0f, 1.0f), m2 = std::clamp (macro[1], 0.0f, 1.0f);
    const float m3 = std::clamp (macro[2], 0.0f, 1.0f), m4 = std::clamp (macro[3], 0.0f, 1.0f);
    switch (mode)
    {
        case 1:   // PURE
            bend (e, m1);
            e.sizeMs = lerp (35.0f, 240.0f, m2); e.smooth = lerp (0.55f, 0.95f, m2); e.scatter = 0.0f; e.regrab = 0.0f;
            e.width = lerp (0.2f, 1.8f, m3);
            e.tone = (m4 - 0.5f) * 20.0f;
            e.tapeOn = false; e.crushOn = false; e.echoOn = false;
            e.filterOn = true; e.filterAmt = 0.3f;
            break;
        case 2:   // DUSTY
            e.crushOn = m1 > 0.02f; e.crushAmt = lerp (0.12f, 0.8f, m1);
            e.tapeOn = true; e.tapeAmt = lerp (0.1f, 0.85f, m2); e.tone = -7.0f * m2;
            e.filterOn = true; e.filterAmt = lerp (0.15f, 0.95f, m3);
            bend (e, m4);
            e.sizeMs = 70.0f; e.smooth = 0.6f; e.width = 0.8f; e.echoOn = false;
            break;
        case 3:   // WARBLE
            e.tapeOn = true; e.wowScale = lerp (1.0f, 9.0f, m1);
            e.tapeAmt = lerp (0.25f, 0.95f, m2); e.tone = -4.0f * m2;
            e.echoOn = m3 > 0.03f; e.echoAmt = lerp (0.1f, 0.6f, m3);
            bend (e, m4);
            e.filterOn = true; e.filterAmt = 0.45f; e.sizeMs = 110.0f; e.smooth = 0.8f; e.crushOn = false;
            break;
        case 4:   // HAZE
            e.sizeMs = lerp (120.0f, 480.0f, m1); e.scatter = lerp (0.08f, 0.65f, m1); e.smooth = 1.0f;
            e.regrab = lerp (0.0f, 0.65f, m2); e.echoOn = m2 > 0.05f; e.echoAmt = lerp (0.1f, 0.55f, m2);
            e.width = lerp (1.0f, 2.0f, m3); e.tone = lerp (-3.0f, 6.0f, m3);
            bend (e, m4);
            e.tapeOn = true; e.tapeAmt = 0.25f; e.filterOn = true; e.filterAmt = 0.4f; e.crushOn = false;
            break;
        case 5:   // SHRED
            e.sizeMs = lerp (70.0f, 9.0f, m1); e.smooth = lerp (0.35f, 0.08f, m1);
            e.scatter = lerp (0.0f, 0.95f, m2);
            e.pitchSt = std::clamp (e.pitchSt + shiftSteps (m3), -24.0f, 24.0f);
            e.crushOn = m4 > 0.02f; e.crushAmt = lerp (0.1f, 0.75f, m4);
            e.tapeOn = false; e.filterOn = false; e.echoOn = false; e.width = 1.3f;
            break;
        case 6:   // JET
            e.jetAmt = lerp (0.25f, 1.0f, m1);
            e.jetReso = lerp (0.0f, 0.95f, m2);
            {
                static const double rates[] = { 16.0, 8.0, 4.0, 2.0, 1.0, 0.5 };
                e.jetRateQ = rates[std::clamp ((int) std::lround (m3 * 5.0f), 0, 5)];
            }
            bend (e, m4);
            e.tapeOn = true; e.tapeAmt = 0.2f; e.filterOn = true; e.filterAmt = 0.35f; e.crushOn = false;
            break;
        case 7:   // GHOST
            e.keepKey = true;
            e.pitchSt = std::clamp (e.pitchSt + shiftSteps (m1), -24.0f, 24.0f);
            e.regrab = lerp (0.0f, 0.7f, m2); e.sizeMs = 150.0f; e.smooth = 0.95f; e.scatter = 0.12f;
            e.tone = lerp (-6.0f, 8.0f, m3); e.width = lerp (0.8f, 1.9f, m3);
            bend (e, m4);
            e.tapeOn = false; e.crushOn = false; e.filterOn = true; e.filterAmt = 0.3f; e.echoOn = false;
            break;
        default: break;   // OFF
    }
}

/** SIMPLE's five big knobs (0.5), each 0..1 with 0.5 leaving your sound exactly as it is. They play on top of
    your settings and any mode, so FULL still shows what you set and the knobs push it one way or the other. */
inline void applyBigKnobs (EngineParams& e, float bendK, float chopK, float tapeK, float dirtK, float spaceK) noexcept
{
    auto off = [] (float k) { return std::abs (k - 0.5f) < 1.0e-4f; };
    // an amount and its switch: to the right it grows towards all of it (switching on), to the left it fades to none
    auto push = [] (bool& on, float& amt, float k, float most)
    {
        const float base = on ? std::clamp (amt, 0.0f, 1.0f) : 0.0f;
        const float d = k - 0.5f;
        const float a = d > 0.0f ? base + (most - base) * std::min (1.0f, 2.0f * d) * (most > base ? 1.0f : 0.0f) : base * 2.0f * k;
        on = a > 0.005f;
        amt = a;
    };
    if (! off (bendK))
    {
        e.speedDepth = std::clamp (e.speedDepth * 2.0f * bendK, 0.0f, 2.0f);
        e.regrab = bendK > 0.5f ? std::min (0.7f, e.regrab + (bendK - 0.5f) * 0.9f) : e.regrab * 2.0f * bendK;
    }
    if (! off (chopK))
    {
        const float d = chopK - 0.5f;
        e.sizeMs = std::clamp (e.sizeMs * std::exp2 (-3.0f * d), 5.0f, 1000.0f);
        e.scatter = d > 0.0f ? std::min (1.0f, e.scatter + d * 1.2f) : e.scatter * 2.0f * chopK;
        e.glChaos = std::clamp (e.glChaos + d, 0.0f, 1.0f);
        e.glSpread = std::clamp (e.glSpread + d, 0.0f, 1.0f);
    }
    if (! off (tapeK)) { push (e.tapeOn, e.tapeAmt, tapeK, 0.95f); push (e.filterOn, e.filterAmt, tapeK, 0.9f); }
    if (! off (dirtK))
    {
        push (e.crushOn, e.crushAmt, dirtK, 0.85f);
        e.tone = std::clamp (e.tone - 14.0f * (dirtK - 0.5f), -12.0f, 12.0f);
    }
    if (! off (spaceK))
    {
        push (e.echoOn, e.echoAmt, spaceK, 0.7f);
        e.width = spaceK > 0.5f ? e.width + (2.0f - e.width) * (spaceK - 0.5f) * 1.2f : e.width * 2.0f * spaceK;
    }
}
} // namespace glis
