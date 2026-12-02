// GLIS - sound engine tests. Run: ./GlisDspTests  (exit code 0 = all passed)
#include "dsp/Engine.h"
#include "dsp/Recorder.h"
#include "dsp/Bounce.h"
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

    std::printf ("\n%d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
