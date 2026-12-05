#include "PluginProcessor.h"
#include "dsp/Bounce.h"
#include "PluginEditor.h"
#include "Presets.h"
#include "dsp/Modes.h"
#include "Shapes.h"

using namespace glis;

namespace
{
/** How closely SHAPES and RANDOMISE keep their curves when they turn into nodes (in speed: 0.03 = 3%). */
constexpr float kShapeFit = 0.03f;
}

namespace
{
juce::String formatValue (const ParamDef& d, float v)
{
    if (d.unit == "%")  return juce::String (juce::roundToInt (v)) + "%";
    if (d.unit == "dB") return (v > 0.05f ? "+" : "") + juce::String (v, 1) + " dB";
    if (d.unit == "st") return (v > 0.05f ? "+" : "") + juce::String (v, std::abs (v - std::round (v)) < 0.05f ? 0 : 1) + " st";
    if (d.unit == "ms") return juce::String (juce::roundToInt (v)) + " ms";
    if (d.unit == "Hz" && d.id.rfind ("gl_", 0) == 0)
        return v >= 1000.0f ? juce::String (v / 1000.0f, v >= 9950.0f ? 0 : 1) + " kHz" : juce::String (juce::roundToInt (v)) + " Hz";
    if (d.unit == "Hz") return v < 10.0f ? juce::String ("Off") : juce::String (juce::roundToInt (v)) + " Hz";
    if (d.unit == "oct") return juce::String (juce::CharPointer_UTF8 ("\xc2\xb1")) + juce::String (v, std::abs (v - std::round (v)) < 0.05f ? 0 : 1) + " oct";
    if (d.unit == "%" && d.id == "gl_accel") return (v > 0.5f ? "+" : "") + juce::String (juce::roundToInt (v)) + "%";
    if (d.unit == "lane")
    {
        const float s = laneToSpeed (v);
        if (std::abs (s) < 0.02f) return "STOP";
        if (s < 0.0f) return "REV " + juce::String (-s, 2) + "x";
        return juce::String (s, 2) + "x";
    }
    return juce::String (v, 2);
}

/** A press, not a setting: undo, presets and snapshots leave it alone. */
bool isAction (const std::string& id) { return id.rfind ("mv_", 0) == 0; }
/** Parameters that belong to the session rather than to a sound. */
bool isSession (const std::string& id)
{
    // 0.5: the pads' own settings (HOLD and the glitch) belong to how you play, so presets leave them alone
    return id == "in_gain" || id == "out_gain" || id == "move_key" || id == "quantise" || id == "latch"
        || id.rfind ("hold_", 0) == 0 || id.rfind ("gl_", 0) == 0;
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
                layout.add (std::make_unique<juce::AudioParameterFloat> (id, d.name, range, d.def,
                    juce::AudioParameterFloatAttributes()
                        .withLabel (d.unit == "lane" ? juce::String() : juce::String (d.unit))
                        .withStringFromValueFunction ([def] (float v, int) { return formatValue (def, v); })
                        .withAutomatable (d.automatable)));
                break;
            }
            case ParamDef::Bool:
                layout.add (std::make_unique<juce::AudioParameterBool> (id, d.name, d.def > 0.5f));
                break;
            case ParamDef::Choice:
            {
                juce::StringArray items;
                for (auto& c : d.choices) items.add (c);
                layout.add (std::make_unique<juce::AudioParameterChoice> (id, d.name, items, (int) d.def));
                break;
            }
            case ParamDef::Int:
            {
                const bool isKey = d.id == "move_key";
                layout.add (std::make_unique<juce::AudioParameterInt> (id, d.name, (int) d.min, (int) d.max, (int) d.def,
                    juce::AudioParameterIntAttributes().withStringFromValueFunction ([isKey] (int v, int)
                    {
                        return isKey ? juce::String (noteName (v)) : juce::String (v);
                    }).withAutomatable (d.automatable)));
                break;
            }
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
    }
    refreshUserPresets();
    // a new GLIS starts on the 1/16 grid with CATCH UP on. Sessions and presets saved before 0.3 don't
    // have these, so they load with the defaults (AUTO, CATCH UP off) and play exactly as they did.
    // 0.5: a new GLIS opens in SIMPLE, with 64 chop steps, the new GLITCH and HOLD lengths on the pads.
    // Sets made before 0.5 have none of these, so they open in FULL and play exactly as they did.
    for (const auto& [id, val] : { std::pair<const char*, float> { "grid", 3.0f }, { "catch_up", 1.0f }, { "chop_len", 1.0f },
                                   { "gl_mode", 1.0f }, { "hold_spin", 4.0f }, { "hold_brake", 4.0f }, { "hold_half", 6.0f },
                                   { "hold_repeat", 2.0f }, { "hold_reverse", 5.0f } })
        if (auto* param = apvts.getParameter (id)) param->setValueNotifyingHost (param->convertTo0to1 (val));
    apvts.state.setProperty ("view", "simple", nullptr);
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
    EngineParams e;
    e.speedDepth = v ("speed") * 0.01f;
    e.sizeMs = v ("size"); e.smooth = v ("smooth") * 0.01f; e.scatter = v ("scatter") * 0.01f; e.pitchSt = v ("pitch");
    e.regrab = v ("regrab") * 0.01f; e.width = v ("width") * 0.01f;
    e.pattern = i ("pattern"); e.bars = lengthBars (e.pattern, i ("long_len")); e.glide = b ("glide"); e.keepKey = b ("keep_key");
    e.grid = i ("grid"); e.catchUp = b ("catch_up");
    e.quantise = i ("quantise"); e.latch = b ("latch"); e.moveKey = i ("move_key");
    for (int m = 0; m < kNumMoves; ++m) e.movePressed[(size_t) m] = b (moveId (m));
    e.tapeOn = b ("tape_on"); e.tapeAmt = v ("tape_amt") * 0.01f;
    e.crushOn = b ("crush_on"); e.crushAmt = v ("crush_amt") * 0.01f;
    e.filterOn = b ("filter_on"); e.filterAmt = v ("filter_amt") * 0.01f;
    e.echoOn = b ("echo_on"); e.echoAmt = v ("echo_amt") * 0.01f;
    e.lowKeepHz = v ("low_keep"); e.duck = v ("duck"); e.tone = v ("tone"); e.mix = v ("mix") * 0.01f;
    e.inGainDb = v ("in_gain"); e.outGainDb = v ("out_gain");
    for (int k = 0; k < kNumPoints; ++k) e.lane[(size_t) k] = v (laneId (k));
    e.nodes.n = i ("nodes");
    for (int k = 0; k < e.nodes.n; ++k)
    {
        e.nodes.t[(size_t) k] = v (nodeId ('t', k));
        e.nodes.u[(size_t) k] = v (nodeId ('u', k));
        e.nodes.b[(size_t) k] = v (nodeId ('b', k));
    }
    e.nodes.tidy();
    for (int k = 0; k < kMaxSteps; ++k) e.chop[(size_t) k] = i (chopId (k));
    e.chopLen = i ("chop_len") == 1 ? kMaxSteps : kNumSteps;
    for (int L = 0; L < kNumFxLanes; ++L)
    {
        auto& f = e.fx[(size_t) L];
        f.n = juce::jlimit (0, kFxNodes, i (fxLaneId (L, 'n', 0)));
        for (int k = 0; k < f.n; ++k)
        {
            f.t[(size_t) k] = v (fxLaneId (L, 't', k));
            f.u[(size_t) k] = v (fxLaneId (L, 'u', k));
            f.b[(size_t) k] = v (fxLaneId (L, 'b', k));
        }
        f.tidy();
    }
    for (int m = 0; m < kNumMoves; ++m)
    {
        e.padRowOn[(size_t) m] = b (padRowOnId (m));
        for (int w = 0; w < kPadRowWords; ++w) e.padRows[(size_t) m][(size_t) w] = (uint16_t) juce::jlimit (0, 65535, i (padRowId (m, w)));
    }
    for (int m = 0; m < 5; ++m) e.hold[(size_t) m] = i (holdId (m));
    e.glMode = i ("gl_mode"); e.glChaos = v ("gl_chaos") * 0.01f; e.glRange = v ("gl_range"); e.glRate = i ("gl_rate");
    e.glAccel = v ("gl_accel") * 0.01f; e.glSpread = v ("gl_spread") * 0.01f; e.glLo = v ("gl_lo"); e.glHi = v ("gl_hi");
    e.glSeed = i ("gl_seed"); e.glLock = b ("gl_lock");
    applyMode (e, i ("mode"), { v ("macro_1") * 0.01f, v ("macro_2") * 0.01f, v ("macro_3") * 0.01f, v ("macro_4") * 0.01f });
    applyBigKnobs (e, v ("s_bend") * 0.01f, v ("s_chop") * 0.01f, v ("s_tape") * 0.01f, v ("s_dirt") * 0.01f, v ("s_space") * 0.01f);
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

    // MIDI: pad keys play the moves, controller knobs move learned controls
    MoveEvents moves;
    const int padKey = (int) std::lround (p ("move_key")->load());
    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        const int at = juce::jlimit (0, std::max (0, n - 1), meta.samplePosition);
        if (m.isNoteOn())
        {
            if (learningKey.load()) { learnedKey = m.getNoteNumber(); learningKey = false; keyHits.fetch_add (1); continue; }
            const int mv = padForNote (m.getNoteNumber(), padKey);
            noteHits.fetch_add (1);
            lastNote = m.getNoteNumber();
            if (mv >= 0) { moves.add (at, mv, true); keyHits.fetch_add (1); }
        }
        else if (m.isNoteOff())
        {
            const int mv = padForNote (m.getNoteNumber(), padKey);
            if (mv >= 0) moves.add (at, mv, false);
        }
        else if (m.isAllNotesOff() || m.isAllSoundOff())
        {
            for (int mv = 0; mv < kNumMoves; ++mv) moves.add (at, mv, false);
        }
        else if (m.isController())
        {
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
    }
    midi.clear();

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
    engine.process (main, readParams(), t, moves);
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
    const auto before = captureValues();
    applyingBulk = true;
    for (const auto& [id, val] : values)
        if (auto* raw = apvts.getRawParameterValue (id); raw != nullptr && std::abs (raw->load() - val) > 1.0e-6f) setParamPlain (id, val);
    applyingBulk = false;
    pushUndo (before);
}

