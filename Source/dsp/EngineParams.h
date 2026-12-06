#pragma once
// GLIS - everything the engine needs for one block, read from the parameters once per block.
#include <array>
#include <cstdint>
#include <cmath>
#include "../ParamDefs.h"
#include "Blocks.h"

namespace glis
{
struct EngineParams
{
    // ---- the sound underneath (the SOUND knobs and MODES push these)
    float speedDepth = 1.0f;                 // 0..2: how hard the effects bend the speed (BEND)
    float sizeMs = 90.0f, smooth = 0.7f, scatter = 0.0f, pitchSt = 0.0f, regrab = 0.0f, width = 1.0f;
    bool keepKey = false;
    bool tapeOn = true;  float tapeAmt = 0.35f;
    bool crushOn = false; float crushAmt = 0.4f;
    bool filterOn = true; float filterAmt = 0.5f;
    bool echoOn = false; float echoAmt = 0.35f;
    float wowScale = 1.0f;                   // how far TAPE's wow and flutter swing (the WARBLE mode pushes it)
    float jetAmt = 0.0f, jetReso = 0.0f;     // the JET mode's sweeping comb; 0 = off
    double jetRateQ = 4.0;                   // one sweep up and down, in quarter notes
    float lowKeepHz = 0.0f, duck = 0.0f, tone = 0.0f, mix = 1.0f, inGainDb = 0.0f, outGainDb = 0.0f;
    float sweep = 0.5f;                      // FILTER: 0 = closed low-pass, 0.5 = open, 1 = closed high-pass

    // ---- the SEQUENCER and PADS
    int bars = 2;                            // the LENGTH in bars (1, 2, 4, 8 or 16)
    bool catchUp = true;
    int quantise = 1;
    bool latch = false;
    std::array<bool, kNumFx> padPressed {};  // pads held on the screen or by automation
    const Blocks* blocks = nullptr;          // the painted blocks (owned by the processor's audio-side copy)
    bool recArmed = false;                   // REC: pads record into the SEQUENCER, and land on its GRID
    double gridQ = 0.25;                     // the SEQUENCER's GRID, in quarter notes

    // ---- each effect's settings
    int stopLen = 2; float stopCurve = 0.7f, stopPitch = 1.0f; int stopStart = 3; float stopWobble = 0.15f;
    int spinLen = 1; float spinSpeed = 3.0f, spinCurve = 0.4f, spinBlur = 0.2f;
    int halfSpeed = 0; bool halfKey = false; int halfGlide = 2; float halfSmooth = 0.6f, halfTone = 0.0f;
    int revSlice = 2; float revFade = 0.1f, revPitch = 0.0f, revTail = 0.3f;
    int strAmount = 1; float strGrainMs = 60.0f, strSmear = 0.5f, strSpread = 0.3f;
    int frzHold = 1; float frzSizeMs = 80.0f, frzDrift = 0.25f, frzTone = 2.0f; int frzFade = 2;
    int repSlice = 2; float repDecay = 0.2f, repPitch = 0.0f, repRamp = 0.0f, repGate = 1.0f;
    int shfSlice = 1; float shfAmount = 0.5f, shfBack = 0.2f, shfSkip = 0.1f; int shfSeed = 41; bool shfLock = false;
    int scrMove = 0, scrRate = 2; float scrDepth = 0.6f, scrFader = 0.0f;
    int glMode = 1;                          // 0 CLASSIC, 1 JUMP, 2 SWEEP UP, 3 SWEEP DOWN
    float glChaos = 0.7f, glRange = 1.0f, glAccel = 0.4f, glSpread = 0.6f, glLo = 80.0f, glHi = 8000.0f;
    int glRate = 1, glSeed = 27;
    bool glLock = false;
    int crBurst = 1; float crBits = 6.0f, crRate = 8000.0f, crDrive = 0.3f, crMix = 1.0f;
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

/** A choice from one of the timing lists, in quarter notes. */
inline double timeQ (const std::vector<std::string>& list, int i, double barQ) noexcept
{
    if (list.empty()) return 0.0;
    return noteQ (list[(size_t) std::clamp (i, 0, (int) list.size() - 1)], barQ);
}
} // namespace glis
