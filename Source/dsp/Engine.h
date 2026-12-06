#pragma once
// GLIS - the whole sound engine.
// Your track is recorded into a long buffer as it plays. A reading head follows it, and overlapping grains play
// from that head. Normally the head sits right at "now". The eleven effects move it: STOP slows it to a halt,
// SPINBACK pulls it back, REVERSE plays it backwards, REPEAT jumps it back a slice, and so on. An effect plays
// while its block on the SEQUENCER is under the play position, or while its pad is held. When two effects that
// move the head overlap, the one that started last wins. CRUSH plays on top of whichever is playing.
// The warped sound then gets its colour (tape, crush, the speed filter, echo, the FILTER knob) and is mixed
// with the dry track.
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
    void process (juce::AudioBuffer<float>& buffer, const EngineParams& p, const Transport& t);

    // ---- read by the screen (written once per block)
    std::atomic<float> inPeak[2] {}, outPeak[2] {};
    std::atomic<float> phaseNow { 0.0f };     // 0..1 through the pattern
    std::atomic<float> speedNow { 1.0f };     // the speed you hear right now
    std::atomic<float> lagMs { 0.0f };        // how far behind "now" the warped sound is
    std::atomic<int> fxActive { 0 };          // bit e set while effect e plays (from a block or a pad)
    std::atomic<int> padsActive { 0 };        // bit e set while pad e plays
    std::atomic<int> padsWaiting { 0 };       // bit e set while a pad waits for LANDS ON
    std::atomic<int> winnerNow { -1 };        // the effect moving the head, or -1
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

    // ---- REC: while it records, the engine tells the plugin when each pad starts and stops being heard, as a
    // position in the pattern (in 1/32 cells), and when a new pass of the pattern begins.
    struct RecEvent { int type = 0; int row = -1; float cell = 0.0f; int cells = 0; };
    enum RecType { recPass = 0, recDown, recUp, recEnd };
    std::atomic<int> recStateNow { 0 };       // 0 off, 1 waiting for the top of the pattern, 2 recording
    /** Takes the waiting REC events (message thread). Returns how many it wrote. */
    int readRecEvents (RecEvent* out, int maxCount)
    {
        const auto scope = recFifo.read (std::min (maxCount, recFifo.getNumReady()));
        int k = 0;
        for (int i = 0; i < scope.blockSize1; ++i) out[k++] = recQ[(size_t) (scope.startIndex1 + i)];
        for (int i = 0; i < scope.blockSize2; ++i) out[k++] = recQ[(size_t) (scope.startIndex2 + i)];
        return k;
    }

    /** Snaps the warped sound back to "now" on the next block (a preset or a set was loaded). Any thread. */
    void resync() noexcept { resyncFlag.store (true); }

    /** For the tests. */
    double currentLag() const { return lag; }
    int activeGrains() const;
    float lastRate() const { return rateNow; }