void GlisAudioProcessor::beginEdit()
{
    if (gestureDepth++ == 0) gestureStart = captureValues();
}

void GlisAudioProcessor::endEdit()
{
    if (gestureDepth > 0 && --gestureDepth == 0) pushUndo (std::move (gestureStart));
}

LaneNodes GlisAudioProcessor::getNodes() const
{
    const bool glide = getPlain ("glide") > 0.5f;
    if (! hasNodes())
    {
        std::array<float, kNumPoints> pts {};
        for (int i = 0; i < kNumPoints; ++i) pts[(size_t) i] = getPlain (laneId (i));
        return nodesFromPoints (pts, glide, 0.0f);
    }
    LaneNodes L;
    L.n = juce::jlimit (0, kMaxNodes, (int) std::lround (getPlain ("nodes")));
    for (int k = 0; k < L.n; ++k)
    {
        L.t[(size_t) k] = getPlain (nodeId ('t', k));
        L.u[(size_t) k] = getPlain (nodeId ('u', k));
        L.b[(size_t) k] = getPlain (nodeId ('b', k));
    }
    L.tidy();
    return L;
}

std::vector<std::pair<juce::String, float>> GlisAudioProcessor::nodePairs (const LaneNodes& given)
{
    auto L = given;
    L.tidy();
    if (L.n == 0) L.add (0.0f, kLaneNormal);   // an empty lane plays at normal speed
    std::vector<std::pair<juce::String, float>> v;
    v.push_back ({ "nodes", (float) L.n });
    for (int k = 0; k < kMaxNodes; ++k)
    {
        const bool on = k < L.n;
        v.push_back ({ nodeId ('t', k), on ? L.t[(size_t) k] : 0.0f });
        v.push_back ({ nodeId ('u', k), on ? L.u[(size_t) k] : kLaneNormal });
        v.push_back ({ nodeId ('b', k), on ? L.b[(size_t) k] : 0.0f });
    }
    return v;
}

