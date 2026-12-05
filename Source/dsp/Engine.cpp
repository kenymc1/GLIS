#include "Engine.h"

namespace glis
{
namespace
{
constexpr int kOverlap = 4;                 // grains playing at once
constexpr float kFadeMs = 4.0f;             // how fast grains fade when the head jumps
constexpr double kGlitchMoveQ = 1.0 / 16.0; // GLITCH pad slices: a 1/64 note
inline float raisedCos (float x) noexcept { return 0.5f - 0.5f * std::cos (kPi * clamp01 (x)); }
inline float onePoleCoeff (double sr, float ms) noexcept { return 1.0f - (float) std::exp (-1.0 / (0.001 * ms * sr)); }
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
    mixSm.prepare (sr, 20.0f); inSm.prepare (sr, 20.0f); outSm.prepare (sr, 20.0f); widthSm.prepare (sr, 20.0f); duckSm.prepare (sr, 30.0f);
    dcBlock.setCutoff (sr, 4.0);
    toneLp.setCutoff (sr, 800.0);
    reset();
}

void Engine::reset()
{
    for (auto& b : buf) std::fill (b.begin(), b.end(), 0.0f);
    for (auto& d : dryRing) d.fill (0.0f);
    wAbs = 0; lag = laneLag = bendLag = 0.0; dryPos = 0; wasMoving = false; waitIndex.fill (0);
    lastStepIdx = -1; lanePatternIdx = 0; lastCatchIdx = -1;
    lastRaw.fill (false); tapPending.fill (false); tapUntil.fill (-1.0e18);
    jet.reset(); jetPhase = 0.0; jetFbL = jetFbR = 0.0f;
    for (auto& g : grains) g = {};
    spawnCounter = 0.0f;
    internalPpq = 0.0; lastSynced = false; firstBlock = true; lastStep = -1; lastPatternQ = -1.0; lastPatternIdx = 0;
    laneSm = moveSm = 1.0f; tapeGain = gateGain = 1.0f; moveAmt = 0.0f;
    stepChop = 0; subIndex = -1; glitchPitch = 1.0f;
    keyHeld.fill (false); latched.fill (false); active.fill (false); waiting.fill (false); lastRequest.fill (false);
    repeatIndex = moveGlitchIndex = -1; moveGlitchPitch = 1.0f;
    minUntil.fill (-1.0e18); padGlitch = {}; stepGlitch = {}; glFilter.reset(); glAmt = glPanSm = 0.0f;
    wowPhase = flutterPhase = 0.0;
    warmLp.reset(); toneLp.reset(); filter.reset(); filter.set (sr, 18000.0, 0.8); filterHz = 18000.0f;
    crushHold[0] = crushHold[1] = 0.0f; crushCounter = 0;
    echo.reset();
    lowLp1.reset(); lowLp2.reset(); lowHp1.reset(); lowHp2.reset(); lowHzSet = -1.0f;
    dcBlock.reset();
    fbL = fbR = 0.0f;
    mixSm.reset (1.0f); inSm.reset (1.0f); outSm.reset (1.0f); widthSm.reset (1.0f); duckSm.reset (1.0f);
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

void Engine::spawnGrain (float rate, float sizeSamples, float taper, float scatter, int startAge, bool fadeIn)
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
    double pos = head - (double) (scatter * rng.nextUnipolar() * sizeSamples * 1.5f);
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
}

void Engine::jump (float rate, float sizeSamples, float taper, float scatter)
{
    // the head moved in one go: fade out what's playing and start a full set of grains at the new place,
    // staggered as if they had been running all along, so the level stays the same
    const float step = 1.0f / std::max (1.0f, kFadeMs * 0.001f * (float) sr);
    for (auto& g : grains) if (g.on) g.fadeStep = -step;
    const int len = std::max (16, (int) sizeSamples);
    for (int k = 1; k < kOverlap; ++k) spawnGrain (rate, sizeSamples, taper, scatter, k * len / kOverlap, true);
    spawnGrain (rate, sizeSamples, taper, scatter, 0, false);
    spawnCounter = 0.0f;
}

void Engine::startMove (int m, double ppq, double quant, const EngineParams& p)
{
    active[(size_t) m] = true;
    waiting[(size_t) m] = false;
    const double hq = m < 5 ? holdQ (p.hold[(size_t) m], barQNow) : 0.0;
    // HOLD: one tap plays at least this long
    if (hq > 0.0) minUntil[(size_t) m] = ppq + hq;
    if (m == 1) { brakeStartPpq = ppq; brakeFrom = moveSm; brakeQ = hq > 0.0 ? hq : 1.0; }
    if (m == 3) { repeatQ = hq > 0.0 ? hq : (quant > 0.0 ? quant : 0.5); repeatIndex = -1; }
    if (m == 5) { moveGlitchIndex = -1; if (p.glMode > 0) startGlitch (padGlitch, p, ppq, barQNow); }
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
    double slice = glitchRateQ (p.glRate) * std::exp2 (-2.0 * (double) std::clamp (p.glAccel, -1.0f, 1.0f) * prog);
    slice = std::clamp (slice, 0.03125, 1.0);
    const float chaos = clamp01 (p.glChaos);
    auto& r = g.rng;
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

void Engine::process (juce::AudioBuffer<float>& buffer, const EngineParams& p, const Transport& t, const MoveEvents& moveEvents)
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
        lag = laneLag = bendLag = 0.0;
        lastStep = -1;
        lastStepIdx = -1;
        tapPending.fill (false); tapUntil.fill (-1.0e18); minUntil.fill (-1.0e18);
    }

