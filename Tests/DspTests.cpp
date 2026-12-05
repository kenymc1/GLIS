// GLIS - sound engine tests. Run: ./GlisDspTests  (exit code 0 = all passed)
#include "dsp/Engine.h"
#include "dsp/Recorder.h"
#include "dsp/Bounce.h"
#include "dsp/Modes.h"
#include "Shapes.h"
#include <set>
#include <cstring>
#include <cstdio>
#include <functional>
#include <random>

using namespace glis;

static int failures = 0, checks = 0;
#define CHECK(cond, ...) do { ++checks; if (! (cond)) { ++failures; std::printf ("  FAIL: " __VA_ARGS__); std::printf ("   [line %d]\n", __LINE__); } else { std::printf ("  ok: " __VA_ARGS__); std::printf ("\n"); } } while (0)

constexpr double kSr = 48000.0;
constexpr int kBlock = 512;

static EngineParams cleanParams()
{
    EngineParams p;
    p.tapeOn = false; p.filterOn = false; p.crushOn = false; p.echoOn = false;
    return p;
}

/** Runs `seconds` of a signal through a fresh engine at 120 bpm with the host playing from bar 1.
    before(block, p, t, moves) may change things before each block. Returns the output (stereo). */
static juce::AudioBuffer<float> run (Engine& e, EngineParams p, double seconds, std::function<float (int)> signal,
                                     std::function<void (int, EngineParams&, Transport&, MoveEvents&)> before = {})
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
        MoveEvents mv;
        t.ppq = (double) start / kSr * 2.0;   // 120 bpm: 2 quarter notes a second
        if (before) before (b, p, t, mv);
        e.process (view, p, t, mv);
        for (int c = 0; c < 2; ++c) out.copyFrom (c, start, view, c, 0, len);
    }
    return out;
}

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
        e.process (view, p, t, {});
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