void GlisAudioProcessor::writeNodes (const LaneNodes& nodes)
{
    // the count goes last when nodes are added, first when they go, so the engine never plays a half-written slot
    const auto v = nodePairs (nodes);
    const int newCount = (int) v.front().second;
    const int oldCount = hasNodes() ? (int) std::lround (getPlain ("nodes")) : 0;
    auto set = [this] (const juce::String& id, float val)
    {
        if (auto* raw = apvts.getRawParameterValue (id); raw != nullptr && std::abs (raw->load() - val) > 1.0e-6f) setParamPlain (id, val);
    };
    if (newCount < oldCount) set ("nodes", (float) newCount);
    for (size_t k = 1; k < v.size(); ++k) set (v[k].first, v[k].second);
    if (newCount >= oldCount) set ("nodes", (float) newCount);
}

void GlisAudioProcessor::clearLane()
{
    LaneNodes L;
    L.add (0.0f, kLaneNormal);
    setParamsAsOne (nodePairs (L));
}

void GlisAudioProcessor::flipLane()
{
    setParamsAsOne (nodePairs (flipNodes (getNodes(), getPlain ("glide") > 0.5f)));
}

void GlisAudioProcessor::loadShape (int index)
{
    const auto& list = shapes();
    if (index < 0 || index >= (int) list.size()) return;
    // the curve becomes a few nodes you can move: bent runs turn into one bent segment
    setParamsAsOne (nodePairs (nodesFromSpeeds (list[(size_t) index].make(), getPlain ("glide") > 0.5f, kShapeFit)));
    apvts.state.setProperty ("shape", index, nullptr);
}

