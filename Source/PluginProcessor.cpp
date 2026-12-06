#include "PluginProcessor.h"
#include "dsp/Bounce.h"
#include "PluginEditor.h"
#include "Presets.h"
#include "dsp/Modes.h"
#include "legacy/Convert.h"

using namespace glis;

namespace
{
juce::String hz (float v)
{
    return v >= 1000.0f ? juce::String (v / 1000.0f, v >= 9950.0f ? 0 : 1) + " kHz" : juce::String (juce::roundToInt (v)) + " Hz";
}

juce::String formatValue (const ParamDef& d, float v)
{
    if (d.id == "gl_accel") return (v > 0.5f ? "+" : "") + juce::String (juce::roundToInt (v)) + "%";
    if (d.unit == "%")  return juce::String (juce::roundToInt (v)) + "%";
    if (d.unit == "dB") return (v > 0.05f ? "+" : "") + juce::String (v, 1) + " dB";
    if (d.unit == "st") return (v > 0.05f ? "+" : "") + juce::String (v, std::abs (v - std::round (v)) < 0.05f ? 0 : 1) + " st";
    if (d.unit == "ms") return juce::String (juce::roundToInt (v)) + " ms";
    if (d.unit == "Hz" && d.id == "low_keep") return v < 10.0f ? juce::String ("Off") : juce::String (juce::roundToInt (v)) + " Hz";
    if (d.unit == "Hz") return hz (v);
    if (d.unit == "oct") return juce::String (juce::CharPointer_UTF8 ("\xc2\xb1")) + juce::String (v, std::abs (v - std::round (v)) < 0.05f ? 0 : 1) + " oct";
    if (d.unit == "x") return juce::String (v, 1) + "x";
    if (d.unit == "bits") return juce::String (juce::roundToInt (v)) + " bits";
    if (d.unit == "ramp") return v < 0.5f ? juce::String ("Off") : juce::String (juce::roundToInt (v)) + "%";
    if (d.unit == "pitch") return v < 0.5f ? juce::String ("Keep") : juce::String (juce::roundToInt (v)) + "%";
    if (d.unit == "curve")
    {
        if (v < 35.0f) return "Fast " + juce::String (juce::roundToInt (v));
        if (v > 65.0f) return "Late " + juce::String (juce::roundToInt (v));
        return "Even " + juce::String (juce::roundToInt (v));
    }
    if (d.unit == "sweep")
    {
        const float x = std::abs (v - 50.0f) / 50.0f;
        if (x < 0.008f) return "Open";
        if (v < 50.0f) return "LP " + hz ((float) (20000.0 * std::pow (150.0 / 20000.0, (double) x)));
        return "HP " + hz ((float) (20.0 * std::pow (6000.0 / 20.0, (double) x)));
    }
    return juce::String (v, 2);
}

/** A press, not a setting: undo, presets and snapshots leave it alone. */
bool isAction (const std::string& id) { return id.rfind ("fx_", 0) == 0 || id.rfind ("act_", 0) == 0; }
/** Parameters that belong to the session rather than to a sound. */
bool isSession (const std::string& id)
{
    return id == "in_gain" || id == "out_gain" || id == "quantise" || id == "latch" || id == "rec_mode";
}
} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout GlisAudioProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    for (const auto& d : paramDefs())
    {
        const juce::ParameterID id { d.id, d.version };
        switch (d.kind)
        {
            case ParamDef::Float:
            {
                juce::NormalisableRange<float> range (d.min, d.max);
                if (d.centre > 0.0f) range.setSkewForCentre (d.centre);
                auto def = d;
                const bool plainLabel = d.unit == "%" || d.unit == "dB" || d.unit == "ms" || d.unit == "Hz" || d.unit == "st";
                layout.add (std::make_unique<juce::AudioParameterFloat> (id, d.name, range, d.def,
                    juce::AudioParameterFloatAttributes()
                        .withLabel (plainLabel ? juce::String (d.unit) : juce::String())
                        .withStringFromValueFunction ([def] (float v, int) { return formatValue (def, v); })
                        .withAutomatable (d.automatable)));
                break;
            }
            case ParamDef::Bool:
                layout.add (std::make_unique<juce::AudioParameterBool> (id, d.name, d.def > 0.5f,
                    juce::AudioParameterBoolAttributes().withAutomatable (d.automatable)));
                break;
            case ParamDef::Choice:
            {
                juce::StringArray items;
                for (auto& c : d.choices) items.add (c);
                layout.add (std::make_unique<juce::AudioParameterChoice> (id, d.name, items, (int) d.def,
                    juce::AudioParameterChoiceAttributes().withAutomatable (d.automatable)));
                break;
            }
            case ParamDef::Int:
                layout.add (std::make_unique<juce::AudioParameterInt> (id, d.name, (int) d.min, (int) d.max, (int) d.def,
                    juce::AudioParameterIntAttributes().withAutomatable (d.automatable)));
                break;
        }
    }
    return layout;
}

GlisAudioProcessor::GlisAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "GLIS", createLayout())
{
    for (auto& c : ccToParam) c.store (-1);
    for (const auto& d : paramDefs())
    {
        paramMap[d.id] = apvts.getRawParameterValue (d.id);
        auto* param = dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (d.id));
        params.add (param);
        param->addListener (this);
        if (d.id == "act_rec") recIndex = params.size() - 1;
        if (d.id == "act_undo_take") undoTakeIndex = params.size() - 1;
    }
    recOpen.fill (-1.0f);
    ccLast.assign ((size_t) params.size(), 0.0f);
    refreshUserPresets();
    putBlocks ({});
    startTimerHz (30);
}

