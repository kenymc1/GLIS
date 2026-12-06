// GLIS - sound engine tests (0.6). Run: ./GlisDspTests  (exit code 0 = all passed)
#include "dsp/Engine.h"
#include "dsp/Recorder.h"
#include "dsp/Bounce.h"
#include "dsp/Modes.h"
#include "legacy/Convert.h"
#include <cstring>
#include <set>
#include <cstdio>
#include <functional>
#include <random>

using namespace glis;

static int failures = 0, checks = 0;
#define CHECK(cond, ...) do { ++checks; if (! (cond)) { ++failures; std::printf ("  FAIL: " __VA_ARGS__); std::printf ("   [line %d]\n", __LINE__); } else { std::printf ("  ok: " __VA_ARGS__); std::printf ("\n"); } } while (0)

constexpr double kSr = 48000.0;
constexpr int kBlock = 512;
constexpr int beat = 24000, bar = 4 * beat;   // 120 bpm at 48 kHz
constexpr int cellS = beat / 8;               // one 1/32 note

static EngineParams cleanParams()
{
    EngineParams p;
    p.tapeOn = false; p.filterOn = false; p.crushOn = false; p.echoOn = false;
    return p;
}

/** What the engine said after each block. */
struct Seen { std::vector<int> fx, pads, waiting; std::vector<float> speed; std::vector<double> lag; };

/** Runs `seconds` of a signal through a fresh engine at 120 bpm with the host playing from bar 1.
    before(block, p, t) may change things before each block. Returns the output (stereo). */
static juce::AudioBuffer<float> run (Engine& e, EngineParams p, double seconds, std::function<float (int)> signal,
                                     std::function<void (int, EngineParams&, Transport&)> before = {}, Seen* seen = nullptr)
{
    e.prepare (kSr, kBlock);
    Transport t; t.hasHost = true; t.playing = true; t.bpm = 120.0; t.ppq = 0.0;
    const int n = (int) (kSr * seconds);
    juce::AudioBuffer<float> out (2, n);
    juce::AudioBuffer<float> blockBuf (2, kBlock);
    for (int start = 0, b = 0; start < n; start += kBlock, ++b)
    {
        const int len = std::min (kBlock, n - start);
        juce::AudioBuffer<float> view (blockBuf.getArrayOfWritePointers(), 2, len);
        for (int i = 0; i < len; ++i) { const float x = signal (start + i); view.setSample (0, i, x); view.setSample (1, i, x); }
        t.ppq = (double) start / kSr * 2.0;   // 120 bpm: 2 quarter notes a second
        if (before) before (b, p, t);
        e.process (view, p, t);
        for (int c = 0; c < 2; ++c) out.copyFrom (c, start, view, c, 0, len);
        if (seen != nullptr)
        {
            seen->fx.push_back (e.fxActive.load()); seen->pads.push_back (e.padsActive.load()); seen->waiting.push_back (e.padsWaiting.load());
            seen->speed.push_back (e.speedNow.load()); seen->lag.push_back (e.currentLag());
        }
    }
    return out;
}

/** The block index a sample falls in. */
static int blk (int sample) { return sample / kBlock; }

static float rms (const juce::AudioBuffer<float>& b, int from, int to)
{
    double s = 0.0;
    to = std::min (to, b.getNumSamples());
    for (int i = from; i < to; ++i) s += (double) b.getSample (0, i) * b.getSample (0, i);
    return (float) std::sqrt (s / std::max (1, to - from));
}

/** Frequency from upward zero crossings. */
static float pitchOf (const juce::AudioBuffer<float>& b, int from, int to)
{
    int crossings = 0, first = -1, last = -1;
    for (int i = from + 1; i < to; ++i)
        if (b.getSample (0, i - 1) <= 0.0f && b.getSample (0, i) > 0.0f) { ++crossings; if (first < 0) first = i; last = i; }
    if (crossings < 2) return 0.0f;
    return (float) ((crossings - 1) * kSr / (double) (last - first));
}

/** Frequency by autocorrelation (better when grains splice the wave). */
static float pitchAc (const juce::AudioBuffer<float>& b, int from, int to)
{
    const float* x = b.getReadPointer (0);
    int best = 0; double bestV = -1.0e9;
    for (int lag = 120; lag < 330; ++lag)
    {
        double v = 0.0;
        for (int i = from; i + lag < to; i += 2) v += (double) x[i] * x[i + lag];
        if (v > bestV) { bestV = v; best = lag; }
    }
    return best > 0 ? (float) (kSr / best) : 0.0f;
}

static bool allFinite (const juce::AudioBuffer<float>& b, float& peak)
{
    bool ok = true; peak = 0.0f;
    for (int c = 0; c < b.getNumChannels(); ++c)
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            const float v = b.getSample (c, i);
            ok = ok && std::isfinite (v);
            peak = std::max (peak, std::abs (v));
        }
    return ok;
}

static auto sine (float hz, float amp = 0.5f) { return [hz, amp] (int i) { return amp * (float) std::sin (2.0 * 3.141592653589793 * hz * i / kSr); }; }

/** Plays `seconds` through an engine and the drag-out recorder. where(sampleIndex, t) sets the song position per block. */
static void runRecorded (Engine& e, Recorder& rec, double seconds, std::function<float (int)> signal,
                         std::function<void (int, Transport&)> where, EngineParams p = cleanParams())
{
    e.prepare (kSr, kBlock);
    rec.prepare (kSr, Engine::kLatency);
    Transport t; t.hasHost = true; t.playing = true; t.bpm = 120.0; t.ppq = 0.0;
    const int n = (int) (kSr * seconds);
    juce::AudioBuffer<float> blockBuf (2, kBlock);
    for (int start = 0; start < n; start += kBlock)
    {
        const int len = std::min (kBlock, n - start);
        juce::AudioBuffer<float> view (blockBuf.getArrayOfWritePointers(), 2, len);
        for (int i = 0; i < len; ++i) { const float x = signal (start + i); view.setSample (0, i, x); view.setSample (1, i, x); }
        where (start, t);
        e.process (view, p, t);
        rec.write (view.getReadPointer (0), view.getReadPointer (1), len, e.patternStartAt, e.clockJumped,
                   e.bpm.load(), e.barsNow, e.sigNum.load(), e.sigDen.load(), e.hostSync.load());
    }
}