int GlisAudioProcessor::getShapeIndex() const { return (int) apvts.state.getProperty ("shape", -1); }

// ---- 0.5: the FAST, SLOW, STOP and REVERSE lanes
LaneNodes GlisAudioProcessor::getFxNodes (int lane) const
{
    LaneNodes L;
    L.n = juce::jlimit (0, kFxNodes, (int) std::lround (getPlain (fxLaneId (lane, 'n', 0))));
    for (int k = 0; k < L.n; ++k)
    {
        L.t[(size_t) k] = getPlain (fxLaneId (lane, 't', k));
        L.u[(size_t) k] = getPlain (fxLaneId (lane, 'u', k));
        L.b[(size_t) k] = getPlain (fxLaneId (lane, 'b', k));
    }
    L.tidy();
    return L;
}

std::vector<std::pair<juce::String, float>> GlisAudioProcessor::fxNodePairs (int lane, const LaneNodes& given)
{
    auto L = given;
    L.tidy();
    L.n = std::min (L.n, kFxNodes);
    // a lane that does nothing anywhere has no nodes at all
    bool any = false;
    for (int k = 0; k < L.n; ++k) any = any || L.u[(size_t) k] > 1.0e-4f;
    if (! any) L.n = 0;
    std::vector<std::pair<juce::String, float>> v;
    v.push_back ({ fxLaneId (lane, 'n', 0), (float) L.n });
    for (int k = 0; k < kFxNodes; ++k)
    {
        const bool on = k < L.n;
        v.push_back ({ fxLaneId (lane, 't', k), on ? L.t[(size_t) k] : 0.0f });
        v.push_back ({ fxLaneId (lane, 'u', k), on ? L.u[(size_t) k] : 0.0f });
        v.push_back ({ fxLaneId (lane, 'b', k), on ? L.b[(size_t) k] : 0.0f });
    }
    return v;
}

void GlisAudioProcessor::writeFxNodes (int lane, const LaneNodes& nodes)
{
    const auto v = fxNodePairs (lane, nodes);
    const int newCount = (int) v.front().second;
    const int oldCount = (int) std::lround (getPlain (fxLaneId (lane, 'n', 0)));
    auto set = [this] (const juce::String& id, float val)
    {
        if (auto* raw = apvts.getRawParameterValue (id); raw != nullptr && std::abs (raw->load() - val) > 1.0e-6f) setParamPlain (id, val);
    };
    if (newCount < oldCount) set (v.front().first, (float) newCount);
    for (size_t k = 1; k < v.size(); ++k) set (v[k].first, v[k].second);
    if (newCount >= oldCount) set (v.front().first, (float) newCount);
}