    const int barsLen = p.bars > 0 ? p.bars : patternBars (p.pattern);
    const double patternQ = barsLen * barQ;
    barQNow = barQ;
    const bool newGlitch = p.glMode > 0;
    glFilterOn = newGlitch && (std::min (p.glLo, p.glHi) > 21.0f || std::max (p.glLo, p.glHi) < 19500.0f);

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
    const double stepQ = gridStepQ (p.grid, patternQ);
    stepCount = gridStepCount (p.grid, patternQ);
    constexpr double catchQ = 0.25;           // CATCH UP drops back in on a 1/16 line
    const double samplesPerQ = 1.0 / qps;
    const double stepLen = stepQ * samplesPerQ;
    const double quant = quantiseQ (p.quantise);

    // ---- per-block settings
    const float sizeSamples = std::clamp (p.sizeMs, 5.0f, 1000.0f) * 0.001f * (float) sr;
    const float taper = 0.04f + 0.46f * clamp01 (p.smooth);
    const float grainGain = 1.0f / ((float) kOverlap * (1.0f - taper));
    const float pitchRatio = std::pow (2.0f, std::clamp (p.pitchSt, -24.0f, 24.0f) / 12.0f);
    const float speedCoeff = onePoleCoeff (sr, 6.0f), moveCoeff = onePoleCoeff (sr, 12.0f), gateCoeff = onePoleCoeff (sr, 2.0f);
    const float tapeCoeff = onePoleCoeff (sr, 15.0f), moveAmtCoeff = onePoleCoeff (sr, 40.0f);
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
    const float toneT = std::clamp (p.tone, -12.0f, 12.0f);
    const float toneLow = dbToGain (-0.5f * toneT), toneHigh = dbToGain (0.5f * toneT);
    const float regrab = clamp01 (p.regrab) * 0.92f;
    const float jetAmt = clamp01 (p.jetAmt);
    const float jetFb = 0.9f * clamp01 (p.jetReso);
    const float jetNorm = 1.0f / (1.0f + 0.45f * jetAmt);
    const double jetInc = 1.0 / std::max (64.0, std::clamp (p.jetRateQ, 0.125, 64.0) * samplesPerQ);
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
    if (! p.latch) latched.fill (false);
    resyncPending = resyncPending || resyncFlag.exchange (false);
    if (justStarted)
    {
        // a fresh start (or a new session) begins at the settings, not faded in from the defaults
        mixSm.reset (mixSm.target); inSm.reset (inSm.target); outSm.reset (outSm.target); widthSm.reset (widthSm.target);
        justStarted = false;
    }

    float inPk[2] {}, outPk[2] {};
    int fw = fifoWrite.load (std::memory_order_relaxed);
    int ev = 0;