private:
    struct Grain
    {
        bool on = false;
        double pos = 0.0, rate = 1.0;
        int age = 0, len = 1, taper = 1;
        float fade = 1.0f, fadeStep = 0.0f;   // fades in or out when the head jumps
        float panL = 1.0f, panR = 1.0f;
    };

    /** What the head does on one sample. */
    struct Frame
    {
        float speed = 1.0f;     // how fast the head moves through your track (1 = normal, 0 = stopped, -1 = backwards)
        float rate = 1.0f;      // how fast the grains play (the pitch)
        float gain = 1.0f;
        float grainMs = 0.0f;   // 0 = the usual grain size
        float taper = -1.0f;    // < 0 = the usual smoothness
        float scatter = 0.0f, spread = 0.0f, tilt = 0.0f, dark = 0.0f;
        bool follow = false;    // the speed is already a smooth curve: no extra smoothing
    };

    /** One effect playing: from a block or a pad. */
    struct Ev
    {
        bool active = false;
        double startQ = 0.0, lenQ = 4.0;
        uint32_t seq = 0;
        float from = 1.0f;
        double baseLag = 0.0;
        juce::int64 idx = -1;
        int n = 0;
        double nextQ = 0.0, slice = 0.5;
        bool back = false, skip = false;
        float pitch = 1.0f;
    };

    inline float readBuf (int ch, double absPos) const noexcept;
    void spawnGrain (float rate, float sizeSamples, float taper, float scatter, float spread, int startAge, bool fadeIn);
    void jump (float rate, float sizeSamples, float taper, float scatter, float spread);
    void startEvent (int e, double startQ, double lenQ, const EngineParams& p);
    Frame headFrame (int e, double ppq, const EngineParams& p, double samplesPerQ, bool& doJump);

    /** GLITCH: slices that repeat, jump in pitch and filter frequency and fly across the stereo field, all from
        a seed so LOCK can play the same glitch again. */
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
    double lag = 0.0, maxLag = 0.0;           // samples behind "now"
    std::array<std::array<float, 8>, 2> dryRing {};
    juce::int64 dryPos = 0;

    std::array<Grain, 16> grains {};
    float spawnCounter = 0.0f;
    FastRandom rng;
    float rateNow = 1.0f;

    // clock
    double internalPpq = 0.0;
    bool lastSynced = false, firstBlock = true, justStarted = true;
    juce::int64 lastPatternIdx = 0, lastCatchIdx = -1, cellPatternIdx = -1;
    double lastPatternQ = -1.0, barQNow = 4.0;
    int lastCell = -1;

    // effects
    std::array<Ev, kNumFx> ev {};
    uint32_t seqCounter = 0;
    std::array<bool, kNumFx> blockOn {};
    int lastWinner = -1;
    float speedSm = 1.0f;
    bool recovering = false;                  // STOP's START UP, speeding back up
    double recStartQ = 0.0, recLenQ = 0.0;
    float recFrom = 1.0f, recPitch = 1.0f;
    bool catchPending = false;

    // pads
    std::array<bool, kNumFx> padActive {}, waiting {}, lastRequest {}, lastRaw {}, tapPending {};
    std::array<juce::int64, kNumFx> waitIndex {};
    std::array<double, kNumFx> tapUntil {}, minUntil {};

    // REC
    static constexpr int kRecQueue = 2048;
    std::array<RecEvent, kRecQueue> recQ {};
    juce::AbstractFifo recFifo { kRecQueue };
    int recState = 0;
    std::array<bool, kNumFx> recPad {};
    juce::int64 recPIdx = 0;
    float recLastCell = 0.0f;
    void pushRec (int type, int row, float cell, int cells) noexcept
    {
        const auto scope = recFifo.write (1);
        RecEvent re { type, row, cell, cells };
        if (scope.blockSize1 > 0) recQ[(size_t) scope.startIndex1] = re;
        else if (scope.blockSize2 > 0) recQ[(size_t) scope.startIndex2] = re;
    }

    // glitch and crush
    GlitchRun glitch;
    Svf glFilter;
    float glAmt = 0.0f, glPanSm = 0.0f;
    bool glFilterOn = false;
    float crAmt = 0.0f, crPhase = 1.0f;
    float crHold[2] {};

    // head colour
    float gateGain = 1.0f, tapeGain = 1.0f, tiltSm = 0.0f, darkSm = 0.0f, tailSend = 0.0f, scrPhaseW = 0.0f;
    float toneLowG = 1.0f, toneHighG = 1.0f;
    double wobPhase = 0.0;
    DelayLine tail;

    // colour and master
    double wowPhase = 0.0, flutterPhase = 0.0;
    OnePoleLP warmLp, toneLp;
    Svf filter, sweepLp, sweepHp;
    float filterHz = 18000.0f;
    float crushHold[2] {};
    int crushCounter = 0;
    DelayLine echo, jet;
    double jetPhase = 0.0;
    float jetFbL = 0.0f, jetFbR = 0.0f;
    Biquad lowLp1, lowLp2, lowHp1, lowHp2;
    float lowHzSet = -1.0f;
    OnePoleHP dcBlock;
    float fbL = 0.0f, fbR = 0.0f;
    Smoother mixSm, inSm, outSm, widthSm, sweepSm;
    float moveAmt = 0.0f;
};
} // namespace glis
