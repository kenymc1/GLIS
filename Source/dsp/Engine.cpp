#include "Engine.h"

namespace glis
{
namespace
{
constexpr int kOverlap = 4;                 // grains playing at once
constexpr float kFadeMs = 4.0f;             // how fast grains fade when the head jumps
constexpr double kClassicQ = 1.0 / 16.0;    // CLASSIC glitch slices: a 1/64 note
constexpr double kCatchQ = 0.25;            // CATCH UP drops back in on a 1/16 line
inline float raisedCos (float x) noexcept { return 0.5f - 0.5f * std::cos (kPi * clamp01 (x)); }
inline float smoothstep (float x) noexcept { x = clamp01 (x); return x * x * (3.0f - 2.0f * x); }
inline float onePoleCoeff (double sr, float ms) noexcept { return 1.0f - (float) std::exp (-1.0 / (0.001 * ms * sr)); }
/** BEND (speedDepth 0..2) as how far SPINBACK, HALF and SCRATCH go: a quarter at the far left, 1 in the middle, 1.5 at the right. */
inline float bendDepth (float sd) noexcept { sd = std::clamp (sd, 0.0f, 2.0f); return sd <= 1.0f ? 0.25f + 0.75f * sd : 1.0f + 0.5f * (sd - 1.0f); }
inline bool movesHead (int e) noexcept { return e >= 0 && e < kNumHeadFx; }
} // namespace

void Engine::prepare (double sampleRate, int)
{
    sr = sampleRate > 0.0 ? sampleRate : 44100.0;
    int size = 1;
    while (size < (int) (kBufferSeconds * sr)) size <<= 1;
    for (auto& b : buf) b.assign ((size_t) size, 0.0f);
    bufMask = size - 1;
    // the head may fall this far behind; the rest of the buffer is room for grains reading around it
    maxLag = std::max (1.0, (double) size - 10.0 * sr);
    echo.prepare ((int) (4.0 * sr));
    jet.prepare ((int) (0.02 * sr));
    tail.prepare ((int) (2.5 * sr));
    mixSm.prepare (sr, 20.0f); inSm.prepare (sr, 20.0f); outSm.prepare (sr, 20.0f); widthSm.prepare (sr, 20.0f); sweepSm.prepare (sr, 30.0f);
    dcBlock.setCutoff (sr, 4.0);
    toneLp.setCutoff (sr, 800.0);
    reset();
}

void Engine::reset()
{
    for (auto& b : buf) std::fill (b.begin(), b.end(), 0.0f);
    for (auto& d : dryRing) d.fill (0.0f);
    wAbs = 0; lag = 0.0; dryPos = 0;
    for (auto& g : grains) g = {};
    spawnCounter = 0.0f; rateNow = 1.0f;
    internalPpq = 0.0; lastSynced = false; firstBlock = true; lastPatternQ = -1.0; lastPatternIdx = 0; lastCatchIdx = -1;
    lastCell = -1; cellPatternIdx = -1;
    for (auto& e : ev) e = {};
    seqCounter = 0; blockOn.fill (false); lastWinner = -1; speedSm = 1.0f; recovering = false; catchPending = false;
    padActive.fill (false); waiting.fill (false); lastRequest.fill (false); lastRaw.fill (false); tapPending.fill (false);
    if (recState == 2) pushRec (recEnd, -1, 0.0f, 0);
    recState = 0; recPad.fill (false); recStateNow = 0;
    waitIndex.fill (0); tapUntil.fill (-1.0e18); minUntil.fill (-1.0e18);
    glitch = {}; glFilter.reset(); glAmt = glPanSm = 0.0f;
    crAmt = 0.0f; crPhase = 1.0f; crHold[0] = crHold[1] = 0.0f;
    gateGain = tapeGain = 1.0f; tiltSm = darkSm = tailSend = 0.0f; toneLowG = toneHighG = 1.0f; wobPhase = 0.0; scrPhaseW = 0.0f;
    tail.reset();
    jet.reset(); jetPhase = 0.0; jetFbL = jetFbR = 0.0f;
    wowPhase = flutterPhase = 0.0;
    warmLp.reset(); toneLp.reset(); filter.reset(); filter.set (sr, 18000.0, 0.8); filterHz = 18000.0f;
    sweepLp.reset(); sweepHp.reset();
    crushHold[0] = crushHold[1] = 0.0f; crushCounter = 0;
    echo.reset();
    lowLp1.reset(); lowLp2.reset(); lowHp1.reset(); lowHp2.reset(); lowHzSet = -1.0f;
    dcBlock.reset();
    fbL = fbR = 0.0f;
    mixSm.reset (1.0f); inSm.reset (1.0f); outSm.reset (1.0f); widthSm.reset (1.0f); sweepSm.reset (0.5f);
    moveAmt = 0.0f;
}

int Engine::activeGrains() const
{
    int n = 0;
    for (auto& g : grains) n += g.on ? 1 : 0;
    return n;
}

inline float Engine::readBuf (int ch, double absPos) const noexcept
{
    const double fl = std::floor (absPos);
    const auto i = (juce::int64) fl;
    const float f = (float) (absPos - fl);
    const auto& b = buf[ch];
    const float y0 = b[(size_t) ((i - 1) & bufMask)], y1 = b[(size_t) (i & bufMask)];
    const float y2 = b[(size_t) ((i + 1) & bufMask)], y3 = b[(size_t) ((i + 2) & bufMask)];
    const float c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3, c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
    return ((c3 * f + c2) * f + c1) * f + y1;
}

void Engine::spawnGrain (float rate, float sizeSamples, float taper, float scatter, float spread, int startAge, bool fadeIn)
{
    // a free slot, or the quietest dying grain
    Grain* slot = nullptr;
    for (auto& g : grains) if (! g.on) { slot = &g; break; }
    if (slot == nullptr)
    {
        for (auto& g : grains) if (g.fadeStep < 0.0f && (slot == nullptr || g.fade < slot->fade)) slot = &g;
        if (slot == nullptr) return;
    }
    const int len = std::max (16, (int) sizeSamples);
    const double head = (double) (wAbs - kLatency) - lag;
    double pos = head - (double) (clamp01 (scatter) * rng.nextUnipolar() * sizeSamples * 1.5f);
    // a grain that reads faster than real time must start far enough back never to catch up with the input
    const double newest = (double) (wAbs - kLatency) - (double) std::max (0.0f, rate - 1.0f) * (len - startAge);
    pos = std::min (pos, newest);
    Grain& g = *slot;
    g.on = true;
    g.pos = pos;
    g.rate = rate;
    g.age = startAge;
    g.len = len;
    g.taper = std::max (1, (int) (taper * (float) len));
    g.fade = fadeIn ? 0.0f : 1.0f;
    g.fadeStep = fadeIn ? 1.0f / std::max (1.0f, kFadeMs * 0.001f * (float) sr) : 0.0f;
    const float pan = clamp01 (spread) * rng.nextBipolar();
    g.panL = std::min (1.0f, 1.0f - pan);
    g.panR = std::min (1.0f, 1.0f + pan);
}

void Engine::jump (float rate, float sizeSamples, float taper, float scatter, float spread)
{
    // the head moved in one go: fade out what's playing and start a full set of grains at the new place,
    // staggered as if they had been running all along, so the level stays the same
    const float step = 1.0f / std::max (1.0f, kFadeMs * 0.001f * (float) sr);
    for (auto& g : grains) if (g.on) g.fadeStep = -step;
    const int len = std::max (16, (int) sizeSamples);
    for (int k = 1; k < kOverlap; ++k) spawnGrain (rate, sizeSamples, taper, scatter, spread, k * len / kOverlap, true);
    spawnGrain (rate, sizeSamples, taper, scatter, spread, 0, true);
    spawnCounter = 0.0f;
}

void Engine::startGlitch (GlitchRun& g, const EngineParams& p, double ppq, double lenQ)
{
    g.on = true;
    g.first = true;
    g.startQ = ppq;
    g.nextQ = ppq;
    g.lenQ = std::max (1.0e-3, lenQ);
    // LOCK plays the seed's own glitch every time; otherwise every glitch rolls new dice
    uint32_t seed = p.glLock ? (uint32_t) std::max (1, p.glSeed) * 2654435761u : (uint32_t) (rng.nextUnipolar() * 4294967000.0f) | 1u;
    if (seed == 0) seed = 0x9e3779b9u;
    g.rng.state = seed;
    for (int k = 0; k < 4; ++k) g.rng.nextBipolar();
}

bool Engine::tickGlitch (GlitchRun& g, const EngineParams& p, double ppq, double& repeatOut)
{
    repeatOut = 0.0;
    if (! g.on || ppq < g.nextQ - 1.0e-9) return false;
    const float prog = (float) std::clamp ((ppq - g.startQ) / g.lenQ, 0.0, 1.0);
    auto& r = g.rng;
    const float chaos = clamp01 (p.glChaos);
    if (p.glMode == 0)
    {
        // CLASSIC: 1/64 slices that mostly repeat, at octaves and fifths
        static const float ratios[] = { 1.0f, 1.0f, 2.0f, 0.5f, 1.5f, 0.75f, 1.0f, 2.0f };
        if (! g.first && r.nextUnipolar() < 0.3f + 0.55f * chaos) repeatOut = kClassicQ;
        g.pitch = ratios[(size_t) ((int) (r.nextUnipolar() * 8.0f) & 7)];
        g.freq = 20000.0f;
        g.pan = clamp01 (p.glSpread) * 0.5f * r.nextBipolar();
        g.sliceQ = kClassicQ;
        g.first = false;
        g.nextQ += kClassicQ;
        if (g.nextQ <= ppq) g.nextQ = ppq + kClassicQ;
        return true;
    }
    double slice = glitchRateQ (p.glRate) * std::exp2 (-2.0 * (double) std::clamp (p.glAccel, -1.0f, 1.0f) * prog);
    slice = std::clamp (slice, 0.03125, 1.0);
    if (! g.first && r.nextUnipolar() < chaos * 0.85f) repeatOut = g.sliceQ;   // play the last slice again
    const float range = std::clamp (p.glRange, 0.0f, 2.0f) * 12.0f;
    float semis = 0.0f;
    if (p.glMode == 1) semis = r.nextUnipolar() < chaos ? std::round (r.nextBipolar() * range) : 0.0f;
    else if (p.glMode == 2) semis = range * (2.0f * prog - 1.0f) + chaos * 2.0f * r.nextBipolar();
    else semis = range * (1.0f - 2.0f * prog) + chaos * 2.0f * r.nextBipolar();
    g.pitch = std::exp2 (std::clamp (semis, -24.0f, 24.0f) / 12.0f);
    const float lo = std::clamp (std::min (p.glLo, p.glHi), 20.0f, 20000.0f), hi = std::clamp (std::max (p.glLo, p.glHi), 20.0f, 20000.0f);
    float where = r.nextUnipolar();
    if (p.glMode == 2) where = clamp01 (prog + 0.08f * r.nextBipolar());
    else if (p.glMode == 3) where = clamp01 (1.0f - prog + 0.08f * r.nextBipolar());
    g.freq = lo * std::pow (hi / lo, where);
    g.pan = std::clamp (p.glSpread, 0.0f, 1.0f) * r.nextBipolar();
    g.sliceQ = slice;
    g.first = false;
    g.nextQ += slice;
    if (g.nextQ <= ppq) g.nextQ = ppq + slice;
    return true;
}

void Engine::startEvent (int e, double startQ, double lenQ, const EngineParams& p)
{
    auto& v = ev[(size_t) e];
    v.active = true;
    v.startQ = startQ;
    v.lenQ = std::max (kCellQ, lenQ);
    v.seq = ++seqCounter;
    v.from = speedSm;
    v.baseLag = p.catchUp ? 0.0 : lag;
    v.idx = -1;
    v.n = 0;
    v.back = v.skip = false;
    v.pitch = 1.0f;
    if (e == fxRepeat)
    {
        v.slice = std::max (1.0 / 64.0, timeQ (times::repSlice, p.repSlice, barQNow));
        v.nextQ = startQ + v.slice;
        v.n = 1;
    }
    if (e == fxGlitch) startGlitch (glitch, p, startQ, v.lenQ);
    if (movesHead (e)) recovering = false;
}

Engine::Frame Engine::headFrame (int e, double ppq, const EngineParams& p, double samplesPerQ, bool& doJump)
{
    auto& v = ev[(size_t) e];
    Frame f;
    const double t = std::max (0.0, ppq - v.startQ);
    const float depth = bendDepth (p.speedDepth);
    switch (e)
    {
        case fxStop:
        {
            const double lenQ = std::max (1.0 / 32.0, timeQ (times::stopLen, p.stopLen, barQNow));
            const float x = (float) std::clamp (t / lenQ, 0.0, 1.0);
            const float k = std::exp2 ((clamp01 (p.stopCurve) - 0.5f) * 4.0f);
            f.speed = std::max (0.0f, v.from) * (1.0f - std::pow (x, k));
            const float pitch = clamp01 (p.stopPitch);
            f.rate = 1.0f + (f.speed - 1.0f) * pitch;
            wobPhase += 5.5 / sr;
            if (wobPhase >= 1.0) wobPhase -= 1.0;
            f.rate *= 1.0f + clamp01 (p.stopWobble) * 0.06f * x * (float) std::sin (kTwoPi * wobPhase);
            f.gain = 1.0f - pitch * (1.0f - clamp01 (std::abs (f.speed) / 0.15f));
            f.dark = (1.0f - f.speed) * pitch;
            f.follow = true;
            break;
        }
        case fxSpin:
        {
            const double lenQ = std::max (1.0 / 32.0, timeQ (times::spinLen, p.spinLen, barQNow));
            const double rampQ = lenQ * (0.05 + 0.45 * clamp01 (p.spinCurve));
            const float back = std::clamp (p.spinSpeed, 1.0f, 4.0f) * depth;
            f.speed = 1.0f - (1.0f + back) * smoothstep ((float) (t / rampQ));
            f.rate = f.speed;
            const float blur = clamp01 (p.spinBlur);
            f.grainMs = std::clamp (p.sizeMs, 5.0f, 1000.0f) * (1.0f + 2.0f * blur);
            f.scatter = 0.4f * blur;
            f.gain = clamp01 (std::abs (f.speed) / 0.1f);
            f.dark = 0.5f;
            f.follow = true;
            break;
        }
        case fxHalf:
        {
            static const float factors[] = { 0.5f, 1.0f / 3.0f, 0.25f, 2.0f };
            const float target = std::pow (factors[std::clamp (p.halfSpeed, 0, 3)], depth);
            const double glideQ = timeQ (times::glide, p.halfGlide, barQNow);
            const float g = glideQ > 0.0 ? smoothstep ((float) (t / glideQ)) : 1.0f;
            f.speed = v.from + (target - v.from) * g;
            f.rate = (p.halfKey || p.keepKey) ? 1.0f : f.speed;
            f.taper = 0.04f + 0.46f * clamp01 (p.halfSmooth);
            f.tilt = std::clamp (p.halfTone, -12.0f, 12.0f);
            f.dark = p.halfKey ? 0.0f : std::max (0.0f, 1.0f - f.speed);
            f.follow = true;
            break;
        }
        case fxRev:
        {
            const double sliceQ = std::max (1.0 / 32.0, timeQ (times::revSlice, p.revSlice, barQNow));
            const auto k = (juce::int64) std::floor (t / sliceQ + 1.0e-9);
            if (k != v.idx)
            {
                v.idx = k;
                lag = v.baseLag;
                doJump = true;
            }
            f.speed = -1.0f;
            f.rate = -std::exp2 (std::clamp (p.revPitch, -12.0f, 12.0f) / 12.0f);
            const float frac = (float) ((t - (double) k * sliceQ) / sliceQ);
            const float fw = 0.5f * clamp01 (p.revFade);
            if (fw > 0.001f) f.gain = raisedCos (std::min (frac, 1.0f - frac) / fw);
            break;
        }
        case fxStretch:
        {
            static const float amounts[] = { 2.0f, 4.0f, 8.0f, 16.0f };
            f.speed = 1.0f / amounts[std::clamp (p.strAmount, 0, 3)];
            f.rate = 1.0f;
            f.grainMs = std::clamp (p.strGrainMs, 10.0f, 300.0f);
            f.taper = 0.5f;
            f.scatter = 0.8f * clamp01 (p.strSmear);
            f.spread = clamp01 (p.strSpread);
            break;
        }
        case fxFreeze:
        {
            const double fadeQ = timeQ (times::glide, p.frzFade, barQNow);
            const float g = fadeQ > 0.0 ? smoothstep ((float) (t / fadeQ)) : 1.0f;
            f.speed = std::max (0.0f, v.from) * (1.0f - g);
            const float drift = clamp01 (p.frzDrift);
            f.rate = std::exp2 (drift * 0.3f * (float) std::sin (kTwoPi * (t * 0.37)) / 12.0f);
            const float size = std::clamp (p.frzSizeMs, 10.0f, 300.0f);
            if (p.frzHold == 0) { f.grainMs = std::max (8.0f, size * 0.4f); f.taper = 0.06f; f.scatter = 0.2f * drift; }
            else { f.grainMs = size; f.taper = 0.5f; f.scatter = 0.15f + 0.4f * drift; f.spread = 0.6f; }
            f.tilt = std::clamp (p.frzTone, -12.0f, 12.0f);
            f.follow = true;
            break;
        }
        case fxRepeat:
        {
            while (ppq >= v.nextQ - 1.0e-9)
            {
                lag += v.slice * samplesPerQ;   // back to the start of the slice that just played
                doJump = true;
                ++v.n;
                const float prog = (float) std::clamp ((v.nextQ - v.startQ) / v.lenQ, 0.0, 1.0);
                const double base = std::max (1.0 / 64.0, timeQ (times::repSlice, p.repSlice, barQNow));
                v.slice = std::max (1.0 / 64.0, base * std::exp2 (-clamp01 (p.repRamp) * 3.0f * prog));
                v.nextQ += v.slice;
                if (v.nextQ <= ppq) v.nextQ = ppq + v.slice;
            }
            f.speed = 1.0f;
            f.rate = std::exp2 ((float) (v.n - 1) * std::clamp (p.repPitch, -12.0f, 12.0f) / 12.0f);
            f.gain = std::pow (1.0f - 0.9f * clamp01 (p.repDecay), (float) (v.n - 1));
            const float frac = (float) (1.0 - (v.nextQ - ppq) / v.slice);
            if (frac > std::max (0.05f, clamp01 (p.repGate))) f.gain = 0.0f;
            f.grainMs = std::min (std::clamp (p.sizeMs, 5.0f, 1000.0f), (float) (v.slice * samplesPerQ / sr * 1000.0));
            break;
        }
        case fxShuffle:
        {
            const double sliceQ = std::max (1.0 / 32.0, timeQ (times::shfSlice, p.shfSlice, barQNow));
            const auto k = (juce::int64) std::floor (ppq / sliceQ + 1.0e-9);
            if (k != v.idx)
            {
                v.idx = k;
                FastRandom r;
                if (p.shfLock)
                {
                    // the same order every time the pattern comes round
                    const double patQ = std::max (sliceQ, (double) std::max (1, p.bars) * barQNow);
                    const auto per = std::max<juce::int64> (1, (juce::int64) std::llround (patQ / sliceQ));
                    r.state = (uint32_t) std::max (1, p.shfSeed) * 2654435761u ^ (uint32_t) ((((k % per) + per) % per) * 40503u + 1u);
                    if (r.state == 0) r.state = 0x9e3779b9u;
                    for (int s = 0; s < 3; ++s) r.nextBipolar();
                }
                else r.state = (uint32_t) (rng.nextUnipolar() * 4294967000.0f) | 1u;
                v.skip = r.nextUnipolar() < clamp01 (p.shfSkip) * 0.8f;
                v.back = ! v.skip && r.nextUnipolar() < clamp01 (p.shfBack);
                const bool move = r.nextUnipolar() < clamp01 (p.shfAmount);
                const int jumpBack = move ? 1 + (int) (r.nextUnipolar() * 3.99f) : 0;
                lag = v.baseLag + (double) jumpBack * sliceQ * samplesPerQ;
                doJump = true;
            }
            f.speed = v.back ? -1.0f : 1.0f;
            f.rate = v.back ? -1.0f : 1.0f;
            f.gain = v.skip ? 0.0f : 1.0f;
            break;
        }
        case fxScratch:
        {
            const double cycleQ = std::max (1.0 / 32.0, timeQ (times::scrRate, p.scrRate, barQNow));
            const double ph = t / cycleQ;
            const float amp = clamp01 (p.scrDepth) * 3.0f * depth;
            f.speed = -amp * (float) std::sin (kTwoPi * ph);
            f.rate = f.speed;
            const bool pull = f.speed < 0.0f;
            f.gain = clamp01 (std::abs (f.speed) / 0.15f);
            if (p.scrMove == 1 && pull) f.gain = 0.0f;                               // CHIRP
            if (p.scrMove == 2 && ((juce::int64) std::floor (ph * 8.0) & 1) != 0) f.gain = 0.0f;   // CUTS
            if (pull) f.gain *= 1.0f - clamp01 (p.scrFader);
            f.grainMs = 30.0f;
            f.taper = 0.5f;
            f.dark = 0.3f;
            f.follow = true;
            break;
        }
        case fxGlitch:
        {
            double back = 0.0;
            if (! glitch.on) startGlitch (glitch, p, ppq, v.lenQ);
            if (tickGlitch (glitch, p, ppq, back)) { if (back > 0.0) lag += back * samplesPerQ; doJump = true; }
            f.speed = 1.0f;
            f.rate = glitch.pitch;
            f.grainMs = std::min (std::clamp (p.sizeMs, 5.0f, 1000.0f), (float) (glitch.sliceQ * samplesPerQ / sr * 1000.0));
            break;
        }
        default: break;
    }
    return f;
}

void Engine::process (juce::AudioBuffer<float>& buffer, const EngineParams& p, const Transport& t)
{
    const int n = buffer.getNumSamples();
    const int chans = std::min (2, buffer.getNumChannels());
    if (n <= 0 || chans <= 0 || buf[0].empty()) return;
    float* L = buffer.getWritePointer (0);
    float* R = chans > 1 ? buffer.getWritePointer (1) : nullptr;

    // ---- the clock: the host's when it plays, our own otherwise
    const bool synced = t.hasHost && t.playing;
    const double tempo = std::clamp (t.bpm > 1.0 ? t.bpm : 120.0, 20.0, 400.0);
    const double qps = tempo / 60.0 / sr;
    const double barQ = 4.0 * std::max (1, t.numerator) / std::max (1, t.denominator);
    // Bars start where the host says they do. In a song whose time signature changed earlier, the quarter-note count
    // no longer lands on whole bars, so we shift our count to put the pattern back on the host's bar lines.
    double barShift = 0.0;
    if (synced && t.hasBarStart)
    {
        const double into = t.ppq - t.barStartPpq;
        if (into >= -1.0e-6 && into < barQ + 1.0e-3)
        {
            barShift = (double) std::llround (t.barStartPpq / barQ) * barQ - t.barStartPpq;
            if (std::abs (barShift) < 1.0e-6) barShift = 0.0;
        }
    }
    const double ppq0 = synced ? t.ppq + barShift : internalPpq;
    const bool jumped = synced != lastSynced || std::abs (ppq0 - internalPpq) > 0.25;
    const double predictedPpq = internalPpq;   // where the song would be had it not jumped
    lastSynced = synced;
    internalPpq = ppq0 + n * qps;
    bpm = (float) tempo; sigNum = std::max (1, t.numerator); sigDen = std::max (1, t.denominator); hostSync = synced;
    if (firstBlock) justStarted = true;
    if (firstBlock || jumped)
    {
        lag = 0.0;
        lastCell = -1;
        for (auto& e : ev) e.active = false;
        blockOn.fill (false);
        lastWinner = -1; recovering = false; catchPending = false; glitch.on = false;
        tapPending.fill (false); tapUntil.fill (-1.0e18); minUntil.fill (-1.0e18);
    }

    const int barsLen = std::clamp (p.bars, 1, 16);
    const double patternQ = barsLen * barQ;
    barQNow = barQ;
    glFilterOn = p.glMode > 0 && (std::min (p.glLo, p.glHi) > 21.0f || std::max (p.glLo, p.glHi) < 19500.0f);

    // where patterns begin, for the drag-out recorder. After a jump, a block that starts right on a pattern line counts as a start.
    patternStartAt = -1;
    barsNow = barsLen;
    const bool moved = jumped || std::abs (patternQ - lastPatternQ) > 1.0e-9;
    clockJumped = moved;
    if (moved && ! firstBlock && std::abs (patternQ - lastPatternQ) <= 1.0e-9)
    {
        // a loop in your song that jumps back by whole patterns, or stopping (our own clock carries on), keeps the recording going
        const double d = (predictedPpq - ppq0) / patternQ;
        if (std::abs (d - std::round (d)) * patternQ < 2.0 * qps) clockJumped = false;
    }
    if (moved) lastPatternIdx = (juce::int64) std::floor ((ppq0 - 0.5 * qps) / patternQ);
    lastPatternQ = patternQ;
    firstBlock = false;
    const double samplesPerQ = 1.0 / qps;
    // LANDS ON: while REC is on, the pads land on the SEQUENCER's GRID, so a take sits where you heard it
    const double quant = p.recArmed ? std::max (kCellQ, p.gridQ) : quantiseQ (p.quantise);

    // REC records while your song plays (or always, on GLIS's own clock), from the top of the next pattern
    const double patternCells = patternQ / kCellQ;
    const int patternCellsI = (int) std::lround (patternCells);
    {
        const bool canRec = p.recArmed && ! (t.hasHost && ! t.playing);
        if (recState == 2 && ! canRec)
        {
            for (int e = 0; e < kNumFx; ++e) if (recPad[(size_t) e]) pushRec (recUp, e, recLastCell, patternCellsI);
            pushRec (recEnd, -1, recLastCell, patternCellsI);
            recPad.fill (false);
        }
        recState = canRec ? std::max (1, recState) : 0;
    }
    const double wrapQ = 0.5;                 // a head running ahead of "now" jumps back this far

    // ---- per-block settings
    const float sizeSamples = std::clamp (p.sizeMs, 5.0f, 1000.0f) * 0.001f * (float) sr;
    const float baseTaper = 0.04f + 0.46f * clamp01 (p.smooth);
    const float pitchRatio = std::pow (2.0f, std::clamp (p.pitchSt, -24.0f, 24.0f) / 12.0f);
    const float speedCoeff = onePoleCoeff (sr, 6.0f), gateCoeff = onePoleCoeff (sr, 2.0f);
    const float tapeCoeff = onePoleCoeff (sr, 8.0f), moveAmtCoeff = onePoleCoeff (sr, 40.0f), tiltCoeff = onePoleCoeff (sr, 30.0f);
    const float tapeAmt = p.tapeOn ? clamp01 (p.tapeAmt) : 0.0f;
    const float crushAmt = p.crushOn ? clamp01 (p.crushAmt) : 0.0f;
    const float filterAmt = p.filterOn ? clamp01 (p.filterAmt) : 0.0f;
    const float echoAmt = p.echoOn ? clamp01 (p.echoAmt) : 0.0f;
    const float echoDelay = (float) std::clamp (0.75 * samplesPerQ, 16.0, 3.9 * sr);
    const float echoFb = 0.2f + 0.5f * echoAmt, echoLevel = 0.7f * echoAmt;
    const float crushSteps = std::pow (2.0f, 15.0f - 11.0f * crushAmt);
    const int crushHoldN = 1 + (int) std::lround (crushAmt * crushAmt * 20.0f);
    const float warmDrive = 1.0f + 2.5f * tapeAmt;
    warmLp.setCutoff (sr, 20000.0 - 13000.0 * tapeAmt);
    const float regrab = clamp01 (p.regrab) * 0.92f;
    const float jetAmt = clamp01 (p.jetAmt);
    const float jetFb = 0.9f * clamp01 (p.jetReso);
    const float jetNorm = 1.0f / (1.0f + 0.45f * jetAmt);
    const double jetInc = 1.0 / std::max (64.0, std::clamp (p.jetRateQ, 0.125, 64.0) * samplesPerQ);
    const float tailDelay = (float) std::clamp (0.75 * samplesPerQ, 16.0, 2.4 * sr);
    const float tailFb = 0.3f + 0.5f * clamp01 (p.revTail);
    // CRUSH
    const double burstQ = std::max (1.0 / 32.0, timeQ (times::burst, p.crBurst, barQ));
    const float crSteps = std::exp2 (std::clamp (p.crBits, 1.0f, 16.0f) - 1.0f);
    const float crInc = std::clamp (p.crRate, 200.0f, (float) sr) / (float) sr;
    const float crDrive = 1.0f + 6.0f * clamp01 (p.crDrive);
    const float crNorm = 1.0f / std::tanh (crDrive);
    if (std::abs (p.lowKeepHz - lowHzSet) > 0.5f)
    {
        lowHzSet = p.lowKeepHz;
        const double hz = std::max (10.0, (double) p.lowKeepHz);
        lowLp1.design (Biquad::Type::lowpass, sr, hz, 0.70710678); lowLp2.design (Biquad::Type::lowpass, sr, hz, 0.70710678);
        lowHp1.design (Biquad::Type::highpass, sr, hz, 0.70710678); lowHp2.design (Biquad::Type::highpass, sr, hz, 0.70710678);
    }
    const bool lowKeep = p.lowKeepHz >= 10.0f;
    mixSm.setTarget (clamp01 (p.mix));
    inSm.setTarget (dbToGain (p.inGainDb));
    outSm.setTarget (dbToGain (p.outGainDb));
    widthSm.setTarget (std::clamp (p.width, 0.0f, 2.0f));
    sweepSm.setTarget (clamp01 (p.sweep));
    resyncPending = resyncPending || resyncFlag.exchange (false);
    if (justStarted)
    {
        // a fresh start (or a new session) begins at the settings, not faded in from the defaults
        mixSm.reset (mixSm.target); inSm.reset (inSm.target); outSm.reset (outSm.target); widthSm.reset (widthSm.target);
        sweepSm.reset (sweepSm.target);
        justStarted = false;
    }
    // each effect's shortest tap: one quick press of a pad plays at least this long
    std::array<double, kNumFx> tapQ {};
    tapQ.fill (std::max (quant, 0.25));
    tapQ[fxStop] = std::max (tapQ[fxStop], timeQ (times::stopLen, p.stopLen, barQ));
    tapQ[fxSpin] = std::max (tapQ[fxSpin], timeQ (times::spinLen, p.spinLen, barQ));
    tapQ[fxRev] = std::max (tapQ[fxRev], timeQ (times::revSlice, p.revSlice, barQ));
    tapQ[fxRepeat] = std::max (tapQ[fxRepeat], 2.0 * timeQ (times::repSlice, p.repSlice, barQ));
    tapQ[fxScratch] = std::max (tapQ[fxScratch], timeQ (times::scrRate, p.scrRate, barQ));
    tapQ[fxCrush] = std::max (tapQ[fxCrush], burstQ);

    float inPk[2] {}, outPk[2] {};
    int fw = fifoWrite.load (std::memory_order_relaxed);
    const Blocks* blocks = p.blocks;
    const float defaultGrainMs = sizeSamples * 1000.0f / (float) sr;
    int winner = lastWinner;

    for (int i = 0; i < n; ++i)
    {
        const double ppq = ppq0 + i * qps;
        const double heardLimit = std::min (maxLag, (double) std::max<juce::int64> (0, wAbs - kLatency));
        bool doJump = false;

        // ---- where we are in the pattern
        const double phase = wrap01 (ppq / patternQ);
        const auto pIdx = (juce::int64) std::floor (ppq / patternQ + 1.0e-9);
        const bool newPattern = pIdx != lastPatternIdx;
        if (newPattern)
        {
            if (pIdx == lastPatternIdx + 1) patternStartAt = i;
            lastPatternIdx = pIdx;
        }
        const int cell = (int) std::floor (phase * patternQ / kCellQ + 1.0e-9);

        // ---- blocks: a new cell starts, continues or ends each row's effect
        if (cell != lastCell || pIdx != cellPatternIdx)
        {
            const double cellStart = (double) pIdx * patternQ + (double) cell * kCellQ;
            for (int e = 0; e < kNumFx; ++e)
            {
                const auto ee = (size_t) e;
                int first = 0, len = 0;
                const bool on = blocks != nullptr && cell < kCells && ! blocks->isMuted (e) && blocks->blockAt (e, cell, first, len);
                const bool startsHere = on && (! blockOn[ee] || blocks->isStart (e, cell) || lastCell < 0);
                if (startsHere && ! padActive[ee])
                    startEvent (e, cellStart - (double) (cell - first) * kCellQ, (double) len * kCellQ, p);
                blockOn[ee] = on;
            }
            lastCell = cell;
            cellPatternIdx = pIdx;
        }

        // ---- pads: held or switched on, started on the LANDS ON grid
        for (int e = 0; e < kNumFx; ++e)
        {
            const auto ee = (size_t) e;
            const bool raw = p.padPressed[ee];
            // a quick tap let go before its LANDS ON line still plays
            if (raw) tapPending[ee] = false;
            else if (lastRaw[ee] && waiting[ee] && ! padActive[ee]) tapPending[ee] = true;
            lastRaw[ee] = raw;
            const bool req = raw || tapPending[ee] || ppq < tapUntil[ee] || (padActive[ee] && ppq < minUntil[ee]);
            bool start = false;
            if (! req) { padActive[ee] = waiting[ee] = false; }
            else if (! lastRequest[ee] && ! padActive[ee])
            {
                if (quant <= 0.0) start = true;
                else { waiting[ee] = true; waitIndex[ee] = (juce::int64) std::floor (ppq / quant + 1.0e-9); }
            }
            if (waiting[ee] && quant > 0.0 && (juce::int64) std::floor (ppq / quant + 1.0e-9) != waitIndex[ee]) start = true;
            if (start)
            {
                padActive[ee] = true;
                waiting[ee] = false;
                minUntil[ee] = ppq + tapQ[ee];
                startEvent (e, ppq, barQ, p);
            }
            if (tapPending[ee] && padActive[ee]) { tapPending[ee] = false; tapUntil[ee] = ppq + tapQ[ee]; }
            lastRequest[ee] = req;
        }

        // ---- REC: what each pad plays goes into the SEQUENCER
        if (recState > 0)
        {
            const float pos = (float) (phase * patternCells);
            if (recState == 1 && newPattern)
            {
                recState = 2; recPIdx = pIdx; recLastCell = pos;
                recPad.fill (false);
                pushRec (recPass, -1, pos, patternCellsI);
            }
            if (recState == 2)
            {
                const bool nextPass = pIdx != recPIdx;
                const bool jumpedHere = ! nextPass && (pos < recLastCell - 0.01f || pos > recLastCell + 2.0f);
                if (nextPass || jumpedHere)
                {
                    // a held pad is cut at the end of the pass (or where the song jumped from) and goes on from here
                    const float upAt = nextPass && pIdx == recPIdx + 1 ? (float) patternCells : recLastCell;
                    for (int e = 0; e < kNumFx; ++e) if (recPad[(size_t) e]) pushRec (recUp, e, upAt, patternCellsI);
                    if (nextPass) pushRec (recPass, -1, pos, patternCellsI);
                    for (int e = 0; e < kNumFx; ++e) if (recPad[(size_t) e]) pushRec (recDown, e, pos, patternCellsI);
                    recPIdx = pIdx;
                }
                for (int e = 0; e < kNumFx; ++e)
                {
                    const auto ee = (size_t) e;
                    if (padActive[ee] != recPad[ee])
                    {
                        pushRec (padActive[ee] ? recDown : recUp, e, pos, patternCellsI);
                        recPad[ee] = padActive[ee];
                    }
                }
                recLastCell = pos;
            }
        }

        // ---- which effects play, and which one moves the head
        bool anyFx = false;
        winner = -1;
        uint32_t best = 0;
        for (int e = 0; e < kNumFx; ++e)
        {
            const auto ee = (size_t) e;
            const bool on = padActive[ee] || blockOn[ee];
            if (! on) { ev[ee].active = false; continue; }
            if (! ev[ee].active) startEvent (e, ppq, barQ, p);
            anyFx = true;
            if (movesHead (e) && ev[ee].seq >= best) { best = ev[ee].seq; winner = e; }
        }
        if (winner != fxGlitch) glitch.on = false;
        if (winner != lastWinner)
        {
            if (winner < 0 && lastWinner == fxStop)
            {
                // STOP's START UP: the tape speeds back up
                recLenQ = timeQ (times::glide, p.stopStart, barQ);
                recovering = recLenQ > 0.0;
                recStartQ = ppq; recFrom = speedSm; recPitch = clamp01 (p.stopPitch);
            }
            if (winner < 0) catchPending = true;
            if (winner < 0 && p.catchUp && (lastWinner == fxRev || lastWinner == fxShuffle || lastWinner == fxRepeat
                                            || lastWinner == fxGlitch || lastWinner == fxScratch))
            {
                // the chopping effects end right on their block's edge, so they drop back in at once, at normal speed
                if (std::abs (lag) > 0.5) { lag = 0.0; doJump = true; }
                speedSm = 1.0f;
                catchPending = false;
            }
            // effects that jump the head start their own grains; the rest glide on from where the head is
            if (winner == fxGlitch || winner == fxRepeat || lastWinner == fxRev || lastWinner == fxShuffle) doJump = true;
            lastWinner = winner;
        }

        // ---- the head
        Frame f;
        if (winner >= 0)
        {
            f = headFrame (winner, ppq, p, samplesPerQ, doJump);
            catchPending = false;
        }
        else if (recovering)
        {
            const float x = (float) ((ppq - recStartQ) / recLenQ);
            if (x >= 1.0f) recovering = false;
            f.speed = recFrom + (1.0f - recFrom) * smoothstep (x);
            f.rate = 1.0f + (f.speed - 1.0f) * recPitch;
            f.gain = 1.0f - recPitch * (1.0f - clamp01 (std::abs (f.speed) / 0.15f));
            f.dark = (1.0f - f.speed) * recPitch;
            f.follow = true;
        }
        else
        {
            f.speed = 1.0f;
            f.rate = p.keepKey ? 1.0f : speedSm;
        }
        if (f.follow) speedSm = f.speed;
        else if (doJump && winner >= 0) speedSm = f.speed;
        else speedSm += (f.speed - speedSm) * speedCoeff;
        if (! f.follow && winner < 0 && ! p.keepKey) f.rate = speedSm;

        lag += 1.0 - (double) speedSm;
        if (lag < 0.0) { lag += std::max (wrapQ * samplesPerQ, (double) sizeSamples); doJump = true; }
        if (lag > heardLimit) lag = heardLimit;

        // back in time with the song: CATCH UP on the next 1/16 after an effect, or a new pattern
        if (winner < 0 && ! recovering)
        {
            const auto ci = (juce::int64) std::floor (ppq / kCatchQ + 1.0e-9);
            const bool line = ci != lastCatchIdx;
            if (std::abs (lag) > 0.5 && ((p.catchUp && catchPending && line) || newPattern))
            {
                // back to "now", at normal speed (a speed still gliding back to 1 would leave it a little late again)
                lag = 0.0;
                doJump = true;
                catchPending = false;
                speedSm = 1.0f;
            }
            if (line && std::abs (lag) <= 0.5) catchPending = false;
        }
        lastCatchIdx = (juce::int64) std::floor (ppq / kCatchQ + 1.0e-9);
        if (i == 0 && resyncPending)
        {
            // a new preset or set: back to "now" at once
            resyncPending = false;
            if (std::abs (lag) > 0.5) { lag = 0.0; doJump = true; }
        }

        // ---- record the input (plus what REGRAB feeds back)
        const float ig = inSm.next();
        const float inL = L[i] * ig, inR = (R != nullptr ? R[i] : L[i]) * ig;
        inPk[0] = std::max (inPk[0], std::abs (inL)); inPk[1] = std::max (inPk[1], std::abs (inR));
        ++wAbs;
        buf[0][(size_t) (wAbs & bufMask)] = inL + fbL;
        buf[1][(size_t) (wAbs & bufMask)] = inR + fbR;
        // the dry track, delayed to line up with the warped one
        dryRing[0][(size_t) (dryPos & 7)] = inL; dryRing[1][(size_t) (dryPos & 7)] = inR;
        const float dryL = dryRing[0][(size_t) ((dryPos - kLatency) & 7)], dryR = dryRing[1][(size_t) ((dryPos - kLatency) & 7)];
        ++dryPos;

        // ---- grains
        const float grainMs = f.grainMs > 0.0f ? f.grainMs : defaultGrainMs;
        const float grainSize = std::max (16.0f, grainMs * 0.001f * (float) sr);
        const float taper = f.taper >= 0.0f ? std::clamp (f.taper, 0.02f, 0.5f) : baseTaper;
        const float scatter = clamp01 (p.scatter + f.scatter);
        float rate = f.rate * pitchRatio;
        if (tapeAmt > 0.0f)
        {
            wowPhase += 0.55 / sr; flutterPhase += 6.5 / sr;
            if (wowPhase >= 1.0) wowPhase -= 1.0;
            if (flutterPhase >= 1.0) flutterPhase -= 1.0;
            rate *= 1.0f + tapeAmt * std::max (0.0f, p.wowScale) * (0.007f * (float) std::sin (kTwoPi * wowPhase) + 0.0025f * (float) std::sin (kTwoPi * flutterPhase));
        }
        rate = std::clamp (rate, -8.0f, 8.0f);
        rateNow = rate;
        if (doJump) jump (rate, grainSize, taper, scatter, f.spread);
        spawnCounter += 1.0f;
        if (spawnCounter >= grainSize / (float) kOverlap)
        {
            spawnCounter -= grainSize / (float) kOverlap;
            spawnGrain (rate, grainSize, taper, scatter, f.spread, 0, false);
        }
        float wl = 0.0f, wr = 0.0f;
        for (auto& g : grains)
        {
            if (! g.on) continue;
            const float a = (float) g.age;
            float w = 1.0f;
            if (g.age < g.taper) w = raisedCos (a / (float) g.taper);
            else if (g.age > g.len - g.taper) w = raisedCos ((float) (g.len - g.age) / (float) g.taper);
            if (std::abs (g.fadeStep) > 0.0f)
            {
                g.fade = std::clamp (g.fade + g.fadeStep, 0.0f, 1.0f);
                if (g.fade >= 1.0f) g.fadeStep = 0.0f;
            }
            w *= g.fade;
            wl += w * g.panL * readBuf (0, g.pos);
            wr += w * g.panR * readBuf (1, g.pos);
            g.pos += g.rate;
            if (++g.age >= g.len || (g.fadeStep < 0.0f && g.fade <= 0.0f)) g.on = false;
        }
        const float grainGain = 1.0f / ((float) kOverlap * (1.0f - taper));
        wl *= grainGain; wr *= grainGain;

        // an effect's own level: a tape slowing to a stop goes quiet, REPEAT's GATE and SHUFFLE's SKIP cut the sound
        tapeGain += (f.gain - tapeGain) * (f.follow ? tapeCoeff : gateCoeff);
        wl *= tapeGain; wr *= tapeGain;

        // ---- GLITCH's filter jumps and stereo throws, faded in and out over a few ms
        const bool glNow = winner == fxGlitch && glitch.on;
        if (glNow || glAmt > 0.0001f)
        {
            glAmt += ((glNow ? 1.0f : 0.0f) - glAmt) * gateCoeff;
            if (glNow)
            {
                if ((i & 7) == 0) glFilter.set (sr, glitch.freq, 1.6);
                glPanSm += (glitch.pan - glPanSm) * gateCoeff;
            }
            if (glFilterOn)
            {
                const float fl = 0.25f * wl + 1.1f * glFilter.process (wl, 0).bp;
                const float fr = 0.25f * wr + 1.1f * glFilter.process (wr, 1).bp;
                wl += glAmt * (fl - wl); wr += glAmt * (fr - wr);
            }
            const float pan = glAmt * glPanSm;
            wl *= std::min (1.0f, 1.0f - pan); wr *= std::min (1.0f, 1.0f + pan);
        }
        else glFilter.reset();

        // ---- REVERSE's TAIL: the backwards sound rings on in a dotted-1/8 echo
        tailSend += ((winner == fxRev ? clamp01 (p.revTail) : 0.0f) - tailSend) * gateCoeff;
        {
            const float dl = tail.read (0, tailDelay), dr = tail.read (1, tailDelay);
            tail.write (wl * tailSend + dr * tailFb, wr * tailSend + dl * tailFb);
            tail.advance();
            wl += 0.8f * dl; wr += 0.8f * dr;
        }

        // ---- CRUSH, in bursts on top of whatever plays
        {
            const auto& c = ev[(size_t) fxCrush];
            const bool crOn = c.active && ((juce::int64) std::floor ((ppq - c.startQ) / burstQ + 1.0e-9) & 1) == 0;
            crAmt += ((crOn ? clamp01 (p.crMix) : 0.0f) - crAmt) * gateCoeff;
            if (crAmt > 0.0001f)
            {
                crPhase += crInc;
                if (crPhase >= 1.0f)
                {
                    crPhase -= std::floor (crPhase);
                    crHold[0] = std::round (std::tanh (crDrive * wl) * crNorm * crSteps) / crSteps;
                    crHold[1] = std::round (std::tanh (crDrive * wr) * crNorm * crSteps) / crSteps;
                }
                wl += crAmt * (crHold[0] - wl);
                wr += crAmt * (crHold[1] - wr);
            }
        }

        // ---- COLOUR: tape warmth, crush, the speed filter, echo
        if (tapeAmt > 0.0f)
        {
            wl = warmLp.process (std::tanh (warmDrive * wl) / warmDrive, 0);
            wr = warmLp.process (std::tanh (warmDrive * wr) / warmDrive, 1);
        }
        if (crushAmt > 0.0f)
        {
            if (crushCounter <= 0)
            {
                crushHold[0] = std::round (wl * crushSteps) / crushSteps;
                crushHold[1] = std::round (wr * crushSteps) / crushSteps;
                crushCounter = crushHoldN;
            }
            --crushCounter;
            wl = crushHold[0]; wr = crushHold[1];
        }
        darkSm += (clamp01 (f.dark) - darkSm) * tiltCoeff;
        if (filterAmt > 0.0f)
        {
            if ((i & 15) == 0)
            {
                const float target = 18000.0f * std::pow (2.0f, -7.5f * filterAmt * darkSm);
                filterHz += (target - filterHz) * 0.25f;
                filter.set (sr, filterHz, 0.85);
            }
            wl = filter.process (wl, 0).lp;
            wr = filter.process (wr, 1).lp;
        }
        if (echoAmt > 0.0f)
        {
            const float dl = echo.read (0, echoDelay), dr = echo.read (1, echoDelay);
            echo.write (wl + dr * echoFb, wr + dl * echoFb);   // ping-pong
            echo.advance();
            wl += dl * echoLevel; wr += dr * echoLevel;
        }
        if (jetAmt > 0.0f)
        {
            // JET: a short comb that sweeps up and down in time with your song
            jetPhase += jetInc;
            if (jetPhase >= 1.0) jetPhase -= std::floor (jetPhase);
            const float lfoL = 0.5f - 0.5f * (float) std::cos (kTwoPi * jetPhase);
            const float lfoR = 0.5f - 0.5f * (float) std::cos (kTwoPi * (jetPhase + 0.17));
            const float lo = 0.35f, hi = 0.35f + 7.5f * jetAmt;
            const float dl = jet.read (0, (lo + (hi - lo) * lfoL) * 0.001f * (float) sr);
            const float dr = jet.read (1, (lo + (hi - lo) * lfoR) * 0.001f * (float) sr);
            jet.write (wl + jetFbL, wr + jetFbR);
            jet.advance();
            jetFbL = std::tanh (dl * jetFb); jetFbR = std::tanh (dr * jetFb);
            wl = (wl + jetAmt * dl) * jetNorm;
            wr = (wr + jetAmt * dr) * jetNorm;
        }
        // TONE, with the playing effect's own tilt on top
        tiltSm += (std::clamp (p.tone + f.tilt, -12.0f, 12.0f) - tiltSm) * tiltCoeff;
        if ((i & 15) == 0) { toneLowG = dbToGain (-0.5f * tiltSm); toneHighG = dbToGain (0.5f * tiltSm); }
        {
            const float lo0 = toneLp.process (wl, 0), lo1 = toneLp.process (wr, 1);
            wl = lo0 * toneLowG + (wl - lo0) * toneHighG;
            wr = lo1 * toneLowG + (wr - lo1) * toneHighG;
        }
        // FILTER: sweep it by hand, low-pass to the left, high-pass to the right
        {
            const float s = sweepSm.next();
            if (std::abs (s - 0.5f) > 0.004f)
            {
                const float x = std::min (1.0f, std::abs (s - 0.5f) * 2.0f);
                if ((i & 15) == 0)
                {
                    if (s < 0.5f) sweepLp.set (sr, 20000.0 * std::pow (150.0 / 20000.0, (double) x), 0.9);
                    else sweepHp.set (sr, 20.0 * std::pow (6000.0 / 20.0, (double) x), 0.9);
                }
                if (s < 0.5f) { wl = sweepLp.process (wl, 0).lp; wr = sweepLp.process (wr, 1).lp; sweepHp.reset(); }
                else { wl = sweepHp.process (wl, 0).hp; wr = sweepHp.process (wr, 1).hp; sweepLp.reset(); }
            }
            else { sweepLp.reset(); sweepHp.reset(); }
        }
        {
            const float wd = widthSm.next();
            const float m = 0.5f * (wl + wr), s = 0.5f * (wl - wr) * wd;
            wl = m + s; wr = m - s;
        }
        wl = dcBlock.process (wl, 0);
        wr = dcBlock.process (wr, 1);
        if (! std::isfinite (wl) || ! std::isfinite (wr)) { wl = wr = 0.0f; }
        fbL = std::tanh (wl * regrab);
        fbR = std::tanh (wr * regrab);

        // ---- MASTER: low keep, duck, mix
        float sideL = wl, sideR = wr;
        if (lowKeep)
        {
            sideL = lowHp2.process (lowHp1.process (wl, 0), 0) + lowLp2.process (lowLp1.process (dryL, 0), 0);
            sideR = lowHp2.process (lowHp1.process (wr, 1), 1) + lowLp2.process (lowLp1.process (dryR, 1), 1);
        }
        moveAmt += ((anyFx ? 1.0f : 0.0f) - moveAmt) * moveAmtCoeff;
        const float duckGain = 1.0f - clamp01 (p.duck * 0.01f) * moveAmt;
        const float mx = mixSm.next(), og = outSm.next();
        const float oL = (mx * sideL + (1.0f - mx) * dryL * duckGain) * og;
        const float oR = (mx * sideR + (1.0f - mx) * dryR * duckGain) * og;
        L[i] = oL;
        if (R != nullptr) R[i] = oR;
        outPk[0] = std::max (outPk[0], std::abs (oL)); outPk[1] = std::max (outPk[1], std::abs (oR));
        fifo[fw] = 0.5f * (oL + oR);
        fifoDry[fw] = 0.5f * (dryL + dryR);
        fw = (fw + 1) & (fifoSize - 1);

        if (i == n - 1)
        {
            phaseNow = (float) phase;
            speedNow = speedSm;
        }
    }
    fifoWrite.store (fw, std::memory_order_release);

    int act = 0, pads = 0, wait = 0;
    for (int e = 0; e < kNumFx; ++e)
    {
        act |= ev[(size_t) e].active ? (1 << e) : 0;
        pads |= padActive[(size_t) e] ? (1 << e) : 0;
        wait |= waiting[(size_t) e] ? (1 << e) : 0;
    }
    fxActive = act; padsActive = pads; padsWaiting = wait; winnerNow = winner;
    recStateNow = recState;
    lagMs = (float) (lag / sr * 1000.0);
    for (int c = 0; c < 2; ++c) { inPeak[c] = inPk[c]; outPeak[c] = outPk[c]; }
}
} // namespace glis