GlisAudioProcessor::~GlisAudioProcessor()
{
    stopTimer();
    for (auto* param : params) param->removeListener (this);
}

bool GlisAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet();
    const auto out = layouts.getMainOutputChannelSet();
    const bool outOk = out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
    const bool inOk = in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo();
    return outOk && inOk && in.size() <= out.size();
}

void GlisAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate, std::max (32, samplesPerBlock));
    recorder.prepare (sampleRate, Engine::kLatency);
    setLatencySamples (Engine::kLatency);
}

void GlisAudioProcessor::releaseResources() {}

EngineParams GlisAudioProcessor::readParams() const
{
    auto v = [this] (const std::string& id) { return p (id)->load(); };
    auto b = [&v] (const std::string& id) { return v (id) > 0.5f; };
    auto i = [&v] (const std::string& id) { return (int) std::lround (v (id)); };
    auto pc = [&v] (const std::string& id) { return v (id) * 0.01f; };
    EngineParams e;
    e.speedDepth = pc ("speed");
    e.sizeMs = v ("size"); e.smooth = pc ("smooth"); e.scatter = pc ("scatter"); e.pitchSt = v ("pitch");
    e.regrab = pc ("regrab"); e.width = pc ("width"); e.keepKey = b ("keep_key");
    e.tapeOn = b ("tape_on"); e.tapeAmt = pc ("tape_amt");
    e.crushOn = b ("crush_on"); e.crushAmt = pc ("crush_amt");
    e.filterOn = b ("filter_on"); e.filterAmt = pc ("filter_amt");
    e.echoOn = b ("echo_on"); e.echoAmt = pc ("echo_amt");
    e.lowKeepHz = v ("low_keep"); e.duck = v ("duck"); e.tone = v ("tone"); e.mix = pc ("mix");
    e.inGainDb = v ("in_gain"); e.outGainDb = v ("out_gain"); e.sweep = pc ("sweep");

    e.bars = lengthBars (i ("pattern"), i ("long_len"));
    e.catchUp = b ("catch_up"); e.quantise = i ("quantise"); e.latch = b ("latch");
    for (int k = 0; k < kNumFx; ++k) e.padPressed[(size_t) k] = b (fxPadId (k));
    e.recArmed = b ("act_rec");
    e.gridQ = gridCells (i ("seq_grid")) * kCellQ;

    e.stopLen = i ("stop_len"); e.stopCurve = pc ("stop_curve"); e.stopPitch = pc ("stop_pitch"); e.stopStart = i ("stop_start"); e.stopWobble = pc ("stop_wobble");
    e.spinLen = i ("spin_len"); e.spinSpeed = v ("spin_speed"); e.spinCurve = pc ("spin_curve"); e.spinBlur = pc ("spin_blur");
    e.halfSpeed = i ("half_speed"); e.halfKey = b ("half_key"); e.halfGlide = i ("half_glide"); e.halfSmooth = pc ("half_smooth"); e.halfTone = v ("half_tone");
    e.revSlice = i ("rev_slice"); e.revFade = pc ("rev_fade"); e.revPitch = v ("rev_pitch"); e.revTail = pc ("rev_tail");
    e.strAmount = i ("str_amount"); e.strGrainMs = v ("str_grain"); e.strSmear = pc ("str_smear"); e.strSpread = pc ("str_spread");
    e.frzHold = i ("frz_hold"); e.frzSizeMs = v ("frz_size"); e.frzDrift = pc ("frz_drift"); e.frzTone = v ("frz_tone"); e.frzFade = i ("frz_fade");
    e.repSlice = i ("rep_slice"); e.repDecay = pc ("rep_decay"); e.repPitch = v ("rep_pitch"); e.repRamp = pc ("rep_ramp"); e.repGate = pc ("rep_gate");
    e.shfSlice = i ("shf_slice"); e.shfAmount = pc ("shf_amount"); e.shfBack = pc ("shf_back"); e.shfSkip = pc ("shf_skip");
    e.shfSeed = i ("shf_seed"); e.shfLock = b ("shf_lock");
    e.scrMove = i ("scr_move"); e.scrRate = i ("scr_rate"); e.scrDepth = pc ("scr_depth"); e.scrFader = pc ("scr_fader");
    e.glMode = i ("gl_mode"); e.glChaos = pc ("gl_chaos"); e.glRange = v ("gl_range"); e.glRate = i ("gl_rate");
    e.glAccel = pc ("gl_accel"); e.glSpread = pc ("gl_spread"); e.glLo = v ("gl_lo"); e.glHi = v ("gl_hi");
    e.glSeed = i ("gl_seed"); e.glLock = b ("gl_lock");
    e.crBurst = i ("cr_burst"); e.crBits = v ("cr_bits"); e.crRate = v ("cr_rate"); e.crDrive = pc ("cr_drive"); e.crMix = pc ("cr_mix");

    applyMode (e, i ("mode"), { pc ("macro_1"), pc ("macro_2"), pc ("macro_3"), pc ("macro_4") });
    applyBigKnobs (e, pc ("s_bend"), pc ("s_chop"), pc ("s_tape"), pc ("s_dirt"), pc ("s_space"));
    return e;
}

void GlisAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int ins = getMainBusNumInputChannels(), outs = getMainBusNumOutputChannels();
    auto main = getBusBuffer (buffer, false, 0);
    if (ins == 1 && outs > 1) main.copyFrom (1, 0, main, 0, 0, n);
    for (int c = std::max (ins, ins == 1 && outs > 1 ? 2 : ins); c < outs; ++c) main.clear (c, 0, n);

    // MIDI: controller knobs move learned controls
    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        if (! m.isController()) continue;
        const int cc = m.getControllerNumber();
        if (learning.load() && learnTarget.load() >= 0) { learnedCc = cc; continue; }
        const int target = ccToParam[(size_t) juce::jlimit (0, 127, cc)].load();
        if (target >= 0)
        {
            const auto scope = ccFifo.write (1);
            if (scope.blockSize1 > 0) ccQueue[(size_t) scope.startIndex1] = { target, (float) m.getControllerValue() / 127.0f };
            else if (scope.blockSize2 > 0) ccQueue[(size_t) scope.startIndex2] = { target, (float) m.getControllerValue() / 127.0f };
        }
    }
    midi.clear();

    // new blocks from the screen, if the lock is free (otherwise next block)
    if (blocksDirty.load (std::memory_order_acquire))
    {
        const juce::SpinLock::ScopedTryLockType lock (blocksLock);
        if (lock.isLocked())
        {
            blocksAudio = blocksShared;
            blocksDirty.store (false, std::memory_order_release);
        }
    }

    Transport t;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            t.hasHost = wrapperType != wrapperType_Standalone;
            t.playing = pos->getIsPlaying();
            if (auto bpm = pos->getBpm()) t.bpm = *bpm;
            if (auto q = pos->getPpqPosition()) t.ppq = *q; else t.playing = false;
            if (auto sig = pos->getTimeSignature()) { t.numerator = std::max (1, sig->numerator); t.denominator = std::max (1, sig->denominator); }
            if (auto bar = pos->getPpqPositionOfLastBarStart()) { t.hasBarStart = true; t.barStartPpq = *bar; }
        }
    auto e = readParams();
    e.blocks = &blocksAudio;
    engine.process (main, e, t);
    if (main.getNumChannels() > 0)
        recorder.write (main.getReadPointer (0), main.getNumChannels() > 1 ? main.getReadPointer (1) : nullptr, n,
                        engine.patternStartAt, engine.clockJumped, engine.bpm.load(), engine.barsNow,
                        engine.sigNum.load(), engine.sigDen.load(), engine.hostSync.load());
}

juce::Result GlisAudioProcessor::bounceForDrag (juce::File& made)
{
    const auto take = recorder.grab();
    if (take.empty()) return juce::Result::fail ("Nothing to drag yet: play your track through GLIS, then drag.");
    const auto file = glis::bounceFolder().getChildFile (glis::bounceFileName (getPresetName(), take, juce::Time::getCurrentTime()))
                          .getNonexistentSibling (false);
    auto r = glis::writeBounce (take, file);
    if (r.wasOk()) made = file;
    return r;
}

//==============================================================================
void GlisAudioProcessor::setParamPlain (const juce::String& id, float plain)
{
    if (auto* param = apvts.getParameter (id))
    {
        param->beginChangeGesture();
        param->setValueNotifyingHost (param->convertTo0to1 (plain));
        param->endChangeGesture();
    }
}

void GlisAudioProcessor::setParamsAsOne (const std::vector<std::pair<juce::String, float>>& values)
{
    const auto before = captureAll();
    applyingBulk = true;
    for (const auto& [id, val] : values)
        if (auto* raw = apvts.getRawParameterValue (id); raw != nullptr && std::abs (raw->load() - val) > 1.0e-6f) setParamPlain (id, val);
    applyingBulk = false;
    pushUndo (before);
}

void GlisAudioProcessor::beginEdit()
{
    if (gestureDepth++ == 0) gestureStart = captureAll();
}

void GlisAudioProcessor::endEdit()
{
    if (gestureDepth > 0 && --gestureDepth == 0) pushUndo (std::move (gestureStart));
}

//==============================================================================
// Blocks
void GlisAudioProcessor::putBlocks (const Blocks& b)
{
    blocksMsg = b;
    apvts.state.setProperty ("blocks", juce::String (b.toString()), nullptr);
    {
        const juce::SpinLock::ScopedLockType lock (blocksLock);
        blocksShared = b;
    }
    blocksDirty.store (true, std::memory_order_release);
}

void GlisAudioProcessor::setBlocks (const Blocks& b)
{
    if (b == blocksMsg) return;
    if (gestureDepth > 0) { putBlocks (b); return; }
    const auto before = captureAll();
    putBlocks (b);
    pushUndo (before);
}

void GlisAudioProcessor::clearBlocks()
{
    auto b = blocksMsg;
    for (int r = 0; r < kNumFx; ++r) b.clearRow (r);
    setBlocks (b);
}

void GlisAudioProcessor::toggleRowMute (int row)
{
    auto b = blocksMsg;
    b.setMuted (row, ! b.isMuted (row));
    setBlocks (b);
}

//==============================================================================
// Pads
void GlisAudioProcessor::rollGlitch()
{
    const int s = (int) std::lround (getPlain ("gl_seed"));
    int n = s;
    while (n == s) n = 1 + random.nextInt (999);
    setParamsAsOne ({ { "gl_seed", (float) n }, { "gl_lock", 1.0f } });
}

void GlisAudioProcessor::rollShuffle()
{
    const int s = (int) std::lround (getPlain ("shf_seed"));
    int n = s;
    while (n == s) n = 1 + random.nextInt (999);
    setParamsAsOne ({ { "shf_seed", (float) n }, { "shf_lock", 1.0f } });
}