int main()
{
    const int beat = (int) (kSr * 0.5);   // 120 bpm
    const int bar = beat * 4;

    std::printf ("Normal speed passes your track through\n");
    {
        Engine e;
        auto in = sine (440.0f);
        auto out = run (e, cleanParams(), 2.0, in);
        double err = 0.0, ref = 0.0;
        for (int i = beat; i < 3 * beat; ++i)
        {
            const float x = in (i - Engine::kLatency);
            err += std::pow (out.getSample (0, i) - x, 2.0); ref += x * x;
        }
        const float snr = (float) (10.0 * std::log10 (ref / std::max (1.0e-20, err)));
        CHECK (snr > 40.0f, "lane at 1x is clean (%.1f dB signal to error)", snr);
    }

    std::printf ("Half speed falls behind, and the pattern snaps it back\n");
    {
        Engine e;
        auto p = cleanParams();
        p.pattern = 0;   // 1 bar
        p.lane.fill (speedToLane (0.5f));
        double lagHalfBar = 0.0, lagAfterWrap = 0.0;
        run (e, p, 2.5, sine (220.0f), [&] (int b, EngineParams&, Transport&, MoveEvents&)
        {
            const int sampleAt = b * kBlock;
            if (sampleAt / kBlock == (bar / 2) / kBlock) lagHalfBar = e.currentLag();
            if (sampleAt / kBlock == (bar + beat / 4) / kBlock) lagAfterWrap = e.currentLag();
        });
        CHECK (std::abs (lagHalfBar - bar / 4.0) < 0.02 * bar, "half a bar at 0.5x is a quarter bar behind (%.0f of %.0f samples)", lagHalfBar, bar / 4.0);
        CHECK (lagAfterWrap < 0.1 * bar, "a new pattern starts close to now again (%.0f samples behind)", lagAfterWrap);
    }

    std::printf ("TAPE bends pitch, KEEP KEY keeps it\n");
    {
        auto p = cleanParams();
        p.lane.fill (speedToLane (0.5f));
        Engine e1, e2;
        auto tape = run (e1, p, 1.0, sine (440.0f));
        p.keepKey = true;
        auto keep = run (e2, p, 1.0, sine (440.0f));
        const float ft = pitchOf (tape, beat / 2, beat), fk = pitchOf (keep, beat / 2, beat);
        CHECK (std::abs (ft - 220.0f) < 12.0f, "TAPE at half speed plays an octave down (%.1f Hz)", ft);
        CHECK (std::abs (fk - 440.0f) < 15.0f, "KEEP KEY at half speed stays at 440 Hz (%.1f Hz)", fk);
        p.lane.fill (kLaneNormal); p.pitchSt = 12.0f;
        Engine e3;
        auto up = run (e3, p, 1.0, sine (440.0f));
        const float fu = pitchOf (up, beat / 2, beat);
        CHECK (std::abs (fu - 880.0f) < 25.0f, "PITCH +12 plays an octave up (%.1f Hz)", fu);
    }

    std::printf ("Chop steps\n");
    {
        auto p = cleanParams();
        p.chop[4] = chopGate;   // 2-bar pattern: step 4 is beat 2 (a 1/16 step is an eighth of a beat... 1/16 note = quarter beat)
        Engine e;
        auto out = run (e, p, 2.0, sine (300.0f));
        const int stepLen = beat / 4;
        const float gated = rms (out, 4 * stepLen + stepLen / 4, 5 * stepLen - stepLen / 8);
        const float open = rms (out, 2 * stepLen, 3 * stepLen);
        CHECK (gated < 0.02f * open, "GATE cuts its step (%.4f against %.4f)", gated, open);

        auto p2 = cleanParams();
        p2.chop[6] = chopRepeat;
        Engine e2;
        double lagIn = -1.0;
        run (e2, p2, 1.0, sine (300.0f), [&] (int b, EngineParams&, Transport&, MoveEvents&)
        {
            if (b * kBlock > 6 * stepLen + 600 && lagIn < 0.0) lagIn = e2.currentLag();
        });
        CHECK (std::abs (lagIn - stepLen) < 2.0, "RPT jumps back one step (%.0f samples, a step is %d)", lagIn, stepLen);

        auto p3 = cleanParams();
        p3.chop[2] = chopSkip;
        Engine e3;
        float sp = 0.0f;
        run (e3, p3, 0.5, sine (300.0f), [&] (int b, EngineParams&, Transport&, MoveEvents&)
        {
            if (b * kBlock > 2 * stepLen + 1000 && b * kBlock < 3 * stepLen - 600) sp = e3.speedNow.load();
        });
        CHECK (std::abs (sp - 2.0f) < 0.05f, "SKIP races through its step at 2x (%.2fx)", sp);
    }

    std::printf ("Moves\n");
    {
        auto p = cleanParams();
        p.quantise = 0;
        Engine e;
        float during = 0.0f, after = 0.0f;
        double lagAfter = -1.0;
        run (e, p, 2.0, sine (300.0f), [&] (int b, EngineParams&, Transport&, MoveEvents& mv)
        {
            const int at = b * kBlock;
            if (at == 20 * kBlock) mv.add (0, 4, true);    // REVERSE on
            if (at == 60 * kBlock) during = e.speedNow.load();
            if (at == 80 * kBlock) mv.add (0, 4, false);
            if (at == 82 * kBlock) { after = e.speedNow.load(); lagAfter = e.currentLag(); }
        });
        CHECK (std::abs (during + 1.0f) < 0.02f, "REVERSE plays backwards while held (%.2fx)", during);
        CHECK (std::abs (after - 1.0f) < 0.05f && lagAfter < 2.0, "letting go snaps back to the lane (%.2fx, %.0f samples behind)", after, lagAfter);

        auto pq = cleanParams();
        pq.quantise = 3;   // 1/4
        Engine e2;
        int waitingAt = 0, activeAt = 0;
        run (e2, pq, 1.0, sine (300.0f), [&] (int b, EngineParams&, Transport&, MoveEvents& mv)
        {
            const int at = b * kBlock;
            if (at == 10 * kBlock) mv.add (0, 2, true);   // HALF, a little after the first beat started
            if (at == 12 * kBlock) waitingAt = e2.movesWaiting.load() & 4;
            if (at == 50 * kBlock) activeAt = e2.movesActive.load() & 4;
        });
        CHECK (waitingAt != 0 && activeAt != 0, "QUANTISE holds a pad until the next beat, then plays it");

        auto pb = cleanParams();
        pb.quantise = 0;
        Engine e3;
        float braked = 1.0f;
        auto out = run (e3, pb, 2.0, sine (300.0f), [&] (int b, EngineParams& pp, Transport&, MoveEvents&)
        {
            pp.movePressed[1] = b >= 10;   // BRAKE from the screen
            if (b * kBlock == 10 * kBlock + 2 * ((beat / kBlock) * kBlock)) braked = e3.speedNow.load();
        });
        const float tail = rms (out, 10 * kBlock + beat + beat / 2, 10 * kBlock + 2 * beat);
        CHECK (std::abs (braked) < 0.02f && tail < 0.01f, "BRAKE stops over a beat and goes quiet (%.3fx, rms %.4f)", braked, tail);

        auto pl = cleanParams();
        pl.latch = true; pl.quantise = 0;
        Engine e4;
        int latchedOn = 0, latchedOff = 1;
        run (e4, pl, 1.0, sine (300.0f), [&] (int b, EngineParams&, Transport&, MoveEvents& mv)
        {
            if (b == 5) { mv.add (0, 3, true); mv.add (100, 3, false); }
            if (b == 20) latchedOn = e4.movesActive.load() & 8;
            if (b == 30) { mv.add (0, 3, true); mv.add (100, 3, false); }
            if (b == 40) latchedOff = e4.movesActive.load() & 8;
        });
        CHECK (latchedOn != 0 && latchedOff == 0, "LATCH: one press on, the next press off");
    }

    std::printf ("Master\n");
    {
        auto p = cleanParams();
        p.lane.fill (speedToLane (0.0f));   // stopped: the warped sound goes quiet
        p.lowKeepHz = 200.0f;
        Engine e1, e2;
        auto low = run (e1, p, 1.0, sine (50.0f));
        auto high = run (e2, p, 1.0, sine (3000.0f));
        const float rl = rms (low, beat, 2 * beat), rh = rms (high, beat, 2 * beat);
        CHECK (rl > 0.25f && rh < 0.02f, "LOW KEEP keeps the bass dry under a stop (50 Hz %.3f, 3 kHz %.4f)", rl, rh);

        auto pm = cleanParams();
        pm.mix = 0.0f;
        Engine e3;
        auto in = sine (440.0f);
        auto dry = run (e3, pm, 0.5, in);
        float maxErr = 0.0f;
        for (int i = 2000; i < 20000; ++i) maxErr = std::max (maxErr, std::abs (dry.getSample (0, i) - in (i - Engine::kLatency)));
        CHECK (maxErr < 1.0e-4f, "MIX 0%% is the dry track, lined up (max error %.6f)", maxErr);
    }

    std::printf ("Everything at once stays safe\n");
    {
        std::mt19937 rng (3);
        std::uniform_real_distribution<float> u (0.0f, 1.0f);
        auto p = cleanParams();
        Engine e;
        bool finite = true;
        float peak = 0.0f;
        auto noise = [&rng] (int) { static std::uniform_real_distribution<float> d (-0.5f, 0.5f); return d (rng); };
        auto out = run (e, p, 20.0, noise, [&] (int b, EngineParams& pp, Transport&, MoveEvents& mv)
        {
            if (b % 40 == 0)
            {
                for (auto& l : pp.lane) l = u (rng);
                for (auto& c : pp.chop) c = (int) (u (rng) * 5.0f) % 5;
                pp.speedDepth = 2.0f * u (rng); pp.sizeMs = 10.0f + 490.0f * u (rng); pp.smooth = u (rng); pp.scatter = u (rng);
                pp.pitchSt = -24.0f + 48.0f * u (rng); pp.regrab = u (rng); pp.width = 2.0f * u (rng); pp.keepKey = u (rng) < 0.5f;
                pp.tapeOn = u (rng) < 0.5f; pp.crushOn = u (rng) < 0.5f; pp.filterOn = u (rng) < 0.5f; pp.echoOn = u (rng) < 0.5f;
                pp.echoAmt = u (rng); pp.crushAmt = u (rng); pp.tapeAmt = u (rng); pp.filterAmt = u (rng);
                pp.pattern = (int) (u (rng) * 3.0f) % 3; pp.glide = u (rng) < 0.5f; pp.quantise = (int) (u (rng) * 4.0f) % 4;
                pp.lowKeepHz = u (rng) < 0.5f ? 0.0f : 400.0f * u (rng); pp.tone = -12.0f + 24.0f * u (rng);
            }
            if (b % 13 == 0) mv.add ((int) (u (rng) * 500.0f), (int) (u (rng) * 6.0f) % 6, u (rng) < 0.6f);
        });
        for (int i = 0; i < out.getNumSamples(); ++i)
            for (int c = 0; c < 2; ++c)
            {
                const float v = out.getSample (c, i);
                finite = finite && std::isfinite (v);
                peak = std::max (peak, std::abs (v));
            }
        CHECK (finite, "20 seconds of random settings, pads and keys: no broken samples");
        CHECK (peak < 4.0f, "and no runaway level (peak %.2f)", peak);
    }


    std::printf ("\nDrag-out hands your DAW the last whole pattern\n");
    {
        const int pattern = 2 * bar;   // the default pattern is 2 bars
        // a short 1 kHz hit on every beat, as long as the song plays (the very first one is lost while GLIS starts up)
        auto hits = [beat] (int i) { const int k = i % beat; return k < (int) (0.01 * kSr) ? 0.6f * (float) std::sin (2.0 * 3.141592653589793 * 1000.0 * k / kSr) : 0.0f; };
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
        CHECK (rd != nullptr && rd->numChannels == 2 && (int) rd->lengthInSamples == pattern && rd->sampleRate == kSr && rd->bitsPerSample == 24,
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

    // ------------------------------------------------------------------ 0.3: staying in time with the song
    std::printf ("CATCH UP: back in time with the song after a slow-down\n");
    {
        // the first beat at half speed, then normal speed: by the time it is back to 1x, GLIS is half a beat late
        auto p = cleanParams();
        p.pattern = 1; p.glide = false;
        for (int i = 0; i < 4; ++i) p.lane[(size_t) i] = speedToLane (0.5f);
        double lateOff = -1.0, lateOn = -1.0, lateOnBar2 = -1.0;
        Engine e1, e2;
        run (e1, p, 3.0, sine (220.0f), [&] (int b, EngineParams&, Transport&, MoveEvents&)
        {
            if (b == (2 * beat) / kBlock) lateOff = e1.currentLag();
        });
        p.catchUp = true;
        run (e2, p, 3.0, sine (220.0f), [&] (int b, EngineParams&, Transport&, MoveEvents&)
        {
            if (b == (2 * beat) / kBlock) lateOn = e2.currentLag();
            if (b == (bar + beat / 2) / kBlock) lateOnBar2 = e2.currentLag();
        });
        CHECK (std::abs (lateOff - beat / 2.0) < 0.03 * beat, "0.2 behaviour, CATCH UP off: still half a beat late on beat 3 (%.0f samples)", lateOff);
        CHECK (lateOn >= 0.0 && lateOn < 2.0, "CATCH UP on: right on the beat again by beat 3 (%.1f samples late)", lateOn);
        CHECK (lateOnBar2 >= 0.0 && lateOnBar2 < 2.0, "and still on the beat in bar 2 (%.1f samples late)", lateOnBar2);
    }

    std::printf ("CATCH UP: a repeat doesn't push the rest of the pattern late\n");
    {
        const int stepLen = beat / 4;   // AUTO, 2 bars: a step is a 1/16
        auto p = cleanParams();
        p.chop[6] = chopRepeat;
        double lateOff = -1.0, lateOn = -1.0, inRepeat = -1.0;
        Engine e1, e2;
        run (e1, p, 2.0, sine (300.0f), [&] (int b, EngineParams&, Transport&, MoveEvents&)
        {
            if (b * kBlock > 9 * stepLen + 600 && lateOff < 0.0) lateOff = e1.currentLag();
        });
        p.catchUp = true;
        run (e2, p, 2.0, sine (300.0f), [&] (int b, EngineParams&, Transport&, MoveEvents&)
        {
            if (b * kBlock > 6 * stepLen + 600 && inRepeat < 0.0) inRepeat = e2.currentLag();
            if (b * kBlock > 9 * stepLen + 600 && lateOn < 0.0) lateOn = e2.currentLag();
        });
        CHECK (std::abs (lateOff - stepLen) < 2.0, "0.2 behaviour: after one RPT step the rest of the pattern is a step late (%.0f samples)", lateOff);
        CHECK (std::abs (inRepeat - stepLen) < 2.0, "CATCH UP on: the repeat still plays (%.0f samples back)", inRepeat);
        CHECK (lateOn >= 0.0 && lateOn < 2.0, "CATCH UP on: the next steps are back on time (%.1f samples late)", lateOn);
    }

    std::printf ("Song bars line up after a time signature change\n");
    {
        // three bars of 3/4 earlier in the song, so 4/4 bars now start at 9, 13, 17... quarter notes
        auto p = cleanParams();
        p.pattern = 0;   // 1 bar
        float phaseHostBars = -1.0f, phaseCounted = -1.0f, midHostBars = -1.0f;
        auto at = [&] (bool tellBars)
        {
            return [&, tellBars] (int, EngineParams&, Transport& t, MoveEvents&)
            {
                t.ppq += 9.0;
                t.hasBarStart = tellBars;
                t.barStartPpq = 9.0 + 4.0 * std::floor ((t.ppq - 9.0) / 4.0);
            };
        };
        Engine e1, e2;
        int blk = 0;
        run (e1, p, 2.5, sine (220.0f), [&] (int b, EngineParams& pp, Transport& t, MoveEvents& mv)
        {
            at (true) (b, pp, t, mv);
            if (b == 2) phaseHostBars = e1.phaseNow.load();
            if (b == (beat * 2) / kBlock + 1) midHostBars = e1.phaseNow.load();
            blk = b;
        });
        run (e2, p, 1.0, sine (220.0f), [&] (int b, EngineParams& pp, Transport& t, MoveEvents& mv)
        {
            at (false) (b, pp, t, mv);
            if (b == 2) phaseCounted = e2.phaseNow.load();
        });
        CHECK (phaseHostBars < 0.02f, "with the DAW's bar starts, the pattern starts on the song's bar (%.3f through)", phaseHostBars);
        CHECK (std::abs (midHostBars - 0.5f) < 0.03f, "and is half way through on beat 3 (%.3f)", midHostBars);
        CHECK (std::abs (phaseCounted - 0.25f) < 0.02f, "counting bars from the start of the song alone would put it a beat off (%.3f through)", phaseCounted);
        (void) blk;
    }

    std::printf ("GRID: chop steps as 1/4, 1/8 and 1/16 notes\n");
    {
        CHECK (gridStepCount (0, 8.0) == 32 && gridStepCount (0, 3.0) == 32, "AUTO keeps 32 steps across any pattern");
        CHECK (gridStepCount (1, 4.0) == 4 && gridStepCount (2, 4.0) == 8 && gridStepCount (3, 4.0) == 16, "a 4/4 bar has 4 quarters, 8 eighths, 16 sixteenths");
        CHECK (gridStepCount (2, 3.0) == 6 && gridStepCount (3, 3.0) == 12, "a 6/8 bar has 6 eighths, 12 sixteenths");
        CHECK (gridStepCount (3, 3.5) == 14 && gridStepCount (1, 3.5) == 4, "a 7/8 bar: 14 sixteenths, and quarters round up to 4");
        CHECK (gridStepCount (3, 16.0) == 64, "4 bars of 1/16 is 64 steps, so the 32 steps play twice");

        // 6/8, 1 bar, 1/8 grid: step 2 is exactly the second eighth note
        const int eighth = beat / 2;
        auto p = cleanParams();
        p.pattern = 0; p.grid = 2;
        p.chop[1] = chopGate;
        Engine e;
        int steps = 0;
        auto out = run (e, p, 2.0, sine (300.0f), [&] (int, EngineParams&, Transport& t, MoveEvents&)
        {
            t.numerator = 6; t.denominator = 8;
            steps = e.stepCount.load();
        });
        const int L = Engine::kLatency;
        const float gated = rms (out, L + eighth + eighth / 4, L + 2 * eighth - eighth / 8);
        const float before = rms (out, L + eighth / 4, L + eighth - eighth / 8);
        const float after = rms (out, L + 2 * eighth + eighth / 4, L + 3 * eighth);
        CHECK (steps == 6, "6/8 at 1/8: 6 steps in the bar (%d)", steps);
        CHECK (gated < 0.02f * before && after > 0.5f * before, "GATE on step 2 cuts exactly the second eighth note (%.4f, around it %.3f and %.3f)", gated, before, after);
        // and the bar after: 6/8 bars are 3 quarter notes, so step 2 comes back 3 quarters later
        const int barLen = 6 * eighth;
        const float gated2 = rms (out, L + barLen + eighth + eighth / 4, L + barLen + 2 * eighth - eighth / 8);
        CHECK (gated2 < 0.02f * before, "and again in the next 6/8 bar (%.4f)", gated2);

        // 4 bars at 1/16: step 1 plays at bar 1 and again at bar 3
        auto p4 = cleanParams();
        p4.pattern = 2; p4.grid = 3;
        p4.chop[0] = chopGate;
        Engine e4;
        auto out4 = run (e4, p4, 5.0, sine (300.0f));
        const int six = beat / 4;
        const float g1 = rms (out4, L + six / 4, L + six - six / 8);
        const float g3 = rms (out4, L + 2 * bar + six / 4, L + 2 * bar + six - six / 8);
        const float open = rms (out4, L + 2 * bar + 2 * six, L + 2 * bar + 3 * six);
        CHECK (g1 < 0.02f * open && g3 < 0.02f * open, "4 bars at 1/16: step 1 cuts bar 1 and bar 3 (%.4f, %.4f against %.3f)", g1, g3, open);
    }

    std::printf ("MOVES: a quick tap still plays\n");
    {
        auto p = cleanParams();
        p.quantise = 3;   // 1/4
        Engine e;
        float speedAfterLine = 0.0f;
        bool everOn = false;
        run (e, p, 2.0, sine (300.0f), [&] (int b, EngineParams&, Transport&, MoveEvents& mv)
        {
            const int at = b * kBlock;
            if (b == (beat / 3) / kBlock) mv.add (0, 4, true);          // REVERSE pressed a third of the way into beat 1
            if (b == (beat / 3) / kBlock + 2) mv.add (0, 4, false);     // and let go 20 ms later, before beat 2
            if (at > beat + 2000 && at < beat + 3000) speedAfterLine = e.speedNow.load();
            if ((e.movesActive.load() >> 4) & 1) everOn = true;
        });
        CHECK (everOn && speedAfterLine < -0.9f, "a tap let go before the QUANTISE line plays on the line (%.2fx just after beat 2)", speedAfterLine);

        // on 1/16, pressed and let go inside one block
        auto p2 = cleanParams();
        p2.quantise = 1;
        Engine e2;
        int activeBlocks = 0;
        run (e2, p2, 2.0, sine (300.0f), [&] (int b, EngineParams&, Transport&, MoveEvents& mv)
        {
            if (b == 40) { mv.add (0, 4, true); mv.add (200, 4, false); }
            if ((e2.movesActive.load() >> 4) & 1) ++activeBlocks;
        });
        const int expect = (beat / 4) / kBlock;
        CHECK (activeBlocks >= expect - 1 && activeBlocks <= expect + 2, "a tap inside one block plays a whole 1/16 (%d blocks, a 1/16 is about %d)", activeBlocks, expect);
    }

    std::printf ("NODES (0.4)\n");
    {
        // a set from before 0.4 turned into nodes plays exactly the same, on GLIDE and on STEP
        std::mt19937 rng (7);
        std::uniform_real_distribution<float> h (0.0f, 1.0f);
        float worstGlide = 0.0f, worstStep = 0.0f;
        int most = 0;
        for (int trial = 0; trial < 50; ++trial)
        {
            std::array<float, kNumPoints> pts {};
            for (auto& x : pts) x = (trial % 3 == 0) ? std::round (h (rng) * 4.0f) / 4.0f : h (rng);
            for (bool glide : { true, false })
            {
                const auto L = nodesFromPoints (pts, glide, 0.0f);
                most = std::max (most, L.n);
                for (int k = 0; k < 2000; ++k)
                {
                    const double ph = (k + 0.37) / 2000.0;
                    const float d = std::abs (nodeSpeedAt (L, glide, ph) - laneSpeedAt (pts, glide, ph));
                    (glide ? worstGlide : worstStep) = std::max (glide ? worstGlide : worstStep, d);
                }
            }
        }
        CHECK (worstGlide < 1.0e-4f && worstStep < 1.0e-6f, "old 32-point lanes become nodes that play exactly the same (glide %.6f, step %.7f)", worstGlide, worstStep);
        CHECK (most <= kNumPoints, "never more nodes than points (%d)", most);

        // a flat lane is one node
        std::array<float, kNumPoints> flatPts {}; flatPts.fill (kLaneNormal);
        CHECK (nodesFromPoints (flatPts, true, 0.0f).n == 1, "a flat lane is a single node");

        // two nodes: 1x at the start, STOP half way. The second runs back into the first across the loop.
        LaneNodes L;
        L.add (0.0f, speedToLane (1.0f)); L.add (0.5f, speedToLane (0.0f));
        CHECK (std::abs (nodeSpeedAt (L, true, 0.25) - 0.5f) < 1.0e-4f && std::abs (nodeSpeedAt (L, true, 0.75) - 0.5f) < 1.0e-4f,
               "a straight line slides evenly, and the last node slides back into the first (%.3f, %.3f)", nodeSpeedAt (L, true, 0.25), nodeSpeedAt (L, true, 0.75));
        CHECK (std::abs (nodeSpeedAt (L, false, 0.25) - 1.0f) < 1.0e-6f && std::abs (nodeSpeedAt (L, false, 0.75)) < 1.0e-6f, "on STEP each node holds until the next");
        L.b[0] = 1.0f;
        const float bentUp = nodeSpeedAt (L, true, 0.25);
        L.b[0] = -1.0f;
        const float bentDown = nodeSpeedAt (L, true, 0.25);
        CHECK (bentUp > 0.9f && bentDown < 0.1f, "BEND bends the slide: gentle start one way (%.3f), fast start the other (%.3f)", bentUp, bentDown);

        // a single node anywhere plays its speed the whole way round
        LaneNodes one; one.add (0.6f, speedToLane (-1.0f));
        CHECK (std::abs (nodeSpeedAt (one, true, 0.1) + 1.0f) < 1.0e-6f && std::abs (nodeSpeedAt (one, false, 0.9) + 1.0f) < 1.0e-6f, "one node plays its speed all the way round");

        // FLIP plays the lane back to front
        float worstFlip = 0.0f;
        for (int trial = 0; trial < 30; ++trial)
        {
            LaneNodes r;
            const int n = 2 + (int) (rng() % 10u);
            for (int i = 0; i < n; ++i) r.add (h (rng), h (rng), h (rng) * 2.0f - 1.0f);
            r.tidy();
            for (bool glide : { true, false })
            {
                const auto f = flipNodes (r, glide);
                for (int k = 1; k < 500; ++k)
                {
                    const double ph = (k + 0.5) / 501.0;
                    bool nearNode = false;
                    for (int i = 0; i < r.n; ++i) nearNode |= std::abs (ph - (double) r.t[(size_t) i]) < 2.0e-3;
                    if (! glide && nearNode) continue;   // a step lands on the other side of the line
                    worstFlip = std::max (worstFlip, std::abs (nodeSpeedAt (f, glide, 1.0 - ph) - nodeSpeedAt (r, glide, ph)));
                }
            }
        }
        CHECK (worstFlip < 2.0e-3f, "FLIP plays the lane back to front, bends and all (off by %.5f at most)", worstFlip);

        // every shape becomes a handful of nodes that stays close to the curve
        float worstShape = 0.0f; int shapeNodes = 0;
        for (const auto& sh : shapes())
        {
            const auto speeds = sh.make();
            const auto S = nodesFromSpeeds (speeds, true, 0.03f);
            shapeNodes = std::max (shapeNodes, S.n);
            for (int i = 0; i < kNumPoints; ++i)
                worstShape = std::max (worstShape, std::abs (nodeSpeedAt (S, true, (double) i / kNumPoints) - std::clamp (speeds[(size_t) i], -1.0f, 2.0f)));
        }
        CHECK (worstShape < 0.031f, "the SHAPES turn into nodes that keep their curve (off by %.3f at most, %d nodes at most)", worstShape, shapeNodes);

        // tidy keeps nodes in order and never two on one spot
        LaneNodes messy;
        messy.add (0.7f, 0.5f); messy.add (0.2f, 0.9f); messy.add (0.2f, 0.1f); messy.add (1.3f, 0.4f); messy.add (std::nanf (""), 2.0f);
        messy.tidy();
        bool ordered = true;
        for (int i = 1; i < messy.n; ++i) ordered &= messy.t[(size_t) i] > messy.t[(size_t) i - 1];
        CHECK (ordered && messy.n == 4, "nodes are kept in order inside the pattern, none doubled up (%d)", messy.n);

        // the engine plays the nodes
        auto p = cleanParams();
        p.nodes.clear(); p.nodes.add (0.0f, speedToLane (0.5f));
        Engine e;
        float heard = 0.0f;
        run (e, p, 1.0, sine (300.0f), [&] (int b, EngineParams&, Transport&, MoveEvents&) { if (b == 40) heard = e.speedNow.load(); });
        CHECK (std::abs (heard - 0.5f) < 0.02f, "a lane with one ½ node plays at half speed (%.3fx)", heard);
    }

    std::printf ("MODES\n");
    {
        EngineParams a = cleanParams(), b = cleanParams();
        applyMode (b, 0, { 0.9f, 0.1f, 0.3f, 0.7f });
        CHECK (std::memcmp (&a.speedDepth, &b.speedDepth, sizeof (float)) == 0 && a.sizeMs == b.sizeMs && a.tapeOn == b.tapeOn && a.jetAmt == b.jetAmt
               && a.tone == b.tone && a.pitchSt == b.pitchSt && a.crushOn == b.crushOn, "OFF leaves your settings exactly as they are");

        auto lanes = cleanParams();
        lanes.lane = {};
        for (int i = 0; i < kNumPoints; ++i) lanes.lane[(size_t) i] = speedToLane (i < 8 ? 1.0f : (i < 16 ? 0.5f : (i < 24 ? -1.0f : 1.5f)));
        lanes.chop[3] = chopRepeat; lanes.chop[12] = chopGlitch; lanes.chop[20] = chopSkip;
        Engine eo;
        auto offOut = run (eo, lanes, 3.0, sine (220.0f));
        bool allSafe = true;
        float worst = 0.0f;
        int bad = -1;
        for (int m = 1; m < kNumModes; ++m)
            for (float mac : { 0.0f, 0.5f, 1.0f })
            {
                auto p = lanes;
                applyMode (p, m, { mac, mac, mac, mac });
                Engine e;
                auto out = run (e, p, 3.0, sine (220.0f));
                float peak = 0.0f;
                bool finite = true;
                for (int c = 0; c < 2; ++c)
                    for (int i = 0; i < out.getNumSamples(); ++i)
                    {
                        const float x = out.getSample (c, i);
                        if (! std::isfinite (x)) finite = false;
                        peak = std::max (peak, std::abs (x));
                    }
                if (! finite || peak > 2.0f) { allSafe = false; bad = m; }
                worst = std::max (worst, peak);
            }
        CHECK (allSafe, "all 7 modes, macros at 0, middle and full, over a lane with chops: no blow-ups (loudest %.2f, bad mode %d)", worst, bad);

        auto jp = lanes;
        applyMode (jp, 6, { 0.8f, 0.8f, 0.5f, 0.5f });
        Engine ej;
        auto jet = run (ej, jp, 3.0, sine (220.0f));
        double diff = 0.0;
        for (int i = beat; i < 5 * beat; ++i) diff += std::pow (jet.getSample (0, i) - offOut.getSample (0, i), 2.0);
        const float d = (float) std::sqrt (diff / (4 * beat));
        CHECK (d > 0.02f, "JET changes the sound (rms difference %.3f)", d);

        auto gp = cleanParams();
        applyMode (gp, 7, { 1.0f, 0.5f, 0.5f, 0.5f });
        CHECK (gp.keepKey && std::abs (gp.pitchSt - 12.0f) < 0.01f, "GHOST's SHIFT all the way up is an octave, in key (%.0f st)", gp.pitchSt);
    }

    std::printf ("SHAPES\n");
    {
        const auto& list = shapes();
        std::set<std::string> names;
        bool inRange = true, playable = true;
        for (const auto& sh : list)
        {
            names.insert (sh.name);
            const auto sp = sh.make();
            for (float v : sp) if (! std::isfinite (v) || v < -2.0f || v > 2.0f) inRange = false;
            auto p = cleanParams();
            for (int i = 0; i < kNumPoints; ++i) p.lane[(size_t) i] = speedToLane (sp[(size_t) i]);
            Engine e;
            auto out = run (e, p, 1.2, sine (220.0f));
            for (int i = 0; i < out.getNumSamples(); ++i) if (! std::isfinite (out.getSample (0, i)) || std::abs (out.getSample (0, i)) > 2.0f) playable = false;
        }
        CHECK (list.size() == 24 && names.size() == list.size(), "24 shapes, each with its own name (%d, %d names)", (int) list.size(), (int) names.size());
        CHECK (inRange, "every shape stays between reverse 2x and forward 2x");
        CHECK (playable, "every shape plays cleanly");
    }

    std::printf ("0.5: lanes, LENGTH, pad rows, HOLD, glitch, 64 steps\n");
    {
        // each effect lane all the way up, over the whole pattern
        auto fullLane = [] (int k)
        {
            auto p = cleanParams();
            p.fx[(size_t) k].add (0.0f, 1.0f);
            p.fx[(size_t) k].add (1.0f, 1.0f);
            return p;
        };
        const float want[] = { 2.0f, 0.25f, 0.0f, -1.0f };
        const char* names[] = { "FAST", "SLOW", "STOP", "REVERSE" };
        for (int k = 0; k < 4; ++k)
        {
            const auto p = fullLane (k);
            CHECK (std::abs (laneSpeedAt (p, 0.3) - want[k]) < 1.0e-4f, "%s all the way up plays at %.2fx (%.2fx)", names[k], want[k], laneSpeedAt (p, 0.3));
        }
        {
            auto p = cleanParams();
            CHECK (std::abs (laneSpeedAt (p, 0.3) - 1.0f) < 1.0e-6f, "with no FAST, SLOW, STOP or REVERSE nodes the speed is the ALL lane's (%.3fx)", laneSpeedAt (p, 0.3));
            p.fx[1].add (0.0f, 1.0f); p.fx[1].add (1.0f, 1.0f);
            p.nodes.add (0.0f, speedToLane (0.5f)); p.nodes.add (1.0f, speedToLane (0.5f));
            CHECK (std::abs (laneSpeedAt (p, 0.5) - 0.125f) < 1.0e-4f, "the lanes play on top of each other: ALL at 0.5x with SLOW all the way is 0.125x (%.3fx)", laneSpeedAt (p, 0.5));
        }
        {
            // STOP on the second half of the pattern: where you are 1.5 bars in depends on the LENGTH
            auto p = cleanParams();
            p.fx[2].add (0.0f, 0.0f); p.fx[2].add (0.49f, 0.0f); p.fx[2].add (0.5f, 1.0f); p.fx[2].add (1.0f, 1.0f);
            float sp[5] {};
            const int lens[] = { 1, 2, 4, 8, 16 };
            for (int i = 0; i < 5; ++i)
            {
                auto q = p; q.bars = lens[i];
                Engine e;
                run (e, q, 3.2, sine (300.0f), [&] (int b, EngineParams&, Transport&, MoveEvents&) { if (b * kBlock >= (int) (kSr * 3.05) && sp[i] == 0.0f) sp[i] = 1.0f + e.speedNow.load(); });
                sp[i] -= 1.0f;
            }
            CHECK (std::abs (sp[0]) < 0.05f && std::abs (sp[1]) < 0.05f && std::abs (sp[3] - 1.0f) < 0.05f && std::abs (sp[4] - 1.0f) < 0.05f,
                   "LENGTH 8 and 16 stretch the pattern: 1.5 bars in, 1 and 2 bars are in the STOP half, 8 and 16 aren't (%.2f %.2f %.2f %.2f %.2f)",
                   sp[0], sp[1], sp[2], sp[3], sp[4]);
        }
        {
            // a pad row: REVERSE on the 4th eighth note (beat 2.5, 0.75 s at 120 bpm)
            auto p = cleanParams();
            p.quantise = 0;
            p.padRows[4][0] = (uint16_t) (1u << 3);
            p.padRowOn[4] = true;
            Engine e;
            int before = -1, during = -1;
            run (e, p, 1.2, sine (300.0f), [&] (int b, EngineParams&, Transport&, MoveEvents&)
            {
                const double t = (double) b * kBlock / kSr;
                if (before < 0 && t >= 0.5) before = e.movesActive.load() & 16;
                if (during < 0 && t >= 0.8) during = e.movesActive.load() & 16;
            });
            CHECK (before == 0 && during != 0, "a step in the REVERSE row plays REVERSE on its eighth note");
            p.padRowOn[4] = false;
            Engine e2;
            int off = -1;
            run (e2, p, 1.2, sine (300.0f), [&] (int b, EngineParams&, Transport&, MoveEvents&) { if (off < 0 && (double) b * kBlock / kSr >= 0.8) off = e2.movesActive.load() & 16; });
            CHECK (off == 0, "switching the row off leaves it silent");
        }
        {
            // HOLD 1 BEAT: a quick tap on REVERSE plays a whole beat (0.5 s)
            auto p = cleanParams();
            p.quantise = 0;
            p.hold[4] = 4;
            Engine e;
            int mid = -1, late = -1;
            run (e, p, 1.5, sine (300.0f), [&] (int b, EngineParams&, Transport&, MoveEvents& mv)
            {
                if (b == 20) { mv.add (0, 4, true); mv.add (100, 4, false); }
                const double t = (double) (b - 20) * kBlock / kSr;
                if (mid < 0 && t >= 0.4) mid = e.movesActive.load() & 16;
                if (late < 0 && t >= 0.65) late = e.movesActive.load() & 16;
            });
            CHECK (mid != 0 && late == 0, "HOLD 1 BEAT: one quick tap plays a beat, then lets go");
        }
        {
            // the new glitch: the same seed with LOCK plays the same glitch, another seed doesn't, every mode stays sound
            auto glitch = [] (int mode, int seed, bool lock, float* peak = nullptr)
            {
                auto p = cleanParams();
                p.quantise = 0; p.glMode = mode; p.glSeed = seed; p.glLock = lock;
                Engine e;
                auto out = run (e, p, 2.0, sine (220.0f), [&] (int b, EngineParams&, Transport&, MoveEvents& mv)
                {
                    if (b == 20) mv.add (0, 5, true);
                    if (b == 150) mv.add (0, 5, false);
                });
                if (peak != nullptr) *peak = out.getMagnitude (0, out.getNumSamples());
                return out;
            };
            auto diffOf = [] (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b)
            {
                float d = 0.0f;
                for (int c = 0; c < 2; ++c) for (int i = 0; i < a.getNumSamples(); ++i) d = std::max (d, std::abs (a.getSample (c, i) - b.getSample (c, i)));
                return d;
            };
            const auto a = glitch (1, 27, true), b = glitch (1, 27, true), c = glitch (1, 28, true);
            CHECK (diffOf (a, b) == 0.0f && diffOf (a, c) > 0.01f, "LOCK: seed 27 plays the same glitch twice, seed 28 plays another (%.3f)", diffOf (a, c));
            bool sound = true;
            for (int m = 0; m < 4; ++m)
            {
                float pk = 0.0f;
                const auto o = glitch (m, 27, false, &pk);
                for (int i = 0; i < o.getNumSamples(); ++i) if (! std::isfinite (o.getSample (0, i)) || ! std::isfinite (o.getSample (1, i))) sound = false;
                if (pk > 2.0f || pk < 0.01f) sound = false;
            }
            CHECK (sound, "CLASSIC, JUMP, SWEEP UP and SWEEP DOWN all play cleanly");
            const auto l = glitch (1, 27, true);
            float side = 0.0f;
            for (int i = 0; i < l.getNumSamples(); ++i) side = std::max (side, std::abs (l.getSample (0, i) - l.getSample (1, i)));
            CHECK (side > 0.01f, "SPREAD throws slices left and right (%.3f)", side);
        }
        {
            // 64 steps: on 4 bars at 1/16, a GATE on step 41 cuts 5.0 to 5.125 s
            auto p = cleanParams();
            p.bars = 4; p.grid = 3; p.chopLen = 64;
            p.chop[40] = chopGate;
            Engine e;
            auto out = run (e, p, 5.5, sine (300.0f));
            const float gated = rms (out, (int) (kSr * 5.02), (int) (kSr * 5.1)), open = rms (out, (int) (kSr * 1.02), (int) (kSr * 1.1));
            CHECK (gated < 0.05f * open && open > 0.1f, "with 64 steps, step 41 plays where it sits (%.4f against %.3f)", gated, open);
        }
    }

    std::printf ("\n%d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
