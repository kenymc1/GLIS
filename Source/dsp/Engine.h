#pragma once
// GLIS - the whole sound engine.
// Your track is recorded into a long buffer as it plays. A reading head follows it at whatever speed the
// time lane, the chop steps and the moves ask for, and overlapping grains play from that head, so the sound
// can slow, stop, reverse, repeat and stutter while it stays in time with your song. Every pattern the head
// snaps back to "now". The warped sound then gets its colour (tape, crush, filter, echo) and is mixed with
// the dry track.
#include <atomic>
#include <juce_audio_basics/juce_audio_basics.h>
#include "Common.h"
#include "EngineParams.h"

namespace glis
{
class Engine
{
public:
    /** The warped sound always reads this many samples behind the newest input; the dry track is delayed to match. */
    static constexpr int kLatency = 3;
    static constexpr double kBufferSeconds = 24.0;

    void prepare (double sampleRate, int maxBlock);
    void reset();
    void process (juce::AudioBuffer<float>& buffer, const EngineParams& p, const Transport& t, const MoveEvents& moves);

    // ---- read by the screen (written once per block)
    std::atomic<float> inPeak[2] {}, outPeak[2] {};
    std::atomic<float> phaseNow { 0.0f };     // 0..1 through the pattern
    std::atomic<float> speedNow { 1.0f };     // the speed you hear right now
    std::atomic<float> lagMs { 0.0f };        // how far behind "now" the warped sound is
    std::atomic<int> stepNow { 0 };
    std::atomic<int> stepCount { kNumSteps };  // steps in one pattern at the current GRID (over 32: the steps play again)
    std::atomic<int> movesActive { 0 };       // bit m set while move m plays
    std::atomic<int> movesWaiting { 0 };      // bit m set while a move waits for QUANTISE
    std::atomic<float> bpm { 120.0f };
    std::atomic<int> sigNum { 4 }, sigDen { 4 };
    std::atomic<bool> hostSync { false };

    // ---- for the drag-out recorder, valid right after process() on the audio thread
    int patternStartAt = -1;                  // sample in the last block where a new pattern began, or -1
    bool clockJumped = false;                 // the song position jumped (or the pattern length changed) at the block's start
    int barsNow = 1;                          // the pattern length in bars

    static constexpr int fifoSize = 4096;
    float fifo[fifoSize] {};                  // the output, for the wet/dry view
    float fifoDry[fifoSize] {};
    std::atomic<int> fifoWrite { 0 };

    double getSampleRate() const { return sr; }

    /** Snaps the warped sound back to "now" on the next block (a preset or a set was loaded). Any thread. */
    void resync() noexcept { resyncFlag.store (true); }

    /** For the tests. */
    double currentLag() const { return lag; }
    int activeGrains() const;

private:
    struct Grain
    {
        bool on = false;
        double pos = 0.0, rate = 1.0;
        int age = 0, len = 1, taper = 1;
        float fade = 1.0f, fadeStep = 0.0f;   // fades in or out when the head jumps
    };

    inline float readBuf (int ch, double absPos) const noexcept;
    void spawnGrain (float rate, float sizeSamples, float taper, float scatter, int startAge, bool fadeIn);
    void jump (float rate, float sizeSamples, float taper, float scatter);
    void startMove (int m, double ppq, double quant, const EngineParams& p);

    /** The new GLITCH (0.5): slices that repeat, jump in pitch and filter frequency and fly across the stereo
        field, all from a seed so LOCK can play the same glitch again. */
    struct GlitchRun
    {
        bool on = false, first = true;
        double startQ = 0.0, lenQ = 1.0, nextQ = 0.0, sliceQ = 0.125;
        FastRandom rng;
        float pitch = 1.0f, freq = 1000.0f, pan = 0.0f;
    };
    void startGlitch (GlitchRun& g, const EngineParams& p, double ppq, double lenQ);
    /** Moves a glitch on to ppq. Returns true when a new slice starts; repeatQ is how far to jump back (0 for none). */
    bool tickGlitch (GlitchRun& g, const EngineParams& p, double ppq, double& repeatQ);

    double sr = 44100.0;
    std::vector<float> buf[2];
    int bufMask = 0;
    juce::int64 wAbs = 0;                     // absolute index of the newest sample written
    std::atomic<bool> resyncFlag { false };
    bool resyncPending = false;
    double lag = 0.0, laneLag = 0.0, maxLag = 0.0;   // samples behind "now": what you hear, and what the lane and chops play
    double bendLag = 0.0;                     // what the lane alone would play, without the chops (for CATCH UP)
    std::array<std::array<float, 8>, 2> dryRing {};
    juce::int64 dryPos = 0;

    std::array<Grain, 12> grains {};
    float spawnCounter = 0.0f;
    FastRandom rng;

    // clock
    double internalPpq = 0.0;
    bool lastSynced = false, firstBlock = true, justStarted = true;
    int lastStep = -1;
    juce::int64 lastStepIdx = -1, lanePatternIdx = 0, lastCatchIdx = -1;
    double lastPhase = 0.0;
    juce::int64 lastPatternIdx = 0;
    double lastPatternQ = -1.0;

    // speed
    float laneSm = 1.0f, moveSm = 1.0f;
    bool wasMoving = false;
    float tapeGain = 1.0f, gateGain = 1.0f, moveAmt = 0.0f;

    // chop state for the current step
    int stepChop = 0;
    double glitchQ = 0.0;
    juce::int64 subIndex = -1;
    float glitchPitch = 1.0f;

    // moves
    std::array<bool, kNumMoves> keyHeld {}, latched {}, active {}, waiting {}, lastRequest {};
    std::array<juce::int64, kNumMoves> waitIndex {};
    std::array<bool, kNumMoves> lastRaw {}, tapPending {};   // a key let go before its QUANTISE line still plays
    std::array<double, kNumMoves> tapUntil {};
    double brakeStartPpq = 0.0, repeatQ = 0.5;
    float brakeFrom = 1.0f;
    juce::int64 repeatIndex = -1, moveGlitchIndex = -1;
    float moveGlitchPitch = 1.0f;

    // 0.5: pad rows, HOLD and the new glitch
    std::array<double, kNumMoves> minUntil {};
    double brakeQ = 1.0, barQNow = 4.0;
    GlitchRun padGlitch, stepGlitch;
    Svf glFilter;
    float glAmt = 0.0f, glPanSm = 0.0f;
    bool glFilterOn = false;

    // colour and master
    double wowPhase = 0.0, flutterPhase = 0.0;
    OnePoleLP warmLp, toneLp;
    Svf filter;
    float filterHz = 18000.0f;
    float crushHold[2] {};
    int crushCounter = 0;
    DelayLine echo, dryDelay, jet;
    double jetPhase = 0.0;
    float jetFbL = 0.0f, jetFbR = 0.0f;
    Biquad lowLp1, lowLp2, lowHp1, lowHp2;
    float lowHzSet = -1.0f;
    OnePoleHP dcBlock;
    float fbL = 0.0f, fbR = 0.0f;
    Smoother mixSm, inSm, outSm, widthSm, duckSm;
};
} // namespace glis