void GlisAudioProcessor::padPress (int fx, bool down)
{
    if (fx < 0 || fx >= kNumFx) return;
    const juce::String id (fxPadId (fx));
    if (p ("latch")->load() > 0.5f)
    {
        if (down) setParamPlain (id, p (fxPadId (fx))->load() > 0.5f ? 0.0f : 1.0f);
        return;
    }
    // held: one touch from press to let go, so a host recording automation writes the whole hold
    auto* param = apvts.getParameter (id);
    if (param == nullptr) return;
    if (down)
    {
        if (padTouching[(size_t) fx]) param->endChangeGesture();
        param->beginChangeGesture();
        padTouching[(size_t) fx] = true;
        param->setValueNotifyingHost (1.0f);
    }
    else
    {
        if (! padTouching[(size_t) fx]) param->beginChangeGesture();
        param->setValueNotifyingHost (0.0f);
        param->endChangeGesture();
        padTouching[(size_t) fx] = false;
    }
}

void GlisAudioProcessor::timerCallback()
{
    // a knob turned while a control waits for one: tie them together
    if (const int cc = learnedCc.exchange (-1); cc >= 0)
    {
        const int target = learnTarget.exchange (-1);
        if (target >= 0)
        {
            for (auto& c : ccToParam) if (c.load() == target) c.store (-1);   // one knob per control
            ccToParam[(size_t) cc].store (target);
            saveMidiMap();
        }
    }

    // knob moves from the audio thread
    const auto scope = ccFifo.read (ccFifo.getNumReady());
    auto apply = [this] (int start, int size)
    {
        for (int k = start; k < start + size; ++k)
        {
            const auto mv = ccQueue[(size_t) k];
            if (mv.param < 0 || mv.param >= params.size()) continue;
            // REC and UNDO TAKE are buttons: a press (the knob going up past half way) does them once
            if (mv.param == recIndex || mv.param == undoTakeIndex)
            {
                const bool pressed = mv.value >= 0.5f && ccLast[(size_t) mv.param] < 0.5f;
                ccLast[(size_t) mv.param] = mv.value;
                if (pressed) { if (mv.param == recIndex) toggleRec(); else undoTake(); }
                continue;
            }
            params[mv.param]->setValueNotifyingHost (mv.value);
        }
    };
    apply (scope.startIndex1, scope.blockSize1);
    apply (scope.startIndex2, scope.blockSize2);

    pollRecording();
    // UNDO TAKE pressed from the host (a DAW's own MIDI map): do it once, and let the button go again
    if (undoTakeIndex >= 0 && params[undoTakeIndex]->getValue() > 0.5f)
    {
        params[undoTakeIndex]->setValueNotifyingHost (0.0f);
        undoTake();
    }
}

//==============================================================================
// REC
void GlisAudioProcessor::toggleRec()
{
    setParamPlain ("act_rec", isRecArmed() ? 0.0f : 1.0f);
}

void GlisAudioProcessor::finishPass()
{
    if (! recInPass) return;
    if (blocksMsg != passBefore)
    {
        takes.push_back ({ passBefore, blocksMsg });
        if (takes.size() > 64) takes.erase (takes.begin());
        // one undo step per pass; the settings stay as they are now
        pushUndo ({ captureValues(), passBefore.toString() });
    }
    passBefore = blocksMsg;
}

void GlisAudioProcessor::forgetTakes()
{
    takes.clear();
    passBefore = blocksMsg;
    recOpen.fill (-1.0f);
    recTouched.fill (false);
}

void GlisAudioProcessor::commitRec (int row, float from, float to, int cells)
{
    const int g = gridCells ((int) std::lround (getPlain ("seq_grid")));
    const int end = std::clamp (cells, 1, kCells);
    int s = (int) std::lround (from / (float) g) * g;
    int e = (int) std::lround (to / (float) g) * g;
    s = std::clamp (s, 0, end - 1);
    e = std::min (e, end);
    if (e <= s) e = std::min (s + g, end);
    if (e <= s) return;
    auto b = blocksMsg;
    b.mergeBlock (row, s, e - s);
    putBlocks (b);
}

void GlisAudioProcessor::pollRecording()
{
    std::array<glis::Engine::RecEvent, 256> evs;
    for (int guard = 0; guard < 64; ++guard)
    {
        const int n = engine.readRecEvents (evs.data(), (int) evs.size());
        if (n == 0) break;
        for (int k = 0; k < n; ++k)
        {
            const auto& ev = evs[(size_t) k];
            const bool rowOk = ev.row >= 0 && ev.row < kNumFx;
            switch (ev.type)
            {
                case glis::Engine::recPass:
                    finishPass();
                    passBefore = blocksMsg;
                    recTouched.fill (false);
                    recOpen.fill (-1.0f);
                    recInPass = true;
                    ++recPassNo;
                    break;
                case glis::Engine::recDown:
                    if (! recInPass || ! rowOk) break;
                    if (getPlain ("rec_mode") > 0.5f && ! recTouched[(size_t) ev.row])
                    {
                        // REPLACE: the first press on a row in a pass clears that row across the pattern
                        auto b = blocksMsg;
                        b.eraseRange (ev.row, 0, std::clamp (ev.cells, 1, kCells));
                        putBlocks (b);
                    }
                    recTouched[(size_t) ev.row] = true;
                    recOpen[(size_t) ev.row] = ev.cell;
                    break;
                case glis::Engine::recUp:
                    if (! recInPass || ! rowOk || recOpen[(size_t) ev.row] < 0.0f) break;
                    commitRec (ev.row, recOpen[(size_t) ev.row], ev.cell, ev.cells);
                    recOpen[(size_t) ev.row] = -1.0f;
                    break;
                case glis::Engine::recEnd:
                    finishPass();
                    recInPass = false;
                    recPassNo = 0;
                    recOpen.fill (-1.0f);
                    recTouched.fill (false);
                    break;
                default: break;
            }
        }
    }
}