void GlisAudioProcessor::clearFxLane (int lane) { setParamsAsOne (fxNodePairs (lane, {})); }

void GlisAudioProcessor::flipFxLane (int lane)
{
    setParamsAsOne (fxNodePairs (lane, flipNodes (getFxNodes (lane), getPlain ("glide") > 0.5f)));
}

// ---- 0.5: chop steps past 32
int GlisAudioProcessor::chopLength() const { return getPlain ("chop_len") > 0.5f ? kMaxSteps : kNumSteps; }

int GlisAudioProcessor::chopAt (int cell) const
{
    return (int) std::lround (getPlain (chopId (((cell % chopLength()) + chopLength()) % chopLength())));
}

void GlisAudioProcessor::setChop (int cell, int kind)
{
    if (cell < 0) return;
    if (cell >= kNumSteps && chopLength() == kNumSteps)
    {
        if (cell % kMaxSteps < kNumSteps) { setParamPlain (chopId (cell % kNumSteps), (float) kind); return; }
        // the first step past 32 you change: the 32 you have are copied on, so everything else plays as it did
        for (int i = kNumSteps; i < kMaxSteps; ++i) setParamPlain (chopId (i), proc_chopCopy (i - kNumSteps));
        setParamPlain ("chop_len", 1.0f);
    }
    setParamPlain (chopId (cell % chopLength()), (float) kind);
}

float GlisAudioProcessor::proc_chopCopy (int i) const { return getPlain (chopId (i)); }

// ---- 0.5: pad rows
bool GlisAudioProcessor::padStep (int move, int step) const
{
    if (step < 0 || step >= kPadRowSteps) return false;
    const int w = (int) std::lround (getPlain (padRowId (move, step >> 4)));
    return ((w >> (step & 15)) & 1) != 0;
}

void GlisAudioProcessor::setPadStep (int move, int step, bool on)
{
    if (step < 0 || step >= kPadRowSteps) return;
    int w = (int) std::lround (getPlain (padRowId (move, step >> 4)));
    w = on ? (w | (1 << (step & 15))) : (w & ~(1 << (step & 15)));
    setParamPlain (padRowId (move, step >> 4), (float) w);
}

int GlisAudioProcessor::padHits() const
{
    int n = 0;
    for (int m = 0; m < kNumMoves; ++m)
    {
        bool last = false;
        for (int i = 0; i < kPadRowSteps; ++i) { const bool on = padStep (m, i); if (on && ! last) ++n; last = on; }
    }
    return n;
}

void GlisAudioProcessor::clearPadRows()
{
    std::vector<std::pair<juce::String, float>> v;
    for (int m = 0; m < kNumMoves; ++m)
        for (int w = 0; w < kPadRowWords; ++w) v.push_back ({ padRowId (m, w), 0.0f });
    setParamsAsOne (v);
}