    for (int i = 0; i < n; ++i)
    {
        const double ppq = ppq0 + i * qps;

        // ---- moves: keys and pads, held or latched, started on the QUANTISE grid
        for (; ev < moveEvents.count && moveEvents.e[(size_t) ev].offset <= i; ++ev)
        {
            const auto& e = moveEvents.e[(size_t) ev];
            const auto m = (size_t) e.move;
            if (e.on) { if (p.latch) latched[m] = ! latched[m]; else keyHeld[m] = true; }
            else if (! p.latch) keyHeld[m] = false;
        }
        bool anyMove = false;
        // pad rows: each row's lit 1/8 steps press its pad, right on the step
        const auto rowStep = (int) std::floor (wrap01 (ppq / patternQ) * patternQ / 0.5 + 1.0e-9);
        for (int m = 0; m < kNumMoves; ++m)
        {
            const auto mm = (size_t) m;
            const bool seq = padRowHit (p, m, rowStep);
            const bool raw = keyHeld[mm] || latched[mm] || p.movePressed[mm];
            // a quick tap let go before its QUANTISE line still plays, for one QUANTISE length
            if (raw || seq) tapPending[mm] = false;
            else if (lastRaw[mm] && waiting[mm] && ! active[mm]) tapPending[mm] = true;
            lastRaw[mm] = raw || seq;
            const bool req = raw || seq || tapPending[mm] || ppq < tapUntil[mm] || (active[mm] && ppq < minUntil[mm]);
            if (! req) { active[mm] = waiting[mm] = false; }
            else if (! lastRequest[mm] && ! active[mm])
            {
                if (quant <= 0.0 || seq) startMove (m, ppq, quant, p);
                else { waiting[mm] = true; waitIndex[mm] = (juce::int64) std::floor (ppq / quant + 1.0e-9); }
            }
            if (waiting[mm] && (seq || quant <= 0.0)) startMove (m, ppq, quant, p);
            if (waiting[mm] && quant > 0.0 && (juce::int64) std::floor (ppq / quant + 1.0e-9) != waitIndex[mm]) startMove (m, ppq, quant, p);
            if (tapPending[mm] && active[mm]) { tapPending[mm] = false; tapUntil[mm] = ppq + std::max (quant, 0.25); }
            lastRequest[mm] = req;
            anyMove = anyMove || active[mm];
        }
        if (anyMove && ! wasMoving) { lag = laneLag; moveSm = laneSm; }

        // ---- the pattern: lane speed and chop steps
        const double phase = wrap01 (ppq / patternQ);
        const auto pIdx = (juce::int64) std::floor (ppq / patternQ + 1.0e-9);
        if (pIdx != lastPatternIdx)
        {
            if (pIdx == lastPatternIdx + 1) patternStartAt = i;
            lastPatternIdx = pIdx;
        }
        // which grid step we're on; past the 32nd (a long pattern on a fine grid) the steps play again
        const bool autoGrid = p.grid == 0;
        const auto lanePIdx = (juce::int64) std::floor (ppq / patternQ);
        const auto stepIdx = autoGrid ? (juce::int64) std::clamp ((int) (phase * kNumSteps), 0, kNumSteps - 1)
                                      : std::max<juce::int64> (0, (juce::int64) std::floor (phase * patternQ / stepQ + 1.0e-9));
        const int step = (int) (stepIdx % std::clamp (p.chopLen, 1, kMaxSteps));
        bool laneJump = false;
        if (lastStep < 0 || stepIdx != lastStepIdx || (! autoGrid && lanePIdx != lanePatternIdx))
        {
            // a new pattern starts back at "now"
            const bool restart = lastStep < 0 || (autoGrid ? step < lastStep : lanePIdx != lanePatternIdx);
            if (restart)
            {
                if (std::abs (laneLag) > 0.5) { laneLag = 0.0; laneJump = true; }
                bendLag = 0.0;
            }
            stepChop = p.chop[(size_t) step];
            // CATCH UP: a chop is a moment. Once a step with no chop comes, the lane plays where it would have without it.
            if (p.catchUp && ! restart && stepChop == chopNone && std::abs (laneLag - bendLag) > 0.5) { laneLag = bendLag; laneJump = true; }
            if (stepChop == chopRepeat) { laneLag += stepLen; laneJump = true; }
            if (stepChop == chopGlitch && newGlitch) startGlitch (stepGlitch, p, ppq, stepQ);
            else stepGlitch.on = false;
            subIndex = -1;
            lastStep = step;
            lastStepIdx = stepIdx;
            lanePatternIdx = lanePIdx;
        }
        if (stepChop == chopGlitch && newGlitch)
        {
            double back = 0.0;
            if (tickGlitch (stepGlitch, p, ppq, back) && back > 0.0) { laneLag += back * samplesPerQ; laneJump = true; }
        }
        else if (stepChop == chopGlitch)
        {
            const double subQ = stepQ * 0.25;
            const auto si = (juce::int64) std::floor (ppq / subQ + 1.0e-9);
            if (si != subIndex)
            {
                if (subIndex >= 0) { laneLag += subQ * samplesPerQ; laneJump = true; }
                subIndex = si;
            }
        }
        float laneTarget = 1.0f + p.speedDepth * (laneSpeedAt (p, phase) - 1.0f);
        laneTarget = std::clamp (laneTarget, -3.0f, 3.0f);
        const float bendTarget = laneTarget;
        if (stepChop == chopSkip) laneTarget = 2.0f;
        laneSm += (laneTarget - laneSm) * speedCoeff;
        laneLag += 1.0 - (double) laneSm;
        bendLag += 1.0 - (double) (stepChop == chopSkip ? bendTarget : laneSm);
        if (laneLag < 0.0) { laneLag += std::max (stepLen, (double) sizeSamples); laneJump = true; }
        if (bendLag < 0.0) bendLag += std::max (stepLen, (double) sizeSamples);
        // never further back than what has been recorded, or you'd hear the silence before your track started
        const double heardLimit = std::min (maxLag, (double) std::max<juce::int64> (0, wAbs - kLatency));
        if (laneLag > heardLimit) laneLag = heardLimit;
        if (bendLag > heardLimit) bendLag = heardLimit;
        // CATCH UP: once the lane is back at normal speed, a slow-down or a stop drops back in time on the next 1/16
        if (const auto ci = (juce::int64) std::floor (ppq / catchQ + 1.0e-9); ci != lastCatchIdx)
        {
            lastCatchIdx = ci;
            if (p.catchUp && stepChop == chopNone && std::abs (bendTarget - 1.0f) < 0.02f && std::abs (laneSm - 1.0f) < 0.05f && std::abs (laneLag) > 0.5)
            {
                laneLag = bendLag = 0.0;
                laneJump = true;
            }
        }
        if (i == 0 && resyncPending)
        {
            // a new preset or set: back to "now" at once
            resyncPending = false;
            bendLag = 0.0;
            if (std::abs (laneLag) > 0.5) { laneLag = 0.0; laneJump = true; }
        }

        // ---- the head you hear
        float speed = laneSm, glitchRatio = 1.0f;
        GlitchRun* glNow = nullptr;   // the new glitch playing right now, if any
        bool doJump = false;
        float grainSize = sizeSamples;
        if (! anyMove)
        {
            if (wasMoving && std::abs (lag - laneLag) > 1.0) doJump = true;   // a move let go: back to the lane
            lag = laneLag;
            doJump = doJump || laneJump;
            if (stepChop == chopGlitch)
            {
                if (newGlitch)
                {
                    grainSize = std::min (grainSize, (float) (std::min (stepGlitch.sliceQ, stepQ) * samplesPerQ));
                    glitchRatio = stepGlitch.pitch;
                    glNow = &stepGlitch;
                }
                else grainSize = std::min (grainSize, (float) (stepQ * 0.25 * samplesPerQ));
            }
        }
        else
        {
            float target = laneSm;
            if (active[0]) target = -2.5f;
            else if (active[1])
            {
                const float x = (float) std::clamp ((ppq - brakeStartPpq) / brakeQ, 0.0, 1.0);
                target = brakeFrom * std::pow (1.0f - x, 1.6f);
            }
            else if (active[4]) target = -1.0f;
            else if (active[2]) target = 0.5f;
            moveSm += (target - moveSm) * (active[1] && ! active[0] ? 1.0f : moveCoeff);
            speed = moveSm;
            lag += 1.0 - (double) moveSm;
            if (lag < 0.0) { lag += std::max (stepLen, (double) sizeSamples); doJump = true; }
            if (active[3])
            {
                const auto ri = (juce::int64) std::floor (ppq / repeatQ + 1.0e-9);
                if (ri != repeatIndex) { lag += repeatQ * samplesPerQ; repeatIndex = ri; doJump = true; }
            }
            if (active[5] && newGlitch)
            {
                double back = 0.0;
                if (! padGlitch.on) startGlitch (padGlitch, p, ppq, barQ);
                if (tickGlitch (padGlitch, p, ppq, back)) { lag += back * samplesPerQ; doJump = true; }
                glitchRatio = padGlitch.pitch;
                grainSize = std::min (grainSize, (float) (padGlitch.sliceQ * samplesPerQ));
                glNow = &padGlitch;
            }
            else if (active[5])
            {
                const auto gi = (juce::int64) std::floor (ppq / kGlitchMoveQ + 1.0e-9);
                if (gi != moveGlitchIndex)
                {
                    static const float ratios[] = { 1.0f, 1.0f, 2.0f, 0.5f, 1.5f, 0.75f, 1.0f, 2.0f };
                    if (moveGlitchIndex >= 0 && rng.nextUnipolar() < 0.7f) lag += kGlitchMoveQ * samplesPerQ;
                    moveGlitchPitch = ratios[(size_t) ((int) (rng.nextUnipolar() * 8.0f) & 7)];
                    moveGlitchIndex = gi;
                    doJump = true;
                }
                glitchRatio = moveGlitchPitch;
                grainSize = std::min (grainSize, (float) (kGlitchMoveQ * samplesPerQ));
            }
            if (lag > heardLimit) lag = heardLimit;
        }
        wasMoving = anyMove;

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
        float rate = (p.keepKey ? 1.0f : speed) * pitchRatio * glitchRatio;
        if (tapeAmt > 0.0f)
        {
            wowPhase += 0.55 / sr; flutterPhase += 6.5 / sr;
            if (wowPhase >= 1.0) wowPhase -= 1.0;
            if (flutterPhase >= 1.0) flutterPhase -= 1.0;
            rate *= 1.0f + tapeAmt * std::max (0.0f, p.wowScale) * (0.007f * (float) std::sin (kTwoPi * wowPhase) + 0.0025f * (float) std::sin (kTwoPi * flutterPhase));
        }
        rate = std::clamp (rate, -8.0f, 8.0f);
        if (doJump) jump (rate, grainSize, taper, p.scatter);
        spawnCounter += 1.0f;
        if (spawnCounter >= grainSize / (float) kOverlap)
        {
            spawnCounter -= grainSize / (float) kOverlap;
            spawnGrain (rate, grainSize, taper, p.scatter, 0, false);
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
            wl += w * readBuf (0, g.pos);
            wr += w * readBuf (1, g.pos);
            g.pos += g.rate;
            if (++g.age >= g.len || (g.fadeStep < 0.0f && g.fade <= 0.0f)) g.on = false;
        }
        wl *= grainGain; wr *= grainGain;

        // a tape slowing to a stop goes quiet, and a GATE step cuts the sound
        const float tapeTarget = p.keepKey ? 1.0f : clamp01 (std::abs (speed) / 0.12f);
        tapeGain += (tapeTarget - tapeGain) * tapeCoeff;
        const float gateTarget = (! anyMove && stepChop == chopGate) ? 0.0f : 1.0f;
        gateGain += (gateTarget - gateGain) * gateCoeff;
        wl *= tapeGain * gateGain; wr *= tapeGain * gateGain;

        // ---- the new GLITCH's filter jumps and stereo throws (0.5), faded in and out over a few ms
        if (glNow != nullptr || glAmt > 0.0001f)
        {
            glAmt += ((glNow != nullptr ? 1.0f : 0.0f) - glAmt) * gateCoeff;
            if (glNow != nullptr)
            {
                if ((i & 7) == 0) glFilter.set (sr, glNow->freq, 1.6);
                glPanSm += (glNow->pan - glPanSm) * gateCoeff;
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
        else if (! padGlitch.on && ! stepGlitch.on) glFilter.reset();
        if (! active[5]) padGlitch.on = false;
        if (stepChop != chopGlitch) stepGlitch.on = false;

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
        if (filterAmt > 0.0f)
        {
            if ((i & 15) == 0)
            {
                const float dark = speed >= 1.0f ? 0.0f : (speed >= 0.0f ? 1.0f - speed : 0.7f);
                const float target = 18000.0f * std::pow (2.0f, -7.5f * filterAmt * dark);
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
        {
            const float lo0 = toneLp.process (wl, 0), lo1 = toneLp.process (wr, 1);
            wl = lo0 * toneLow + (wl - lo0) * toneHigh;
            wr = lo1 * toneLow + (wr - lo1) * toneHigh;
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
        moveAmt += ((anyMove ? 1.0f : 0.0f) - moveAmt) * moveAmtCoeff;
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
            stepNow = step;
            speedNow = speed;
        }
    }
    fifoWrite.store (fw, std::memory_order_release);

    int act = 0, wait = 0;
    for (int m = 0; m < kNumMoves; ++m) { act |= active[(size_t) m] ? (1 << m) : 0; wait |= waiting[(size_t) m] ? (1 << m) : 0; }
    movesActive = act; movesWaiting = wait;
    lagMs = (float) (lag / sr * 1000.0);
    for (int c = 0; c < 2; ++c) { inPeak[c] = inPk[c]; outPeak[c] = outPk[c]; }
}
} // namespace glis