void GlisAudioProcessor::undoTake()
{
    if (recInPass && blocksMsg != passBefore)
    {
        // the pass you're in: back to how it started (a pad you're still holding starts again on your next press)
        auto b = passBefore;
        b.muted = blocksMsg.muted;
        putBlocks (b);
        passBefore = blocksMsg;
        recOpen.fill (-1.0f);
        recTouched.fill (false);
        return;
    }
    while (! takes.empty())
    {
        const auto t = takes.back();
        takes.pop_back();
        const auto r = Blocks::revert (blocksMsg, t.before, t.after);
        if (r != blocksMsg)
        {
            setBlocks (r);
            if (recInPass) passBefore = blocksMsg;
            return;
        }
    }
}

//==============================================================================
// MIDI learn
void GlisAudioProcessor::setLearning (bool on)
{
    learning = on;
    if (! on) learnTarget = -1;
}

void GlisAudioProcessor::learnFor (const juce::String& paramId)
{
    const auto& defs = paramDefs();
    for (int i = 0; i < (int) defs.size(); ++i)
        if (paramId == juce::String (defs[(size_t) i].id)) { learning = true; learnTarget = i; return; }
}

void GlisAudioProcessor::forget (const juce::String& paramId)
{
    const auto& defs = paramDefs();
    for (int i = 0; i < (int) defs.size(); ++i)
        if (paramId == juce::String (defs[(size_t) i].id))
            for (auto& c : ccToParam) if (c.load() == i) c.store (-1);
    saveMidiMap();
}

void GlisAudioProcessor::clearMidiMap()
{
    for (auto& c : ccToParam) c.store (-1);
    saveMidiMap();
}

int GlisAudioProcessor::ccFor (const juce::String& paramId) const
{
    const auto& defs = paramDefs();
    for (int cc = 0; cc < 128; ++cc)
    {
        const int t = ccToParam[(size_t) cc].load();
        if (t >= 0 && t < (int) defs.size() && paramId == juce::String (defs[(size_t) t].id)) return cc;
    }
    return -1;
}

void GlisAudioProcessor::saveMidiMap()
{
    auto map = apvts.state.getChildWithName ("MIDIMAP");
    if (map.isValid()) apvts.state.removeChild (map, nullptr);
    juce::ValueTree m ("MIDIMAP");
    const auto& defs = paramDefs();
    for (int cc = 0; cc < 128; ++cc)
    {
        const int t = ccToParam[(size_t) cc].load();
        if (t < 0 || t >= (int) defs.size()) continue;
        juce::ValueTree e ("CC");
        e.setProperty ("cc", cc, nullptr);
        e.setProperty ("param", juce::String (defs[(size_t) t].id), nullptr);
        m.appendChild (e, nullptr);
    }
    apvts.state.appendChild (m, nullptr);
}

void GlisAudioProcessor::loadMidiMap()
{
    for (auto& c : ccToParam) c.store (-1);
    const auto m = apvts.state.getChildWithName ("MIDIMAP");
    const auto& defs = paramDefs();
    for (auto e : m)
    {
        const int cc = (int) e.getProperty ("cc", -1);
        const auto id = e.getProperty ("param").toString();
        if (cc < 0 || cc > 127) continue;
        for (int i = 0; i < (int) defs.size(); ++i)
            if (id == juce::String (defs[(size_t) i].id)) ccToParam[(size_t) cc].store (i);
    }
}

//==============================================================================
// Undo and redo keep whole sounds (settings and blocks), so one step puts back a knob move, a painted block,
// a preset, RANDOMISE or a snapshot.
GlisAudioProcessor::Values GlisAudioProcessor::captureValues() const
{
    Values v;
    v.reserve (paramDefs().size());
    for (const auto& d : paramDefs()) v.push_back (p (d.id)->load());
    return v;
}

void GlisAudioProcessor::applyValues (const Values& v, bool keepSession)
{
    const auto& defs = paramDefs();
    if (v.size() != defs.size()) return;
    applyingBulk = true;
    for (size_t i = 0; i < defs.size(); ++i)
    {
        const auto& d = defs[i];
        if (isAction (d.id) || (keepSession && isSession (d.id))) continue;
        if (std::abs (p (d.id)->load() - v[i]) > 1.0e-6f) setParamPlain (d.id, v[i]);
    }
    applyingBulk = false;
}

void GlisAudioProcessor::applyAll (const Snap& s, bool keepSession)
{
    applyValues (s.values, keepSession);
    putBlocks (Blocks::fromString (s.blocks));
}

void GlisAudioProcessor::applyPresetValues (const Pairs& given, const std::string& blocks)
{
    Values v;
    for (const auto& d : paramDefs())
    {
        float x = d.def;
        for (const auto& [id, val] : given) if (id == d.id) x = val;
        v.push_back (x);
    }
    applyValues (v, true);
    putBlocks (Blocks::fromString (blocks));
    engine.resync();
}

void GlisAudioProcessor::pushUndo (Snap before, juce::String beforeName)
{
    if (before == captureAll()) return;
    undoStack.push_back ({ std::move (before), beforeName.isNotEmpty() ? beforeName : getPresetName() });
    if (undoStack.size() > 64) undoStack.erase (undoStack.begin());
    redoStack.clear();
}