juce::Result GlisAudioProcessor::writePadRowsMidi (juce::File& made)
{
    // the pad rows as a MIDI clip on the pad keys, one note for each run of lit steps
    const double barQ = 4.0 * engine.sigNum.load() / std::max (1, engine.sigDen.load());
    const int bars = lengthBars ((int) std::lround (getPlain ("pattern")), (int) std::lround (getPlain ("long_len")));
    const int steps = juce::jlimit (1, kPadRowSteps, (int) std::ceil (bars * barQ / 0.5 - 1.0e-6));
    const int key = (int) std::lround (getPlain ("move_key"));
    constexpr int tpq = 960;
    juce::MidiMessageSequence seq;
    seq.addEvent (juce::MidiMessage::tempoMetaEvent ((int) (60000000.0 / std::max (20.0f, engine.bpm.load()))), 0.0);
    seq.addEvent (juce::MidiMessage::timeSignatureMetaEvent (engine.sigNum.load(), std::max (1, engine.sigDen.load())), 0.0);
    int notes = 0;
    for (int m = 0; m < kNumMoves; ++m)
    {
        if (getPlain (padRowOnId (m)) < 0.5f) continue;
        for (int i = 0; i < steps;)
        {
            if (! padStep (m, i)) { ++i; continue; }
            int j = i;
            while (j < steps && padStep (m, j)) ++j;
            const int note = juce::jlimit (0, 127, key + m);
            seq.addEvent (juce::MidiMessage::noteOn (1, note, (juce::uint8) 100), i * tpq / 2.0);
            seq.addEvent (juce::MidiMessage::noteOff (1, note), j * tpq / 2.0 - 1.0);
            ++notes;
            i = j;
        }
    }
    if (notes == 0) return juce::Result::fail ("The pad rows are empty: light some steps, then drag.");
    seq.updateMatchedPairs();
    seq.addEvent (juce::MidiMessage::endOfTrack(), steps * tpq / 2.0);
    juce::MidiFile mf;
    mf.setTicksPerQuarterNote (tpq);
    mf.addTrack (seq);
    const auto file = glis::bounceFolder().getChildFile ("GLIS pad rows " + juce::Time::getCurrentTime().formatted ("%H-%M-%S") + ".mid")
                          .getNonexistentSibling (false);
    if (! file.getParentDirectory().createDirectory()) return juce::Result::fail ("Couldn't make the folder for the MIDI file.");
    juce::FileOutputStream out (file);
    if (! out.openedOk() || ! mf.writeTo (out)) return juce::Result::fail ("Couldn't write " + file.getFullPathName());
    made = file;
    return juce::Result::ok();
}

// ---- 0.5: the GLITCH's dice
void GlisAudioProcessor::rollGlitch()
{
    int s = (int) std::lround (getPlain ("gl_seed"));
    int n = s;
    while (n == s) n = 1 + random.nextInt (999);
    setParamPlain ("gl_seed", (float) n);
}

void GlisAudioProcessor::clearChops()
{
    std::vector<std::pair<juce::String, float>> v;
    for (int i = 0; i < kMaxSteps; ++i) v.push_back ({ chopId (i), 0.0f });
    setParamsAsOne (v);
}

void GlisAudioProcessor::padPress (int move, bool down)
{
    if (move < 0 || move >= kNumMoves) return;
    const juce::String id (moveId (move));
    if (p ("latch")->load() > 0.5f)
    {
        if (down) setParamPlain (id, p (moveId (move))->load() > 0.5f ? 0.0f : 1.0f);
        return;
    }
    // held: one touch from press to let go, so a host recording automation writes the whole hold
    auto* param = apvts.getParameter (id);
    if (param == nullptr) return;
    if (down)
    {
        if (padTouching[(size_t) move]) param->endChangeGesture();
        param->beginChangeGesture();
        padTouching[(size_t) move] = true;
        param->setValueNotifyingHost (1.0f);
    }
    else
    {
        if (! padTouching[(size_t) move]) param->beginChangeGesture();
        param->setValueNotifyingHost (0.0f);
        param->endChangeGesture();
        padTouching[(size_t) move] = false;
    }
}

void GlisAudioProcessor::timerCallback()
{
    // a learned key becomes the first pad key
    if (const int key = learnedKey.exchange (-1); key >= 0)
        setParamPlain ("move_key", (float) juce::jlimit (0, 120, key));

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
            params[mv.param]->setValueNotifyingHost (mv.value);
        }
    };
    apply (scope.startIndex1, scope.blockSize1);
    apply (scope.startIndex2, scope.blockSize2);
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
// Undo and redo keep whole settings, so one step puts back a knob move, a preset, RANDOMISE or a snapshot.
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

void GlisAudioProcessor::applyPresetValues (const Pairs& given)
{
    const Pairs& values = given;
    Values v;
    for (const auto& d : paramDefs())
    {
        float x = d.def;
        for (const auto& [id, val] : values) if (id == d.id) x = val;
        v.push_back (x);
    }
    applyValues (v, true);
    engine.resync();
}

void GlisAudioProcessor::pushUndo (Values before, juce::String beforeName)
{
    if (before == captureValues()) return;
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
        if (gestureDepth++ == 0) gestureStart = captureValues();
    }
    else if (gestureDepth > 0 && --gestureDepth == 0)
        pushUndo (std::move (gestureStart));
}