static float takeRms (const Recorder::Take& t, int from, int to)
{
    double s = 0.0;
    to = std::min (to, t.length());
    for (int i = from; i < to; ++i) s += (double) t.left[(size_t) i] * t.left[(size_t) i];
    return (float) std::sqrt (s / std::max (1, to - from));
}

/** True when bit e was on in every block from sample a to sample b. */
static bool onThrough (const Seen& s, int e, int a, int b)
{
    for (int k = blk (a); k <= blk (b) && k < (int) s.fx.size(); ++k) if (((s.fx[(size_t) k] >> e) & 1) == 0) return false;
    return true;
}
static bool offThrough (const Seen& s, int e, int a, int b)
{
    for (int k = blk (a); k <= blk (b) && k < (int) s.fx.size(); ++k) if (((s.fx[(size_t) k] >> e) & 1) != 0) return false;
    return true;
}

int main()
{
    std::printf ("Blocks: painting, erasing and saving\n");
    {
        Blocks b;
        CHECK (b.empty() && b.blockCount() == 0, "a new SEQUENCER is empty");
        b.addBlock (fxStop, 8, 8);
        b.addBlock (fxStop, 16, 4);   // right beside it: still two blocks
        CHECK (b.blocksOf (fxStop).size() == 2, "two blocks side by side stay two blocks");
        int f = 0, l = 0;
        CHECK (b.blockAt (fxStop, 12, f, l) && f == 8 && l == 8, "a cell knows its block (first %d, length %d)", f, l);
        b.eraseRange (fxStop, 10, 2);
        const auto v = b.blocksOf (fxStop);
        CHECK (v.size() == 3 && v[0] == std::make_pair (8, 2) && v[1] == std::make_pair (12, 4) && v[2] == std::make_pair (16, 4),
               "erasing the middle of a block leaves its two ends as blocks");
        b.addBlock (fxStop, 6, 12);
        CHECK (b.blocksOf (fxStop).size() == 2 && b.blocksOf (fxStop)[0] == std::make_pair (6, 12), "painting over blocks replaces them");
        b.addBlock (fxCrush, 500, 40);
        CHECK (b.blocksOf (fxCrush)[0] == std::make_pair (500, 12), "a block can't run past bar 16");
        b.setMuted (fxGlitch, true);
        const auto text = b.toString();
        CHECK (Blocks::fromString (text) == b, "blocks and mutes save and load exactly (%s)", text.c_str());
        const auto junk = Blocks::fromString ("x 99:3:4 2:-5:4 3:600:2 4:2:0 m99999 ::: 5:1:3");
        CHECK (junk.blockCount() == 1 && junk.isOn (5, 2), "a damaged save loads what it can and ignores the rest");
        b.clear();
        CHECK (b.empty() && b.muted == 0, "CLEAR empties every row");
    }

    std::printf ("\nNothing painted: your sound passes through\n");
    {
        Engine e; Seen s;
        auto out = run (e, cleanParams(), 2.0, sine (220.0f), {}, &s);
        CHECK (std::abs (pitchOf (out, beat, 3 * beat) - 220.0f) < 1.0f, "same pitch (%.2f Hz)", pitchOf (out, beat, 3 * beat));
        CHECK (std::abs (rms (out, beat, 3 * beat) - 0.3536f) < 0.03f, "same level (rms %.3f)", rms (out, beat, 3 * beat));
        bool none = true;
        for (auto x : s.fx) none = none && x == 0;
        CHECK (none, "no effect plays");
    }

    // a one-beat block on beat 2 of every effect: it plays through its block, stops after, the sound is sane, and with
    // CATCH UP the track is back in time with the song within a 1/16 of the block's end
    std::printf ("\nEvery effect plays through its block and lets go after\n");
    for (int fx = 0; fx < kNumFx; ++fx)
    {
        Blocks b; b.addBlock (fx, 8, 8);
        auto p = cleanParams(); p.blocks = &b; p.bars = 1;
        Engine e; Seen s;
        auto out = run (e, p, 4.5, sine (220.0f), {}, &s);
        float peak = 0.0f;
        const bool fin = allFinite (out, peak);
        const bool during = onThrough (s, fx, beat + kBlock, 2 * beat - kBlock);
        const bool before = offThrough (s, fx, kBlock, beat - kBlock);
        const bool after = offThrough (s, fx, 2 * beat + kBlock, 3 * beat);
        const bool again = onThrough (s, fx, bar + beat + kBlock, bar + 2 * beat - kBlock);
        // back in time: by beat 3 and a 1/16 (plus STOP's start-up, which glides back over its own time)
        const int backBy = 2 * beat + beat / 4 + (fx == fxStop ? beat / 2 : 0) + 2 * kBlock;
        const double lagBack = s.lag[(size_t) blk (backBy)];
        CHECK (fin && peak < 3.0f && during && before && after && again && std::abs (lagBack) < 2.0,
               "%-8s on for its beat, off around it, again next bar; back in time after (%.1f samples late), peak %.2f",
               fxName (fx), lagBack, peak);
    }

    std::printf ("\nWhat each effect does to the sound\n");
    {
        auto one = [] (int fx, std::function<void (EngineParams&)> set, Seen& s, int bars = 1)
        {
            static Blocks b; b.clear(); b.addBlock (fx, 8, 16);   // beats 2 and 3
            auto p = cleanParams(); p.blocks = &b; p.bars = bars;
            if (set) set (p);
            Engine e;
            return run (e, p, 2.5, sine (220.0f), {}, &s);
        };
        {
            Seen s;
            auto out = one (fxStop, [] (EngineParams& p) { p.stopLen = 1; p.stopStart = 0; }, s);   // a 1/4 stop
            const float mid = s.speed[(size_t) blk (beat + beat / 2)], end = s.speed[(size_t) blk (2 * beat + beat / 2)];
            CHECK (mid > 0.05f && mid < 0.95f && end < 0.02f, "STOP slows the tape (speed %.2f half way) to a halt (%.3f)", mid, end);
            CHECK (pitchOf (out, beat + beat / 4, beat + beat / 2) < 200.0f, "the pitch falls with it, like a tape (%.0f Hz)", pitchOf (out, beat + beat / 4, beat + beat / 2));
            CHECK (rms (out, 2 * beat + beat / 4, 3 * beat - kBlock) < 0.02f, "and it's quiet once the tape has stopped (rms %.4f)", rms (out, 2 * beat + beat / 4, 3 * beat - kBlock));
            CHECK (rms (out, 3 * beat + beat / 4, 4 * beat) > 0.25f, "then the sound is back after the block");
        }
        {
            Seen s;
            auto out = one (fxStop, [] (EngineParams& p) { p.stopLen = 1; p.stopStart = 3; }, s);   // START UP 1/8
            const float rising = s.speed[(size_t) blk (3 * beat + beat / 4)];
            CHECK (rising > 0.05f && rising < 0.95f, "START UP: the tape speeds back up after a stop (speed %.2f on the way)", rising);
        }
        {
            Seen s;
            auto out = one (fxHalf, [] (EngineParams& p) { p.halfSpeed = 0; p.halfGlide = 0; }, s);
            const float hz = pitchOf (out, beat + beat / 4, 3 * beat - beat / 4);
            CHECK (std::abs (hz - 110.0f) < 4.0f, "HALF plays at half speed, an octave down (%.1f Hz)", hz);
        }
        {
            Seen s;
            auto out = one (fxHalf, [] (EngineParams& p) { p.halfSpeed = 0; p.halfGlide = 0; p.halfKey = true; }, s);
            const float hz = pitchAc (out, beat + beat / 4, beat + beat / 4 + 9600);
            CHECK (std::abs (hz - 220.0f) < 8.0f && s.speed[(size_t) blk (2 * beat)] < 0.6f, "HALF with KEEP KEY: half speed, same key (%.1f Hz)", hz);
        }
        {
            Seen s;
            one (fxRev, {}, s);
            CHECK (s.speed[(size_t) blk (2 * beat)] < -0.9f, "REVERSE runs backwards (speed %.2f)", s.speed[(size_t) blk (2 * beat)]);
        }
        {
            Seen s;
            one (fxSpin, [] (EngineParams& p) { p.spinSpeed = 3.0f; }, s);
            float least = 1.0f;
            for (int k = blk (beat); k < blk (3 * beat); ++k) least = std::min (least, s.speed[(size_t) k]);
            CHECK (least < -2.0f, "SPINBACK whips backwards fast (speed down to %.2f)", least);
        }
        {
            // the sound stops on beat 2, FREEZE holds the moment
            static Blocks b; b.clear(); b.addBlock (fxFreeze, 8, 16);
            auto p = cleanParams(); p.blocks = &b; p.bars = 1; p.frzFade = 0;
            Engine e;
            auto out = run (e, p, 2.0, [] (int i) { return i < beat + beat / 2 ? sine (220.0f) (i) : 0.0f; });
            CHECK (rms (out, 2 * beat, 3 * beat - kBlock) > 0.05f, "FREEZE keeps sounding after the sound stops (rms %.3f)", rms (out, 2 * beat, 3 * beat - kBlock));
            CHECK (rms (out, 3 * beat + beat / 2, 4 * beat) < 0.01f, "and lets it go after its block");
        }
        {
            // a short click on beat 2 only: REPEAT plays it again and again through its block
            static Blocks b; b.clear(); b.addBlock (fxRepeat, 8, 16);
            auto p = cleanParams(); p.blocks = &b; p.bars = 1; p.repSlice = 2; p.repDecay = 0.0f;   // 1/16 slices
            Engine e;
            auto click = [] (int i) { const int k = i - beat; return (k >= 0 && k < 600) ? 0.6f * (float) std::sin (k * 0.13) : 0.0f; };
            auto out = run (e, p, 1.8, click);
            int hits = 0;
            for (int k = 1; k < 8; ++k) hits += rms (out, beat + k * beat / 4, beat + k * beat / 4 + 600) > 0.1f ? 1 : 0;
            CHECK (hits >= 6, "REPEAT plays the first 1/16 over and over (%d of 7 repeats heard)", hits);
        }
        {
            // 1/16 bursts: crushed on the first 1/16 of each 1/8, clean on the second
            Seen s;
            auto out = one (fxCrush, [] (EngineParams& p) { p.crBits = 3.0f; p.crRate = 4000.0f; p.crMix = 1.0f; p.crBurst = 1; }, s);
            const auto dry = sine (220.0f);
            auto err = [&] (int a, int b) { double d = 0.0; for (int i = a; i < b; ++i) { const double x = out.getSample (0, i) - dry (i - Engine::kLatency); d += x * x; } return (float) std::sqrt (d / (b - a)); };
            const int s16 = beat / 4;
            const float on = err (2 * beat + 600, 2 * beat + s16 - 600), off = err (2 * beat + s16 + 600, 2 * beat + 2 * s16 - 600);
            CHECK (on > 0.05f && off < 0.01f, "CRUSH crunches in 1/16 bursts (crushed %.3f, between bursts %.4f)", on, off);
        }
        for (int fx : { (int) fxShuffle, (int) fxScratch, (int) fxGlitch, (int) fxStretch })
        {
            Seen s;
            auto out = one (fx, {}, s);
            float d = 0.0f;
            const auto dry = sine (220.0f);
            for (int i = beat + beat / 4; i < 3 * beat - beat / 4; ++i) d = std::max (d, std::abs (out.getSample (0, i) - dry (i - Engine::kLatency)));
            CHECK (d > 0.1f && rms (out, 3 * beat + beat / 2, 4 * beat) > 0.25f, "%s changes the sound in its block and gives it back after", fxName (fx));
        }
        {
            // GLITCH with a seed and LOCK plays the same every time
            auto play = [] (int seed)
            {
                static Blocks b; b.clear(); b.addBlock (fxGlitch, 8, 16);
                auto p = cleanParams(); p.blocks = &b; p.bars = 1; p.glSeed = seed; p.glLock = true;
                Engine e;
                return run (e, p, 2.0, sine (220.0f));
            };
            auto a = play (27), b2 = play (27), c = play (28);
            float same = 0.0f, diff = 0.0f;
            for (int i = 0; i < a.getNumSamples(); ++i) { same = std::max (same, std::abs (a.getSample (0, i) - b2.getSample (0, i))); diff = std::max (diff, std::abs (a.getSample (0, i) - c.getSample (0, i))); }
            CHECK (same < 1.0e-6f && diff > 0.05f, "GLITCH locked: the same seed plays the same, another seed plays another");
        }
    }

    std::printf ("\nMuted rows and longer patterns\n");
    {
        Blocks b; b.addBlock (fxHalf, 8, 8); b.setMuted (fxHalf, true);
        auto p = cleanParams(); p.blocks = &b; p.bars = 1;
        Engine e; Seen s;
        run (e, p, 2.0, sine (220.0f), {}, &s);
        CHECK (offThrough (s, fxHalf, 0, 3 * bar / 2), "a muted row doesn't play");

        Blocks b2; b2.addBlock (fxRev, 40, 8);   // bar 2, beat 2
        auto p2 = cleanParams(); p2.blocks = &b2; p2.bars = 2;
        Engine e2; Seen s2;
        run (e2, p2, 8.5, sine (220.0f), {}, &s2);
        CHECK (offThrough (s2, fxRev, 0, bar + beat - kBlock) && onThrough (s2, fxRev, bar + beat + kBlock, bar + 2 * beat - kBlock)
               && offThrough (s2, fxRev, 2 * bar, 3 * bar + beat - kBlock) && onThrough (s2, fxRev, 3 * bar + beat + kBlock, 3 * bar + 2 * beat - kBlock),
               "in a 2-bar pattern a block in bar 2 plays in bars 2 and 4, not 1 and 3");

        // a block painted past the LENGTH doesn't play
        Blocks b3; b3.addBlock (fxRev, 40, 8);
        auto p3 = cleanParams(); p3.blocks = &b3; p3.bars = 1;
        Engine e3; Seen s3;
        run (e3, p3, 4.0, sine (220.0f), {}, &s3);
        CHECK (offThrough (s3, fxRev, 0, 2 * bar - kBlock), "a block past the pattern's LENGTH stays quiet");
    }

    std::printf ("\nPads: hold one to play it, it lands on the beat\n");
    {
        // hold REVERSE from a bit after beat 1, LANDS ON 1/4: it waits, then starts on beat 2
        auto p = cleanParams(); p.quantise = 3;   // LANDS ON 1/4
        const int pressAt = beat / 3, letGo = 3 * beat;
        Engine e; Seen s;
        run (e, p, 2.5, sine (220.0f), [&] (int b, EngineParams& q, Transport&) { q.padPressed[fxRev] = b * kBlock >= pressAt && b * kBlock < letGo; }, &s);
        const bool waited = ((s.waiting[(size_t) blk (beat / 2)] >> fxRev) & 1) != 0;
        CHECK (waited && offThrough (s, fxRev, pressAt + kBlock, beat - kBlock), "pressed off the beat, it waits for the next beat");
        CHECK (onThrough (s, fxRev, beat + kBlock, letGo - kBlock) && ((s.pads[(size_t) blk (2 * beat)] >> fxRev) & 1) != 0, "then plays from the beat for as long as you hold it");
        CHECK (offThrough (s, fxRev, letGo + 2 * kBlock, 4 * beat), "and stops when you let go");

        // a quick tap let go before the beat still plays
        Engine e2; Seen s2;
        run (e2, p, 2.0, sine (220.0f), [&] (int b, EngineParams& q, Transport&) { q.padPressed[fxStop] = b * kBlock >= pressAt && b * kBlock < pressAt + 3 * kBlock; }, &s2);
        CHECK (onThrough (s2, fxStop, beat + kBlock, beat + beat / 4), "a quick tap before the beat still plays when the beat comes");

        // a pad over a block of the same effect: one effect, no double start
        Blocks b; b.addBlock (fxHalf, 0, 32);
        auto pb = cleanParams(); pb.blocks = &b; pb.bars = 1; pb.quantise = 0;
        Engine e3; Seen s3;
        auto out = run (e3, pb, 2.0, sine (220.0f), [&] (int k, EngineParams& q, Transport&) { q.padPressed[fxHalf] = k * kBlock > beat && k * kBlock < 2 * beat; }, &s3);
        float peak = 0.0f;
        CHECK (allFinite (out, peak) && onThrough (s3, fxHalf, kBlock, bar - kBlock), "a pad held over its own block keeps playing smoothly");
    }

    std::printf ("\nMODES and the eight SOUND knobs keep everything in range\n");
    {
        std::mt19937 rng (7);
        std::uniform_real_distribution<float> u (0.0f, 1.0f);
        bool ok = true;
        for (int m = 0; m < kNumModes; ++m)
            for (int k = 0; k < 40; ++k)
            {
                EngineParams q;
                applyMode (q, m, { u (rng), u (rng), u (rng), u (rng) });
                applyBigKnobs (q, u (rng), u (rng), u (rng), u (rng), u (rng));
                ok = ok && q.sizeMs >= 5.0f && q.sizeMs <= 1000.0f && q.speedDepth >= 0.0f && q.speedDepth <= 2.0f
                     && q.tapeAmt >= 0.0f && q.tapeAmt <= 1.0f && q.crushAmt >= 0.0f && q.crushAmt <= 1.0f && std::isfinite (q.tone);
            }
        CHECK (ok, "every mode with any macros and knobs stays in range");
        EngineParams a, b;
        applyBigKnobs (b, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f);
        CHECK (std::abs (a.sizeMs - b.sizeMs) < 1.0e-6f && std::abs (a.speedDepth - b.speedDepth) < 1.0e-6f && std::abs (a.tapeAmt - b.tapeAmt) < 1.0e-6f && a.crushOn == b.crushOn, "knobs in the middle leave your sound as it is");

        for (int m = 0; m < kNumModes; ++m)
        {
            Blocks bl; bl.addBlock (fxStop, 8, 8); bl.addBlock (fxGlitch, 20, 6); bl.addBlock (fxShuffle, 28, 4);
            auto p = cleanParams(); p.blocks = &bl; p.bars = 1;
            applyMode (p, m, { 0.9f, 0.1f, 0.8f, 0.3f });
            Engine e;
            auto out = run (e, p, 2.5, sine (220.0f));
            float peak = 0.0f;
            CHECK (allFinite (out, peak) && peak < 4.0f, "%s plays blocks cleanly (peak %.2f)", modeInfo (m).name, peak);
        }
    }

    std::printf ("\nCATCH UP\n");
    {
        Blocks b; b.addBlock (fxHalf, 0, 8);   // the first beat at half speed
        auto p = cleanParams(); p.blocks = &b; p.bars = 1; p.halfGlide = 0; p.catchUp = false;
        Engine e1, e2; Seen s1, s2;
        run (e1, p, 2.0, sine (220.0f), {}, &s1);
        p.catchUp = true;
        run (e2, p, 2.0, sine (220.0f), {}, &s2);
        const double off = s1.lag[(size_t) blk (2 * beat)], on = s2.lag[(size_t) blk (2 * beat)];
        CHECK (std::abs (off - beat / 2.0) < 0.05 * beat, "CATCH UP off: half a beat late after a beat at half speed (%.0f samples)", off);
        CHECK (std::abs (on) < 2.0, "CATCH UP on: back on the beat (%.1f samples late)", on);
        CHECK (std::abs (s1.lag[(size_t) blk (bar + beat / 2)]) < 2.0, "CATCH UP off still lines up again when the pattern comes round");
    }

    std::printf ("\nOld sets turn into blocks\n");
    {
        using legacy::Values;
        CHECK (! legacy::isOld ({ { "s_bend", 50.0f } }) && legacy::isOld ({ { "lane_01", 0.75f } }) && legacy::isOld ({ { "chop_01", 1.0f } }),
               "it can tell an old set from a new one");
        CHECK (legacy::isLegacyId ("lane_05") && legacy::isLegacyId ("fast_t03") && legacy::isLegacyId ("stop_n") && ! legacy::isLegacyId ("stop_len")
               && ! legacy::isLegacyId ("rev_tail") && ! legacy::isLegacyId ("stop_start"), "old settings are told apart from 0.6's with similar names");

        // a 1-bar time lane: beat 2 at half speed, beat 4 backwards
        Values v { { "pattern", 0.0f }, { "glide", 0.0f }, { "speed", 100.0f } };
        for (int i = 0; i < legacy::kNumPoints; ++i)
        {
            const int q = i / 8;
            v[legacy::laneId (i)] = legacy::speedToLane (q == 1 ? 0.5f : (q == 3 ? -1.0f : 1.0f));
        }
        auto c = legacy::convert (v);
        CHECK (c.blocks.blocksOf (fxHalf).size() == 1 && c.blocks.blocksOf (fxHalf)[0] == std::make_pair (8, 8), "a slow stretch of lane becomes a HALF block");
        CHECK (c.blocks.blocksOf (fxRev).size() == 1 && c.blocks.blocksOf (fxRev)[0] == std::make_pair (24, 8), "a backwards stretch becomes a REVERSE block");

        // the same lane gliding: it passes through a halt on the way into and out of backwards, which isn't a STOP
        v["glide"] = 1.0f;
        auto cg = legacy::convert (v);
        CHECK (cg.blocks.rowEmpty (fxStop) && ! cg.blocks.rowEmpty (fxRev), "a gliding lane into backwards makes no stray STOP blocks (%s)", cg.blocks.toString().c_str());
        v["glide"] = 0.0f;

        // a lane that slows to a halt
        Values w { { "pattern", 0.0f }, { "glide", 1.0f } };
        for (int i = 0; i < legacy::kNumPoints; ++i)
            w[legacy::laneId (i)] = legacy::speedToLane (i < 16 ? 1.0f : (i < 24 ? 1.0f - (float) (i - 15) / 9.0f : 0.0f));
        auto c2 = legacy::convert (w);
        const auto stops = c2.blocks.blocksOf (fxStop);
        CHECK (stops.size() == 1 && stops[0].first <= 20 && stops[0].first + stops[0].second >= 31, "slowing to a halt becomes one STOP block (cells %d to %d)",
               stops.empty() ? -1 : stops[0].first, stops.empty() ? -1 : stops[0].first + stops[0].second);

        // chop steps (AUTO grid, 1 bar: a step is a 1/32)
        Values ch { { "pattern", 0.0f } };
        ch[legacy::chopId (4)] = (float) legacy::chopRepeat; ch[legacy::chopId (5)] = (float) legacy::chopRepeat;
        ch[legacy::chopId (10)] = (float) legacy::chopSkip; ch[legacy::chopId (20)] = (float) legacy::chopGlitch;
        auto c3 = legacy::convert (ch);
        CHECK (c3.blocks.isOn (fxRepeat, 4) && c3.blocks.isOn (fxRepeat, 5) && c3.blocks.isOn (fxShuffle, 10) && c3.blocks.isOn (fxGlitch, 20)
               && c3.blocks.blockCount() == 4, "RPT, SKIP and GLCH steps become REPEAT, SHUFFLE and GLITCH blocks");
        bool catchOff = false;
        for (auto& [k, x] : c3.params) if (k == "catch_up") catchOff = x < 0.5f;
        CHECK (catchOff, "a set from before CATCH UP keeps playing without it");

        // pad rows: SPINBACK on the 2nd 1/8 of bar 1, its row switched off
        Values pr { { "pattern", 0.0f } };
        pr[legacy::padRowId (0, 0)] = 2.0f;
        pr[legacy::padRowOnId (0)] = 0.0f;
        auto c4 = legacy::convert (pr);
        CHECK (c4.blocks.isOn (fxSpin, 4) && c4.blocks.blocksOf (fxSpin)[0] == std::make_pair (4, 4) && c4.blocks.isMuted (fxSpin),
               "a pad row step becomes a block, and a row that was off comes back muted");

        // converted blocks play
        auto p = cleanParams(); p.blocks = &c.blocks; p.bars = 1;
        Engine e; Seen s;
        run (e, p, 2.2, sine (220.0f), {}, &s);
        CHECK (onThrough (s, fxHalf, beat + kBlock, 2 * beat - kBlock) && onThrough (s, fxRev, 3 * beat + kBlock, 4 * beat - kBlock), "and the converted set plays them in the same places");
    }

    std::printf ("\nREC: the pads tell the plugin what to paint\n");
    {
        Engine e;
        auto p = cleanParams();
        p.recArmed = true; p.gridQ = 0.25;   // GRID 1/16
        std::vector<Engine::RecEvent> evs;
        std::array<Engine::RecEvent, 256> tmp;
        auto qAt = [] (int b) { return 2.0 + (double) (b * kBlock) / kSr * 2.0; };   // start mid-pattern, at beat 3
        run (e, p, 7.6, sine (220.0f), [&] (int b, EngineParams& q, Transport& t)
        {
            t.ppq = qAt (b);
            const double x = t.ppq;
            q.padPressed[fxRepeat] = (x >= 3.0 && x < 4.0) || (x >= 9.0 && x < 10.0);
            q.padPressed[fxGlitch] = x >= 15.0 && x < 16.5;
            for (int n; (n = e.readRecEvents (tmp.data(), (int) tmp.size())) > 0;) evs.insert (evs.end(), tmp.begin(), tmp.begin() + n);
        });
        for (int n; (n = e.readRecEvents (tmp.data(), (int) tmp.size())) > 0;) evs.insert (evs.end(), tmp.begin(), tmp.begin() + n);
        juce::String seq;
        for (auto& v : evs) seq << (v.type == Engine::recPass ? "P" : v.type == Engine::recDown ? "D" : v.type == Engine::recUp ? "U" : "E") << v.row << "@" << juce::String (v.cell, 1) << " ";
        CHECK (! evs.empty() && evs[0].type == Engine::recPass && evs[0].cell < 0.5f && evs[0].cells == 64,
               "REC waits for the top of the pattern: the first thing it sends is a new pass at cell 0 of 64 (%s)", seq.toRawUTF8());
        int downs = 0;
        const Engine::RecEvent* d1 = nullptr; const Engine::RecEvent* u1 = nullptr;
        for (auto& v : evs) if (v.row == fxRepeat) { if (v.type == Engine::recDown) { ++downs; if (! d1) d1 = &v; } if (v.type == Engine::recUp && ! u1) u1 = &v; }
        CHECK (downs == 1 && d1 != nullptr && u1 != nullptr && d1->cell >= 7.9f && d1->cell <= 10.1f && u1->cell >= 15.5f && u1->cell <= 18.5f,
               "a press before the top isn't recorded, a press on beat 2 lands on the next GRID line (where you hear it) and is sent as cells %.1f to %.1f",
               d1 ? d1->cell : -1.0f, u1 ? u1->cell : -1.0f);
        // GLITCH held across the end of the pass: cut at 64, a new pass, then on again from 0
        int at = -1;
        for (size_t k = 0; k + 3 < evs.size(); ++k)
            if (evs[k].type == Engine::recUp && evs[k].row == fxGlitch && evs[k + 1].type == Engine::recPass && evs[k + 2].type == Engine::recDown && evs[k + 2].row == fxGlitch) at = (int) k;
        CHECK (at >= 0 && std::abs (evs[(size_t) at].cell - 64.0f) < 0.01f && evs[(size_t) at + 2].cell < 0.5f,
               "a pad held over the end of the pattern is cut at the end of the pass and goes on in the next");
        bool upAfter = false;
        if (at >= 0) for (size_t k = (size_t) at + 3; k < evs.size(); ++k) if (evs[k].type == Engine::recUp && evs[k].row == fxGlitch) upAfter = evs[k].cell >= 3.5f && evs[k].cell <= 6.5f;
        CHECK (upAfter, "and lets go about where you let go (half a beat into the next pass)");
    }
    {
        // the host stopped: nothing is recorded, and stopping mid-pass closes the pass
        Engine e;
        auto p = cleanParams();
        p.recArmed = true; p.gridQ = 0.25;
        std::vector<Engine::RecEvent> evs;
        std::array<Engine::RecEvent, 256> tmp;
        run (e, p, 3.0, sine (220.0f), [&] (int b, EngineParams& q, Transport& t)
        {
            t.playing = b * kBlock < kSr;   // plays for a second, then stops
            q.padPressed[fxStop] = b * kBlock > kSr / 2;
            for (int n; (n = e.readRecEvents (tmp.data(), (int) tmp.size())) > 0;) evs.insert (evs.end(), tmp.begin(), tmp.begin() + n);
        });
        bool endAfterUp = false; int downs = 0;
        for (size_t k = 0; k < evs.size(); ++k)
        {
            if (evs[k].type == Engine::recDown) ++downs;
            if (evs[k].type == Engine::recEnd) endAfterUp = k > 0 && evs[k - 1].type == Engine::recUp && evs[k - 1].row == fxStop && k + 1 == evs.size();
        }
        CHECK (downs == 1 && endAfterUp && e.recStateNow.load() == 0,
               "stopping the song closes the held pad and the pass, and REC records nothing more while it's stopped");
    }
    {
        // while REC is on, a pad lands on the SEQUENCER's GRID, not on LANDS ON
        Engine e;
        auto p = cleanParams();
        p.quantise = 3;            // LANDS ON: the next bar
        p.recArmed = true; p.gridQ = 0.25;
        Seen s;
        const int pressAt = beat + beat / 3;
        run (e, p, 2.0, sine (220.0f), [&] (int b, EngineParams& q, Transport&) { q.padPressed[fxRev] = b * kBlock >= pressAt; }, &s);
        int firstOn = -1;
        for (size_t k = 0; k < s.pads.size(); ++k) if ((s.pads[k] >> fxRev) & 1) { firstOn = (int) k * kBlock; break; }
        CHECK (firstOn >= pressAt && firstOn <= pressAt + beat / 4 + kBlock, "a pad lands within a 1/16 of the press, not at the next bar (%d samples late)", firstOn - pressAt);
    }

    std::printf ("\nStress: random blocks, settings and pads\n");
    {
        std::mt19937 rng (12345);
        std::uniform_real_distribution<float> u (0.0f, 1.0f);
        auto ri = [&] (int n) { return (int) (u (rng) * n) % n; };
        Blocks b;
        auto p = EngineParams();
        p.blocks = &b;
        Engine e;
        auto out = run (e, p, 20.0, [&] (int i) { return 0.4f * (float) std::sin (i * 0.031) + 0.2f * (u (rng) - 0.5f); },
            [&] (int k, EngineParams& q, Transport& t)
            {
                if (k % 40 == 0)
                {
                    b.clear();
                    for (int n = 0; n < 12; ++n) b.addBlock (ri (kNumFx), ri (128), 1 + ri (16));
                    q.bars = 1 << ri (5); q.catchUp = u (rng) > 0.3f; q.quantise = ri (4);
                    q.stopLen = ri (5); q.stopCurve = u (rng); q.stopStart = ri (6); q.spinLen = ri (4); q.spinSpeed = 1.0f + 3.0f * u (rng);
                    q.halfSpeed = ri (4); q.halfKey = u (rng) > 0.5f; q.revSlice = ri (5); q.revPitch = 24.0f * u (rng) - 12.0f;
                    q.strAmount = ri (4); q.frzHold = ri (2); q.repSlice = ri (5); q.repRamp = 2.0f * u (rng) - 1.0f; q.shfSlice = ri (3);
                    q.shfSeed = ri (999); q.scrMove = ri (4); q.scrRate = ri (4); q.glMode = ri (4); q.glChaos = u (rng); q.glRange = 2.0f * u (rng);
                    q.glLo = 20.0f + 2000.0f * u (rng); q.glHi = 200.0f + 19000.0f * u (rng); q.crBits = 1.0f + 15.0f * u (rng);
                    q.sizeMs = 5.0f + 300.0f * u (rng); q.regrab = u (rng); q.echoOn = u (rng) > 0.5f; q.crushOn = u (rng) > 0.5f;
                    q.lowKeepHz = u (rng) > 0.5f ? 40.0f + 300.0f * u (rng) : 0.0f; q.mix = u (rng); q.sweep = u (rng);
                    applyMode (q, ri (kNumModes), { u (rng), u (rng), u (rng), u (rng) });
                }
                for (int f = 0; f < kNumFx; ++f) if (u (rng) < 0.02f) q.padPressed[(size_t) f] = ! q.padPressed[(size_t) f];
                if (k % 300 == 150) t.ppq += 3.7;   // the song jumps
            });
        float peak = 0.0f;
        CHECK (allFinite (out, peak), "20 seconds of random blocks, settings and pads: no broken samples");
        CHECK (peak < 4.0f, "and no runaway level (peak %.2f)", peak);
    }

    std::printf ("\nDrag-out hands your DAW the last whole pattern\n");
    {
        const int pattern = 2 * bar;   // the default pattern is 2 bars
        // a short 1 kHz hit on every beat, as long as the song plays (the very first one is lost while GLIS starts up)
        auto hits = [] (int i) { const int k = i % beat; return k < (int) (0.01 * kSr) ? 0.6f * (float) std::sin (2.0 * 3.141592653589793 * 1000.0 * k / kSr) : 0.0f; };
        auto follow = [] (int start, Transport& t) { t.ppq = (double) start / kSr * 2.0; };

        Engine e; Recorder rec;
        runRecorded (e, rec, 9.0, hits, follow);
        auto take = rec.grab();
        CHECK (take.wholePattern, "after two patterns and a bit, the drag is a whole pattern");
        CHECK (take.length() == pattern, "exactly 2 bars long at 120 BPM (%d samples, want %d)", take.length(), pattern);
        CHECK (take.bars == 2 && std::abs (take.bpm - 120.0) < 1.0e-6 && take.numerator == 4 && take.denominator == 4, "it knows its tempo, bars and time signature");
        CHECK (takeRms (take, 0, 200) > 0.1f, "it starts right on the first beat (the hit is at the very start, rms %.3f)", takeRms (take, 0, 200));
        CHECK (takeRms (take, (int) (0.05 * kSr), beat - 2000) < 0.01f, "and the quiet between beats is where it should be");
        CHECK (takeRms (take, beat, beat + 200) > 0.1f && takeRms (take, 7 * beat, 7 * beat + 200) > 0.1f, "every beat lands on the grid, the last one too");

        // stop the song: the drag still gives the last pattern that had sound, not the silence after
        Engine e2; Recorder rec2;
        runRecorded (e2, rec2, 16.0, [&] (int i) { return i < 2 * pattern ? hits (i) : 0.0f; },
                     [&] (int start, Transport& t) { t.playing = start < 2 * pattern; t.ppq = (double) start / kSr * 2.0; });
        auto after = rec2.grab();
        CHECK (after.wholePattern && after.length() == pattern && takeRms (after, 0, 200) > 0.1f, "after you stop, it's still the last pattern you heard (whole %d, %d samples, start rms %.3f)",
               (int) after.wholePattern, after.length(), takeRms (after, 0, 200));

        // with ECHO on, the tail after you stop doesn't win over the pattern you played
        Engine e7; Recorder rec7;
        auto echoOn = cleanParams(); echoOn.echoOn = true; echoOn.echoAmt = 0.8f;
        runRecorded (e7, rec7, 16.0, [&] (int i) { return i < 2 * pattern ? hits (i) : 0.0f; },
                     [&] (int start, Transport& t) { t.playing = start < 2 * pattern; t.ppq = (double) start / kSr * 2.0; }, echoOn);
        auto echoTake = rec7.grab();
        CHECK (echoTake.wholePattern && echoTake.length() == pattern && takeRms (echoTake, beat, beat + 200) > 0.1f && takeRms (echoTake, 7 * beat, 7 * beat + 200) > 0.1f,
               "with ECHO on, stopping still gives the pattern you played, not its tail");

        // a looped 2-bar region in the DAW keeps counting as whole patterns
        Engine e3; Recorder rec3;
        runRecorded (e3, rec3, 13.0, hits, [&] (int start, Transport& t) { t.ppq = std::fmod ((double) start / kSr * 2.0, 8.0); });
        auto looped = rec3.grab();
        CHECK (looped.wholePattern && looped.length() == pattern, "a 2-bar loop in your song still gives a whole pattern (%d samples)", looped.length());

        // half a pattern then stop: the pattern still finishes on the grid, so you get it whole with your sound at the start
        Engine e4; Recorder rec4;
        runRecorded (e4, rec4, 6.0, [&] (int i) { return i < pattern / 2 ? hits (i) : 0.0f; },
                     [&] (int start, Transport& t) { t.playing = start < pattern / 2; t.ppq = (double) start / kSr * 2.0; });
        auto part = rec4.grab();
        CHECK (part.wholePattern && part.length() == pattern && takeRms (part, beat, beat + 200) > 0.1f && takeRms (part, pattern / 2 + 4800, pattern) < 0.001f,
               "half a pattern then stop: a whole pattern on the grid, your sound first, then quiet (whole %d, %d, %.3f, %.5f)",
               (int) part.wholePattern, part.length(), takeRms (part, beat, beat + 200), takeRms (part, pattern / 2 + 4800, pattern));

        // started mid-pattern and stopped before it ended: the sound you played, not a whole pattern
        Engine e6; Recorder rec6;
        runRecorded (e6, rec6, 2.0, [&] (int i) { return i < 2 * beat ? hits (i) : 0.0f; },
                     [&] (int start, Transport& t) { t.playing = start < 2 * beat; t.ppq = 2.0 + (double) start / kSr * 2.0; });
        auto bit = rec6.grab();
        CHECK (! bit.wholePattern && ! bit.empty() && bit.length() <= 2 * beat + (int) (0.06 * kSr) && takeRms (bit, beat, beat + 200) > 0.1f,
               "a bit less than a pattern: just the sound you played (%d samples, whole %d, written %lld)", bit.length(), (int) bit.wholePattern, (long long) rec6.samplesWritten());

        // nothing played: nothing to drag
        Engine e5; Recorder rec5;
        runRecorded (e5, rec5, 3.0, [] (int) { return 0.0f; }, follow);
        CHECK (rec5.grab().empty(), "silence only: nothing to drag");

        // the WAV file
        auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("glis-bounce-test");
        dir.deleteRecursively(); dir.createDirectory();
        const auto name = bounceFileName ("Scratch Hands", take, juce::Time (2026, 11, 2, 14, 32, 5));
        CHECK (name == "GLIS Scratch Hands 120bpm 2 bars 143205.wav", "file name says preset, tempo and bars (%s)", name.toRawUTF8());
        auto file = dir.getChildFile (name);
        auto res = writeBounce (take, file);
        CHECK (res.wasOk(), "the WAV is written (%s)", res.getErrorMessage().toRawUTF8());
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::AudioFormatReader> rd (wav.createReaderFor (file.createInputStream().release(), true));
        CHECK (rd != nullptr && rd->numChannels == 2 && (int) rd->lengthInSamples == pattern && std::abs (rd->sampleRate - kSr) < 0.5 && rd->bitsPerSample == 24,
               "it reads back as 24-bit stereo, 2 bars long at the session rate");
        if (rd != nullptr)
        {
            CHECK (std::abs (rd->metadataValues.getValue (juce::WavAudioFormat::acidTempo, "0").getFloatValue() - 120.0f) < 0.01f
                   && rd->metadataValues.getValue (juce::WavAudioFormat::acidBeats, "0").getIntValue() == 8, "its loop info says 120 BPM, 8 beats");
            juce::AudioBuffer<float> back (2, pattern);
            rd->read (&back, 0, pattern, 0, true, true);
            float worst = 0.0f;
            for (int i = 0; i < pattern; ++i) worst = std::max (worst, std::abs (back.getSample (0, i) - take.left[(size_t) i]));
            CHECK (worst < 1.0e-5f, "and holds the same sound (largest difference %.7f)", worst);
        }
        rd.reset();
        CHECK (writeBounce ({}, dir.getChildFile ("empty.wav")).failed(), "an empty take makes no file");
        dir.deleteRecursively();
    }

    std::printf ("\n%d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