void GlisAudioProcessor::parameterGestureChanged (int index, bool starting)
{
    if (applyingBulk || ! juce::MessageManager::existsAndIsCurrentThread()) return;
    const auto& defs = paramDefs();
    if (index < 0 || index >= (int) defs.size()) return;
    // in MIDI learn, touching a control picks it as the one the next knob will move
    if (starting && learning.load()) learnTarget = index;
    if (isAction (defs[(size_t) index].id)) return;
    if (starting)
    {
        if (gestureDepth++ == 0) gestureStart = captureAll();
    }
    else if (gestureDepth > 0 && --gestureDepth == 0)
        pushUndo (std::move (gestureStart));
}

void GlisAudioProcessor::undo()
{
    if (undoStack.empty()) return;
    redoStack.push_back ({ captureAll(), getPresetName() });
    auto e = std::move (undoStack.back());
    undoStack.pop_back();
    applyAll (e.snap, false);
    apvts.state.setProperty ("presetName", e.name, nullptr);
    if (recInPass) { passBefore = blocksMsg; recOpen.fill (-1.0f); }
}

void GlisAudioProcessor::redo()
{
    if (redoStack.empty()) return;
    undoStack.push_back ({ captureAll(), getPresetName() });
    auto e = std::move (redoStack.back());
    redoStack.pop_back();
    applyAll (e.snap, false);
    apvts.state.setProperty ("presetName", e.name, nullptr);
    if (recInPass) { passBefore = blocksMsg; recOpen.fill (-1.0f); }
}

//==============================================================================
juce::File GlisAudioProcessor::presetFolder()
{
   #if JUCE_MAC
    return juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Library/Audio/Presets/McEastlandAudio/GLIS");
   #else
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("McEastlandAudio/GLIS/Presets");
   #endif
}

void GlisAudioProcessor::refreshUserPresets()
{
    presets.clear();
    const auto& f = factoryPresets();
    for (int i = 0; i < (int) f.size(); ++i)
        presets.push_back ({ f[(size_t) i].name, f[(size_t) i].category, f[(size_t) i].tag, i, {} });
    auto files = presetFolder().findChildFiles (juce::File::findFiles, false, "*.glispreset");
    files.sort();
    for (const auto& file : files)
        if (auto xml = juce::XmlDocument::parse (file))
            presets.push_back ({ xml->getStringAttribute ("name", file.getFileNameWithoutExtension()), "YOURS",
                                 xml->getStringAttribute ("tag", "YOUR PRESET"), -1, file });
}

int GlisAudioProcessor::getPresetIndex() const
{
    const auto name = getPresetName();
    for (int i = 0; i < (int) presets.size(); ++i) if (presets[(size_t) i].name == name) return i;
    return -1;
}

juce::String GlisAudioProcessor::getPresetTag() const
{
    const int i = getPresetIndex();
    if (i >= 0) return presets[(size_t) i].tag;
    return getPresetName().startsWith ("RANDOM") ? "ROLLED THE DICE" : "EDITED";
}

void GlisAudioProcessor::loadPreset (int index)
{
    if (index < 0 || index >= (int) presets.size()) return;
    const auto& pr = presets[(size_t) index];
    const auto before = captureAll();
    const auto beforeName = getPresetName();
    if (pr.factoryIndex >= 0)
    {
        const auto& f = factoryPresets()[(size_t) pr.factoryIndex];
        applyPresetValues (f.values, f.blocks);
    }
    else if (auto xml = juce::XmlDocument::parse (pr.file))
    {
        Pairs vals;
        legacy::Values old;
        for (auto* e : xml->getChildWithTagNameIterator ("PARAM"))
        {
            const auto id = e->getStringAttribute ("id").toStdString();
            const float x = (float) e->getDoubleAttribute ("value");
            old[id] = x;
            if (! legacy::isLegacyId (id)) vals.emplace_back (id, x);
        }
        std::string blocks = xml->getStringAttribute ("blocks").toStdString();
        if (legacy::isOld (old))
        {
            // a preset you saved before 0.6: its lane and chops become blocks
            auto c = legacy::convert (old);
            for (const auto& [id, x] : c.params)
            {
                bool found = false;
                for (auto& [k, y] : vals) if (k == id) { y = x; found = true; }
                if (! found) vals.emplace_back (id, x);
            }
            blocks = c.blocks.toString();
        }
        applyPresetValues (vals, blocks);
    }
    apvts.state.setProperty ("presetName", pr.name, nullptr);
    pushUndo (before, beforeName);
    forgetTakes();
}

void GlisAudioProcessor::stepPreset (int delta)
{
    if (presets.empty()) return;
    const int n = (int) presets.size();
    int i = getPresetIndex();
    i = i < 0 ? (delta > 0 ? 0 : n - 1) : ((i + delta) % n + n) % n;
    loadPreset (i);
}

juce::String GlisAudioProcessor::saveUserPreset (const juce::String& rawName)
{
    const auto name = rawName.trim();
    if (name.isEmpty()) return "Give the preset a name first.";
    const auto folder = presetFolder();
    if (! folder.createDirectory()) return "Couldn't create the preset folder " + folder.getFullPathName();
    juce::XmlElement xml ("GlisPreset");
    xml.setAttribute ("name", name);
    xml.setAttribute ("tag", "YOUR PRESET");
    xml.setAttribute ("version", JucePlugin_VersionString);
    xml.setAttribute ("blocks", juce::String (blocksMsg.toString()));
    for (const auto& d : paramDefs())
    {
        if (isAction (d.id) || isSession (d.id)) continue;
        auto* e = xml.createNewChildElement ("PARAM");
        e->setAttribute ("id", juce::String (d.id));
        e->setAttribute ("value", (double) p (d.id)->load());
    }
    const auto file = folder.getChildFile (juce::File::createLegalFileName (name) + ".glispreset");
    if (! xml.writeTo (file)) return "Couldn't write " + file.getFullPathName();
    refreshUserPresets();
    apvts.state.setProperty ("presetName", name, nullptr);
    return {};
}