void GlisAudioProcessor::undo()
{
    if (undoStack.empty()) return;
    redoStack.push_back ({ captureValues(), getPresetName() });
    auto e = std::move (undoStack.back());
    undoStack.pop_back();
    applyValues (e.values, false);
    apvts.state.setProperty ("presetName", e.name, nullptr);
}

void GlisAudioProcessor::redo()
{
    if (redoStack.empty()) return;
    undoStack.push_back ({ captureValues(), getPresetName() });
    auto e = std::move (redoStack.back());
    redoStack.pop_back();
    applyValues (e.values, false);
    apvts.state.setProperty ("presetName", e.name, nullptr);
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
    const auto before = captureValues();
    const auto beforeName = getPresetName();
    if (pr.factoryIndex >= 0)
        applyPresetValues (factoryPresets()[(size_t) pr.factoryIndex].values);
    else if (auto xml = juce::XmlDocument::parse (pr.file))
    {
        Pairs vals;
        for (auto* e : xml->getChildWithTagNameIterator ("PARAM"))
            vals.emplace_back (e->getStringAttribute ("id").toStdString(), (float) e->getDoubleAttribute ("value"));
        applyPresetValues (vals);
    }
    apvts.state.setProperty ("presetName", pr.name, nullptr);
    pushUndo (before, beforeName);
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
// RANDOMISE: a fresh warp that still grooves. Locked parts stay as they are.
void GlisAudioProcessor::randomise()
{
    const auto before = captureValues();
    const auto beforeName = getPresetName();
    auto& r = random;
    auto uni = [&r] (float lo, float hi) { return lo + (hi - lo) * r.nextFloat(); };
    auto chance = [&r] (float c) { return r.nextFloat() < c; };
    std::vector<std::pair<std::string, float>> v;

    if (! isLocked (0))
    {
        std::array<float, kNumPoints> lane;
        lane.fill (1.0f);
        // a base speed for most of the pattern, then one or two moves on it
        const float bases[] = { 1.0f, 1.0f, 1.0f, 0.5f, 0.75f };
        lane.fill (bases[r.nextInt (5)]);
        const int events = 1 + r.nextInt (2);
        for (int k = 0; k < events; ++k)
        {
            const int len = 2 + 2 * r.nextInt (4);
            const int at = (r.nextInt (kNumPoints / 2) * 2 + (k == 0 ? kNumPoints / 2 : 0)) % (kNumPoints - len + 1);
            const int kind = r.nextInt (6);
            for (int i = 0; i < len; ++i)
            {
                const float x = (float) i / (float) std::max (1, len - 1);
                float s = 1.0f;
                switch (kind)
                {
                    case 0: s = 1.0f - x; break;          // tape stop
                    case 1: s = x; break;                 // spin up
                    case 2: s = -1.0f; break;             // reverse
                    case 3: s = 0.5f; break;              // half
                    case 4: s = 2.0f; break;              // double
                    default: s = (i % 2 == 0) ? 2.0f : -1.0f; break;   // scratch
                }
                lane[(size_t) (at + i)] = s;
            }
        }
        const bool glideNow = chance (0.7f);
        for (const auto& [id, val] : nodePairs (nodesFromSpeeds (lane, glideNow, kShapeFit))) v.push_back ({ id.toStdString(), val });
        v.push_back ({ "pattern", (float) r.nextInt (2) + (chance (0.2f) ? 1.0f : 0.0f) });
        v.push_back ({ "glide", glideNow ? 1.0f : 0.0f });
        v.push_back ({ "speed", uni (70, 130) });
    }
    if (! isLocked (1))
    {
        std::array<int, kMaxSteps> c {};
        const int len = chopLength();
        const int count = r.nextInt (9) * len / kNumSteps;
        for (int k = 0; k < count; ++k)
        {
            const int at = chance (0.65f) ? len / 2 + r.nextInt (len / 2) : r.nextInt (len);
            c[(size_t) at] = 1 + r.nextInt (4);
        }
        for (int i = 0; i < kMaxSteps; ++i) v.push_back ({ chopId (i), (float) c[(size_t) (i % len)] });
    }
    if (! isLocked (2))
    {
        v.push_back ({ "size", uni (30, 250) });
        v.push_back ({ "smooth", uni (30, 100) });
        v.push_back ({ "scatter", chance (0.5f) ? 0.0f : uni (5, 45) });
        const float pitches[] = { -12, -7, -5, 5, 7, 12 };
        v.push_back ({ "pitch", chance (0.7f) ? 0.0f : pitches[r.nextInt (6)] });
        v.push_back ({ "regrab", chance (0.6f) ? 0.0f : uni (10, 45) });
        v.push_back ({ "width", uni (80, 150) });
        v.push_back ({ "keep_key", chance (0.3f) ? 1.0f : 0.0f });
    }
    if (! isLocked (3))
    {
        v.push_back ({ "tape_on", chance (0.6f) ? 1.0f : 0.0f }); v.push_back ({ "tape_amt", uni (15, 80) });
        v.push_back ({ "crush_on", chance (0.25f) ? 1.0f : 0.0f }); v.push_back ({ "crush_amt", uni (15, 70) });
        v.push_back ({ "filter_on", chance (0.7f) ? 1.0f : 0.0f }); v.push_back ({ "filter_amt", uni (20, 80) });
        v.push_back ({ "echo_on", chance (0.3f) ? 1.0f : 0.0f }); v.push_back ({ "echo_amt", uni (15, 55) });
    }

    applyingBulk = true;
    for (const auto& [id, val] : v)
        if (std::abs (p (id)->load() - val) > 1.0e-6f) setParamPlain (id, val);
    applyingBulk = false;
    apvts.state.setProperty ("presetName", "RANDOM", nullptr);
    pushUndo (before, beforeName);
}

//==============================================================================
// Snapshots: four complete settings you can flip between. The active one follows your edits.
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

static void storeSnapshot (juce::ValueTree t, int slot, const std::vector<float>& v, const juce::String& presetName)
{
    t.removeAllProperties (nullptr);
    t.setProperty ("slot", slot, nullptr);
    const auto& defs = paramDefs();
    for (size_t i = 0; i < defs.size(); ++i) t.setProperty (juce::Identifier (defs[i].id), v[i], nullptr);
    t.setProperty ("presetName", presetName, nullptr);
}

void GlisAudioProcessor::selectSnapshot (int i)
{
    i = juce::jlimit (0, 3, i);
    const int cur = getActiveSnapshot();
    if (i == cur) return;
    const auto now = captureValues();
    const auto nowName = getPresetName();
    storeSnapshot (snapshotTree (cur, true), cur, now, nowName);
    auto t = snapshotTree (i, false);
    apvts.state.setProperty ("snapshot", i, nullptr);
    if (! t.isValid()) return;   // an empty snapshot starts as a copy of what you have now
    Values v = now;
    const auto& defs = paramDefs();
    for (size_t k = 0; k < defs.size(); ++k)
        if (t.hasProperty (juce::Identifier (defs[k].id))) v[k] = (float) t.getProperty (juce::Identifier (defs[k].id));
    applyValues (v, true);
    apvts.state.setProperty ("presetName", t.getProperty ("presetName", nowName), nullptr);
    pushUndo (now, nowName);
}

void GlisAudioProcessor::copySnapshotTo (int i)
{
    i = juce::jlimit (0, 3, i);
    storeSnapshot (snapshotTree (i, true), i, captureValues(), getPresetName());
}

//==============================================================================
void GlisAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("pluginVersion", JucePlugin_VersionString, nullptr);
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
            for (auto c : tree)
                if (c.hasType ("PARAM") && isAction (c.getProperty ("id").toString().toStdString()))
                    c.setProperty ("value", 0.0f, nullptr);
            apvts.replaceState (tree);
            undoStack.clear(); redoStack.clear();
            loadMidiMap();
            engine.resync();
        }
}

juce::AudioProcessorEditor* GlisAudioProcessor::createEditor() { return new GlisAudioProcessorEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new GlisAudioProcessor(); }