//==============================================================================
// RANDOMISE: a fresh set of moves that still grooves. Locked parts stay as they are.
glis::Blocks GlisAudioProcessor::randomBlocks()
{
    // two to four blocks, mostly towards the end of the pattern where fills live
    auto& r = random;
    auto chance = [&r] (float c) { return r.nextFloat() < c; };
    auto pick = [&r] (int count) { return r.nextInt (count); };
    Blocks b;
    const int bars = lengthBars ((int) std::lround (getPlain ("pattern")), (int) std::lround (getPlain ("long_len")));
    const int sixteenths = std::min (kCells / 2, bars * 16);
    const int count = 2 + pick (3);
    static const int weights[] = { 3, 2, 2, 2, 1, 1, 3, 2, 2, 3, 1 };
    int total = 0;
    for (int w : weights) total += w;
    for (int k = 0; k < count; ++k)
    {
        int x = pick (total), fx = 0;
        while (x >= weights[fx]) { x -= weights[fx]; ++fx; }
        static const int lens[] = { 1, 2, 2, 4, 4, 4, 8 };
        const int len = std::min (sixteenths, lens[pick (7)]);
        const int slots = std::max (1, sixteenths / len);
        const int slot = chance (0.7f) ? slots / 2 + pick (std::max (1, slots - slots / 2)) : pick (slots);
        b.addBlock (fx, slot * len * 2, len * 2);
    }
    b.muted = blocksMsg.muted;
    return b;
}

void GlisAudioProcessor::newBlocks()
{
    setBlocks (randomBlocks());
}

void GlisAudioProcessor::randomise()
{
    const auto before = captureAll();
    const auto beforeName = getPresetName();
    auto& r = random;
    auto uni = [&r] (float lo, float hi) { return lo + (hi - lo) * r.nextFloat(); };
    auto chance = [&r] (float c) { return r.nextFloat() < c; };
    auto pick = [&r] (int count) { return r.nextInt (count); };
    std::vector<std::pair<std::string, float>> v;

    if (! isLocked (0)) putBlocks (randomBlocks());
    if (! isLocked (1))
    {
        v.push_back ({ "stop_len", (float) pick (4) }); v.push_back ({ "stop_curve", uni (20, 90) });
        v.push_back ({ "spin_speed", uni (1.5f, 4.0f) }); v.push_back ({ "spin_blur", uni (0, 60) });
        v.push_back ({ "half_speed", (float) pick (4) }); v.push_back ({ "half_key", chance (0.25f) ? 1.0f : 0.0f });
        v.push_back ({ "rev_slice", (float) (1 + pick (4)) }); v.push_back ({ "rev_tail", uni (0, 60) });
        v.push_back ({ "str_amount", (float) pick (4) }); v.push_back ({ "str_smear", uni (20, 90) });
        v.push_back ({ "frz_hold", (float) pick (2) });
        v.push_back ({ "rep_slice", (float) (1 + pick (3)) }); v.push_back ({ "rep_ramp", chance (0.4f) ? uni (20, 70) : 0.0f });
        v.push_back ({ "rep_decay", uni (0, 50) }); v.push_back ({ "rep_pitch", chance (0.25f) ? (float) (pick (5) - 2) : 0.0f });
        v.push_back ({ "shf_amount", uni (25, 80) }); v.push_back ({ "shf_back", uni (0, 50) }); v.push_back ({ "shf_seed", (float) (1 + pick (999)) });
        v.push_back ({ "scr_move", (float) pick (3) }); v.push_back ({ "scr_rate", (float) (1 + pick (2)) });
        v.push_back ({ "gl_mode", (float) pick (4) }); v.push_back ({ "gl_chaos", uni (40, 95) }); v.push_back ({ "gl_seed", (float) (1 + pick (999)) });
        v.push_back ({ "cr_bits", uni (3, 9) }); v.push_back ({ "cr_burst", (float) pick (4) });
    }
    if (! isLocked (2))
    {
        for (const char* k : { "s_bend", "s_chop", "s_tape", "s_dirt", "s_space" }) v.push_back ({ k, chance (0.35f) ? 50.0f : uni (25, 80) });
        v.push_back ({ "mode", chance (0.35f) ? 0.0f : (float) (1 + pick (7)) });
        for (const char* k : { "macro_1", "macro_2", "macro_3", "macro_4" }) v.push_back ({ k, uni (25, 75) });
    }

    applyingBulk = true;
    for (const auto& [id, val] : v)
        if (std::abs (p (id)->load() - val) > 1.0e-6f) setParamPlain (id, val);
    applyingBulk = false;
    apvts.state.setProperty ("presetName", "RANDOM", nullptr);
    pushUndo (before, beforeName);
}

//==============================================================================
// Snapshots: four complete sounds you can flip between. The active one follows your edits.
juce::ValueTree GlisAudioProcessor::snapshotTree (int i, bool create)
{
    auto snaps = apvts.state.getChildWithName ("SNAPSHOTS");
    if (! snaps.isValid())
    {
        if (! create) return {};
        snaps = juce::ValueTree ("SNAPSHOTS");
        apvts.state.appendChild (snaps, nullptr);
    }
    for (auto c : snaps) if ((int) c.getProperty ("slot", -1) == i) return c;
    if (! create) return {};
    juce::ValueTree c ("SNAP");
    c.setProperty ("slot", i, nullptr);
    snaps.appendChild (c, nullptr);
    return c;
}

bool GlisAudioProcessor::snapshotHasData (int i) const
{
    return const_cast<GlisAudioProcessor*> (this)->snapshotTree (i, false).isValid();
}

static void storeSnapshot (juce::ValueTree t, int slot, const std::vector<float>& v, const std::string& blocks, const juce::String& presetName)
{
    t.removeAllProperties (nullptr);
    t.setProperty ("slot", slot, nullptr);
    const auto& defs = paramDefs();
    for (size_t i = 0; i < defs.size(); ++i) t.setProperty (juce::Identifier (defs[i].id), v[i], nullptr);
    t.setProperty ("blocks", juce::String (blocks), nullptr);
    t.setProperty ("presetName", presetName, nullptr);
}

void GlisAudioProcessor::selectSnapshot (int i)
{
    i = juce::jlimit (0, 3, i);
    const int cur = getActiveSnapshot();
    if (i == cur) return;
    const auto now = captureAll();
    const auto nowName = getPresetName();
    storeSnapshot (snapshotTree (cur, true), cur, now.values, now.blocks, nowName);
    auto t = snapshotTree (i, false);
    apvts.state.setProperty ("snapshot", i, nullptr);
    if (! t.isValid()) return;   // an empty snapshot starts as a copy of what you have now
    Snap s = now;
    const auto& defs = paramDefs();
    for (size_t k = 0; k < defs.size(); ++k)
        if (t.hasProperty (juce::Identifier (defs[k].id))) s.values[k] = (float) t.getProperty (juce::Identifier (defs[k].id));
    if (t.hasProperty ("blocks")) s.blocks = t.getProperty ("blocks").toString().toStdString();
    applyAll (s, true);
    apvts.state.setProperty ("presetName", t.getProperty ("presetName", nowName), nullptr);
    pushUndo (now, nowName);
    forgetTakes();
}

void GlisAudioProcessor::copySnapshotTo (int i)
{
    i = juce::jlimit (0, 3, i);
    const auto now = captureAll();
    storeSnapshot (snapshotTree (i, true), i, now.values, now.blocks, getPresetName());
}

//==============================================================================
void GlisAudioProcessor::convertOldState (juce::ValueTree& tree)
{
    legacy::Values old;
    for (auto c : tree)
        if (c.hasType ("PARAM")) old[c.getProperty ("id").toString().toStdString()] = (float) c.getProperty ("value");
    if (! legacy::isOld (old)) return;

    auto c = legacy::convert (old);
    for (const auto& [id, x] : c.params)
    {
        auto child = tree.getChildWithProperty ("id", juce::String (id));
        if (! child.isValid())
        {
            child = juce::ValueTree ("PARAM");
            child.setProperty ("id", juce::String (id), nullptr);
            tree.appendChild (child, nullptr);
        }
        child.setProperty ("value", x, nullptr);
    }
    // the old settings go, so the set is never turned into blocks twice
    for (int k = tree.getNumChildren(); --k >= 0;)
    {
        auto ch = tree.getChild (k);
        if (ch.hasType ("PARAM") && legacy::isLegacyId (ch.getProperty ("id").toString().toStdString())) tree.removeChild (k, nullptr);
    }
    tree.setProperty ("blocks", juce::String (c.blocks.toString()), nullptr);
    tree.removeProperty ("view", nullptr);
    tree.removeProperty ("shape", nullptr);
    tree.setProperty ("convertedFrom", tree.getProperty ("pluginVersion", "0.5 or older"), nullptr);

    // the snapshots too
    auto snaps = tree.getChildWithName ("SNAPSHOTS");
    for (auto s : snaps)
    {
        legacy::Values sv;
        for (int k = 0; k < s.getNumProperties(); ++k)
        {
            const auto name = s.getPropertyName (k);
            sv[name.toString().toStdString()] = (float) s.getProperty (name);
        }
        if (! legacy::isOld (sv)) continue;
        auto sc = legacy::convert (sv);
        for (const auto& [id, x] : sc.params) s.setProperty (juce::Identifier (id), x, nullptr);
        for (int k = s.getNumProperties(); --k >= 0;)
        {
            const auto name = s.getPropertyName (k);
            if (legacy::isLegacyId (name.toString().toStdString())) s.removeProperty (name, nullptr);
        }
        s.setProperty ("blocks", juce::String (sc.blocks.toString()), nullptr);
    }
}

void GlisAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("pluginVersion", JucePlugin_VersionString, nullptr);
    state.setProperty ("blocks", juce::String (blocksMsg.toString()), nullptr);
    // the pads are moments, so a session opens with none held
    for (auto c : state)
        if (c.hasType ("PARAM") && isAction (c.getProperty ("id").toString().toStdString()))
            c.setProperty ("value", 0.0f, nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, destData);
}

void GlisAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto tree = juce::ValueTree::fromXml (*xml);
            convertOldState (tree);
            for (auto c : tree)
                if (c.hasType ("PARAM") && isAction (c.getProperty ("id").toString().toStdString()))
                    c.setProperty ("value", 0.0f, nullptr);
            apvts.replaceState (tree);
            putBlocks (Blocks::fromString (apvts.state.getProperty ("blocks", "").toString().toStdString()));
            undoStack.clear(); redoStack.clear();
            forgetTakes();
            loadMidiMap();
            engine.resync();
        }
}

juce::AudioProcessorEditor* GlisAudioProcessor::createEditor() { return new GlisAudioProcessorEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new GlisAudioProcessor(); }
