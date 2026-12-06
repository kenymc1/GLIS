// GLIS - loads the built GLIS.vst3 the way a DAW does and plays audio through it.
// Usage: GlisHostTest /path/to/GLIS.vst3 [/path/to/an older GLIS.vst3 (0.5 or before), to check its sets open as blocks]
//        [its factory presets as text: "# name" lines, then id=value lines]
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <cstdio>
#include <random>
#include <functional>
#include "Presets.h"
#include "legacy/Convert.h"

static int failures = 0, checks = 0;
#define CHECK(cond, ...) do { ++checks; if (! (cond)) { ++failures; std::printf ("  FAIL: " __VA_ARGS__); std::printf ("\n"); } else { std::printf ("  ok: " __VA_ARGS__); std::printf ("\n"); } } while (0)

static constexpr float kPeakLimit = 4.0f;   // grains, regrab and echo can push past 0 dB; it must never run away

static bool finite (const juce::AudioBuffer<float>& b)
{
    for (int c = 0; c < b.getNumChannels(); ++c)
        for (int i = 0; i < b.getNumSamples(); ++i) if (! std::isfinite (b.getSample (c, i))) return false;
    return true;
}

struct WrappedState { std::unique_ptr<juce::XmlElement> host, plugin; juce::MemoryBlock trailer; };
static WrappedState unwrap (const juce::MemoryBlock& state)
{
    WrappedState w;
    w.host = juce::AudioProcessor::getXmlFromBinary (state.getData(), (int) state.getSize());
    if (w.host == nullptr) return w;
    juce::MemoryBlock comp;
    if (auto* c = w.host->getChildByName ("IComponent"); c != nullptr && comp.fromBase64Encoding (c->getAllSubText()) && comp.getSize() > 8)
    {
        w.plugin = juce::AudioProcessor::getXmlFromBinary (comp.getData(), (int) comp.getSize());
        const auto len = (size_t) 8 + (size_t) juce::ByteOrder::littleEndianInt (static_cast<const char*> (comp.getData()) + 4);
        if (len < comp.getSize()) w.trailer.append (static_cast<const char*> (comp.getData()) + len, comp.getSize() - len);
    }
    return w;
}
static juce::MemoryBlock rewrap (WrappedState& w)
{
    juce::MemoryBlock comp;
    juce::AudioProcessor::copyXmlToBinary (*w.plugin, comp);
    comp.append (w.trailer.getData(), w.trailer.getSize());
    if (auto* c = w.host->getChildByName ("IComponent")) { c->deleteAllChildElements(); c->addTextElement (comp.toBase64Encoding()); }
    juce::MemoryBlock out;
    juce::AudioProcessor::copyXmlToBinary (*w.host, out);
    return out;
}

static void pump (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

/** A test track: a pulsing three-note chord. */
static void fillInput (juce::AudioBuffer<float>& b, int mainCh, double sr, long long start, bool on)
{
    b.clear();
    if (! on) return;
    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        const double t = (double) (start + i) / sr, tau = juce::MathConstants<double>::twoPi;
        const double env = 0.5 + 0.5 * std::sin (tau * 0.5 * t);
        const float x = (float) (0.15 * env * (std::sin (tau * 220.0 * t) + std::sin (tau * 277.2 * t) + std::sin (tau * 329.6 * t)));
        for (int c = 0; c < mainCh; ++c) b.setSample (c, i, x);
    }
}

static juce::AudioProcessorParameter* find (juce::AudioPluginInstance& inst, const char* name)
{
    for (auto* p : inst.getParameters()) if (p->getName (64) == name) return p;
    return nullptr;
}

/** A host that is playing at 128 BPM in 4/4. */
struct Head final : juce::AudioPlayHead
{
    double ppq = 0.0, bpm = 128.0;
    bool playing = true;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo i; i.setIsPlaying (playing); i.setBpm (bpm); i.setPpqPosition (ppq);
        i.setTimeSignature (TimeSignature { 4, 4 }); return i;
    }
};

static int bufferChannels (juce::AudioPluginInstance& inst) { return std::max (inst.getTotalNumInputChannels(), inst.getTotalNumOutputChannels()); }
static int mainChannels (juce::AudioPluginInstance& inst) { return std::max (1, inst.getMainBusNumInputChannels()); }

/** Plays for a while (moving the head if there is one) and returns the loudest output sample from `from` seconds on.
    `each` runs before every block with the block number, to press buttons or add MIDI. */
static float play (juce::AudioPluginInstance& inst, double sr, int block, double seconds, bool withInput, bool* ok = nullptr,
                   double from = 0.0, Head* head = nullptr, std::function<void (int, juce::MidiBuffer&)> each = {})
{
    juce::AudioBuffer<float> buf (bufferChannels (inst), block);
    juce::MidiBuffer midi;
    float peak = 0.0f;
    const int outCh = std::max (1, inst.getMainBusNumOutputChannels());
    for (int k = 0; k < (int) (sr * seconds) / block; ++k)
    {
        midi.clear();
        if (each) each (k, midi);
        fillInput (buf, mainChannels (inst), sr, (long long) k * block, withInput);
        inst.processBlock (buf, midi);
        if (ok != nullptr) for (int c = 0; c < outCh; ++c) for (int i = 0; i < block; ++i) *ok = *ok && std::isfinite (buf.getSample (c, i));
        if ((double) k * block / sr >= from) for (int c = 0; c < outCh; ++c) peak = std::max (peak, buf.getMagnitude (c, 0, block));
        if (head != nullptr) head->ppq += block / sr * (head->bpm / 60.0);
    }
    return peak;
}

/** Sets GLIS's parameters inside its saved state and loads it back, the way a set or preset would. */
static void applyState (juce::AudioPluginInstance& inst, const std::vector<std::pair<std::string, float>>& values, const std::string& blocks = {})
{
    juce::MemoryBlock s0; inst.getStateInformation (s0);
    auto ws = unwrap (s0);
    if (ws.plugin == nullptr) return;
    for (auto* e : ws.plugin->getChildIterator())
        if (e->hasTagName ("PARAM"))
            for (const auto& d : glis::paramDefs())
                if (d.id == e->getStringAttribute ("id").toStdString())
                {
                    float v = d.def;
                    for (auto& kv : values) if (kv.first == d.id) v = kv.second;
                    e->setAttribute ("value", v);
                }
    ws.plugin->setAttribute ("blocks", juce::String (blocks));
    auto s1 = rewrap (ws);
    inst.setStateInformation (s1.getData(), (int) s1.getSize());
    pump (20);
}

static const glis::FactoryPreset* preset (const char* name)
{
    for (const auto& p : glis::factoryPresets()) if (juce::String (p.name) == name) return &p;
    return nullptr;
}
static void applyPreset (juce::AudioPluginInstance& inst, const char* name)
{
    if (auto* fp = preset (name)) applyState (inst, fp->values, fp->blocks);
}

/** Plays a few seconds from a clean start and returns the first channel's output. */
static std::vector<float> capture (juce::AudioPluginInstance& inst, double sr, double seconds, std::function<void (int, juce::MidiBuffer&)> each = {})
{
    inst.releaseResources();
    inst.prepareToPlay (sr, 512);
    Head head; inst.setPlayHead (&head);
    juce::AudioBuffer<float> buf (bufferChannels (inst), 512);
    juce::MidiBuffer midi;
    std::vector<float> out;
    for (int k = 0; k < (int) (sr * seconds) / 512; ++k)
    {
        midi.clear();
        if (each) each (k, midi);
        fillInput (buf, mainChannels (inst), sr, (long long) k * 512, true);
        inst.processBlock (buf, midi);
        for (int i = 0; i < 512; ++i) out.push_back (buf.getSample (0, i));
        head.ppq += 512 / sr * (head.bpm / 60.0);
    }
    inst.setPlayHead (nullptr);
    return out;
}

static float rmsDiff (const std::vector<float>& a, const std::vector<float>& b, size_t from, size_t to = (size_t) -1)
{
    double s = 0.0; size_t n = 0;
    for (size_t i = from; i < std::min ({ a.size(), b.size(), to }); ++i) { const double d = a[i] - b[i]; s += d * d; ++n; }
    return n > 0 ? (float) std::sqrt (s / (double) n) : 0.0f;
}

/** GLIS's own saved state, as XML. */
static std::unique_ptr<juce::XmlElement> savedXml (juce::AudioPluginInstance& inst)
{
    juce::MemoryBlock s; inst.getStateInformation (s);
    return std::move (unwrap (s).plugin);
}

/** REC: plays from one beat to another with the host's play head, letting GLIS's timer turn pad pushes into blocks.
    each(ppq) runs before every block. */
static void recPlay (juce::AudioPluginInstance& inst, double sr, Head& head, double fromQ, double toQ, std::function<void (double)> each = {})
{
    juce::AudioBuffer<float> buf (bufferChannels (inst), 512);
    juce::MidiBuffer midi;
    head.ppq = fromQ;
    for (int k = 0; head.ppq < toQ; ++k)
    {
        midi.clear();
        if (each) each (head.ppq);
        fillInput (buf, mainChannels (inst), sr, (long long) k * 512, true);
        inst.processBlock (buf, midi);
        if (head.playing) head.ppq += 512 / sr * (head.bpm / 60.0);
        else if (k > 400) break;
        if (k % 8 == 7) pump (2);
    }
    pump (120);
}

/** The blocks GLIS has now. */
static glis::Blocks blocksNow (juce::AudioPluginInstance& inst)
{
    auto x = savedXml (inst);
    return glis::Blocks::fromString (x != nullptr ? x->getStringAttribute ("blocks").toStdString() : std::string());
}

static juce::String blocksText (const glis::Blocks& b) { return juce::String (b.toString()); }

int main (int argc, char** argv)
{
    if (argc < 2) { std::printf ("usage: GlisHostTest GLIS.vst3\n"); return 2; }
    juce::ScopedJuceInitialiser_GUI gui;
    juce::AudioPluginFormatManager fm;
    fm.addFormat (new juce::VST3PluginFormat());

    juce::OwnedArray<juce::PluginDescription> types;
    juce::VST3PluginFormat vst3;
    vst3.findAllTypesForFile (types, juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]).getFullPathName());
    CHECK (types.size() == 1, "VST3 bundle scanned (%d plugin found)", types.size());
    if (types.isEmpty()) return 1;
    std::printf ("  plugin: %s %s by %s, category %s\n", types[0]->name.toRawUTF8(), types[0]->version.toRawUTF8(), types[0]->manufacturerName.toRawUTF8(), types[0]->category.toRawUTF8());
    CHECK (! types[0]->isInstrument, "shows up as an audio effect, not an instrument");
    CHECK (types[0]->manufacturerName == "McEastlandAudio", "made by McEastlandAudio");
    CHECK (types[0]->version == "0.7.0", "version 0.7.0 (%s)", types[0]->version.toRawUTF8());

    for (double sr : { 44100.0, 48000.0, 96000.0 })
    {
        juce::String err;
        auto inst = fm.createPluginInstance (*types[0], sr, 512, err);
        CHECK (inst != nullptr, "instantiated at %.0f Hz %s", sr, err.toRawUTF8());
        if (! inst) return 1;
        juce::Array<juce::AudioProcessorParameter*> params;
        for (auto* p : inst->getParameters()) if (! p->getName (64).startsWith ("MIDI CC")) params.add (p);
        if (sr == 44100.0)
        {
            int automatable = 0;
            for (auto* p : params) if (p->isAutomatable()) ++automatable;
            CHECK (automatable >= 80 && automatable < 200, "%d GLIS parameters can be automated", automatable);
            CHECK (inst->getName() == "GLIS", "name is GLIS");
            CHECK (inst->acceptsMidi(), "takes MIDI, for MIDI learn");
            CHECK (inst->getMainBusNumInputChannels() == 2 && inst->getMainBusNumOutputChannels() == 2, "stereo in, stereo out (%d in, %d out)",
                   inst->getMainBusNumInputChannels(), inst->getMainBusNumOutputChannels());
            bool pads = true;
            for (auto* n : { "Stop Pad", "Spinback Pad", "Half Pad", "Reverse Pad", "Stretch Pad", "Freeze Pad", "Repeat Pad", "Shuffle Pad", "Scratch Pad", "Glitch Pad", "Crush Pad" })
                pads = pads && find (*inst, n) != nullptr && find (*inst, n)->isAutomatable();
            CHECK (pads, "all eleven pads can be automated, so a performance records into your DAW");
            CHECK (find (*inst, "Point 1") == nullptr && find (*inst, "Lane Nodes") == nullptr && find (*inst, "Step 1") == nullptr,
                   "the old time lane, nodes and chop steps are gone");
            juce::String firstEight;
            for (int i = 0; i < 8 && i < params.size(); ++i) firstEight << params[i]->getName (16) << (i < 7 ? ", " : "");
            CHECK (firstEight == "Bend, Chop, Tape, Dirt, Space, Filter, Low Keep, Mix", "the first eight parameters are the SOUND knobs, for the S49 (%s)", firstEight.toRawUTF8());
            auto* grid = find (*inst, "Grid");
            auto* catchUp = find (*inst, "Catch Up");
            CHECK (grid != nullptr && catchUp != nullptr && grid->getCurrentValueAsText() == "1/16" && catchUp->getValue() > 0.5f,
                   "a fresh GLIS paints on 1/16 with CATCH UP on");
            auto x = savedXml (*inst);
            CHECK (x != nullptr && x->getStringAttribute ("blocks").isEmpty() && x->getStringAttribute ("pluginVersion") == "0.7.0", "a fresh GLIS has nothing painted");
        }

        inst->prepareToPlay (sr, 512);
        CHECK (inst->getLatencySamples() == 3, "%.0f Hz: reports %d samples of latency, so the DAW lines it up", sr, inst->getLatencySamples());
        {
            bool ok = true;
            const float silent = play (*inst, sr, 512, 0.5, false, &ok);
            CHECK (ok && silent < 1.0e-5f, "%.0f Hz: silent with silence going in (peak %g)", sr, silent);
            const float peak = play (*inst, sr, 512, 2.0, true, &ok, 0.5);
            CHECK (ok && peak > 0.05f && peak <= 1.2f, "%.0f Hz: your track passes through (peak %.3f)", sr, peak);
        }
        inst->releaseResources();

        // a playing host, a busy pattern, pads and automation flying, at several block sizes
        for (int block : { 32, 441, 1024 })
        {
            inst->prepareToPlay (sr, block);
            Head head; inst->setPlayHead (&head);
            applyPreset (*inst, "Every Trick");
            bool ok = true;
            std::mt19937 rng ((unsigned) block);
            const float peak = play (*inst, sr, block, 6.0, true, &ok, 0.0, &head, [&] (int k, juce::MidiBuffer& midi)
            {
                if (k % 7 == 0)
                {
                    auto* p = params[(int) (rng() % (unsigned) params.size())];
                    const auto nm = p->getName (64);
                    if (p->isAutomatable() && ! nm.containsIgnoreCase ("put") && nm != "Bypass")
                    {
                        float v = std::uniform_real_distribution<float> (0, 1) (rng);
                        if (p->isBoolean() || p->getNumSteps() == 2) v = v < 0.5f ? 0.0f : 1.0f;   // a switch gets on or off, as a DAW sends it
                        p->setValue (v);
                    }
                }
                if (k % 50 == 10) midi.addEvent (juce::MidiMessage::controllerEvent (1, 21, (int) (rng() % 128)), 0);
            });
            CHECK (ok && peak > 0.02f && peak <= kPeakLimit, "%.0f Hz / %d-sample blocks: blocks, pads and automation all at once stay sound (peak %.3f)", sr, block, peak);
            applyState (*inst, {});
            const float after = play (*inst, sr, block, 3.0, true, &ok, 1.5, &head);
            CHECK (ok && after > 0.05f && after <= 1.2f, "%.0f Hz / %d-sample blocks: back to your track afterwards (peak %.3f)", sr, block, after);
            inst->setPlayHead (nullptr);
            inst->releaseResources();
        }

        // a mono track
        {
            juce::AudioProcessor::BusesLayout mono;
            mono.inputBuses.add (juce::AudioChannelSet::mono());
            mono.outputBuses.add (juce::AudioChannelSet::mono());
            const bool took = inst->setBusesLayout (mono);
            CHECK (took, "%.0f Hz: takes a mono track", sr);
            if (took)
            {
                inst->prepareToPlay (sr, 512);
                Head head; inst->setPlayHead (&head);
                applyPreset (*inst, "Tape Stop End");
                bool ok = true;
                const float pk = play (*inst, sr, 512, 4.0, true, &ok, 0.0, &head);
                CHECK (ok && pk > 0.05f && pk <= kPeakLimit, "%.0f Hz: a mono track bends too (peak %.3f)", sr, pk);
                applyState (*inst, {});
                inst->setPlayHead (nullptr);
                inst->releaseResources();
            }
            juce::AudioProcessor::BusesLayout stereo;
            stereo.inputBuses.add (juce::AudioChannelSet::stereo());
            stereo.outputBuses.add (juce::AudioChannelSet::stereo());
            inst->setBusesLayout (stereo);
        }

        if (sr == 48000.0)
        {
            applyState (*inst, {});
            const int beatS = (int) (48000.0 * 60.0 / 128.0);   // 22500 samples a beat at 128 BPM

            // painted blocks play where they're painted, every time the pattern comes round
            {
                const auto plain = capture (*inst, sr, 9.0);
                const auto again = capture (*inst, sr, 9.0);
                applyState (*inst, {}, "3:8:8");   // REVERSE on beat 2
                const auto rev = capture (*inst, sr, 9.0);
                CHECK (rmsDiff (plain, again, 0) < 1.0e-5f, "two plays from the same start come out the same");
                const float before = rmsDiff (plain, rev, 0, (size_t) beatS - 600), during = rmsDiff (plain, rev, (size_t) beatS + 2000, (size_t) (2 * beatS));
                CHECK (before < 1.0e-5f && during > 0.02f, "a REVERSE block on beat 2 leaves beat 1 alone and plays on beat 2 (%.5f, %.3f)", before, during);
                // 2-bar pattern at 128 BPM: the same beats in bar 3
                const size_t bar3 = (size_t) (8 * beatS);
                const float b3before = rmsDiff (plain, rev, bar3 + 600, bar3 + (size_t) beatS - 600), b3during = rmsDiff (plain, rev, bar3 + (size_t) beatS + 2000, bar3 + (size_t) (2 * beatS));
                CHECK (b3during > 0.02f && b3before < 0.02f, "and again when the pattern comes round in bar 3 (%.4f on beat 2, %.4f before)", b3during, b3before);
                applyState (*inst, {});
            }

            // pads: the parameter plays it, MIDI notes no longer do
            {
                applyState (*inst, { { "rev_tail", 0.0f } });   // no backwards echo ringing on after
                auto* revPad = find (*inst, "Reverse Pad");
                const auto plain = capture (*inst, sr, 3.0);
                const auto held = capture (*inst, sr, 3.0, [&] (int k, juce::MidiBuffer&) { if (k == 100) revPad->setValue (1.0f); if (k == 220) revPad->setValue (0.0f); });
                const auto note = capture (*inst, sr, 3.0, [] (int k, juce::MidiBuffer& m)
                { if (k == 100) m.addEvent (juce::MidiMessage::noteOn (1, 52, (juce::uint8) 100), 0); if (k == 220) m.addEvent (juce::MidiMessage::noteOff (1, 52), 0); });
                CHECK (rmsDiff (plain, held, 100 * 512) > 0.02f, "holding the REVERSE pad changes the sound (rms diff %.3f)", rmsDiff (plain, held, 100 * 512));
                CHECK (rmsDiff (plain, held, 0, 100 * 512) < 1.0e-5f && rmsDiff (plain, held, 240 * 512) < 3.0e-3f, "and only while it's held (after %.5f)", rmsDiff (plain, held, 240 * 512));
                CHECK (rmsDiff (plain, note, 0) < 1.0e-5f, "a MIDI note no longer plays a pad (rms diff %g)", rmsDiff (plain, note, 0));
                inst->releaseResources();
            }

            // REC: pad pushes become blocks
            {
                inst->prepareToPlay (sr, 512);
                Head head; inst->setPlayHead (&head);
                auto* rec = find (*inst, "Rec");
                auto* undoTake = find (*inst, "Undo Take");
                auto* repeat = find (*inst, "Repeat Pad");
                auto* glitch = find (*inst, "Glitch Pad");
                CHECK (rec != nullptr && undoTake != nullptr && find (*inst, "Rec Mode") != nullptr && ! rec->isAutomatable(),
                       "REC, UNDO TAKE and REC MODE are there (and not automation lanes)");
                if (rec != nullptr && undoTake != nullptr && repeat != nullptr && glitch != nullptr)
                {
                    // ADD, from the middle of a 2-bar pattern: it waits for the top, then records two pushes
                    applyState (*inst, {});
                    const auto plainTrack = capture (*inst, sr, 5.0);
                    inst->prepareToPlay (sr, 512); inst->setPlayHead (&head);
                    rec->setValue (1.0f);
                    bool savedOff = false;
                    recPlay (*inst, sr, head, 2.0, 17.0, [&] (double q)
                    {
                        repeat->setValue ((q >= 3.0 && q < 4.0) || (q >= 9.0 && q < 10.0) ? 1.0f : 0.0f);
                        glitch->setValue (q >= 12.0 && q < 12.5 ? 1.0f : 0.0f);
                        if (std::abs (q - 12.2) < 0.02)
                            if (auto x = savedXml (*inst))
                                for (auto* e : x->getChildIterator())
                                    if (e->getStringAttribute ("id") == "act_rec") savedOff = e->getDoubleAttribute ("value") < 0.5;
                    });
                    rec->setValue (0.0f);
                    recPlay (*inst, sr, head, 17.0, 18.0);
                    auto b = blocksNow (*inst);
                    const auto rp = b.blocksOf (glis::fxRepeat), gl = b.blocksOf (glis::fxGlitch);
                    CHECK (rp.size() == 1 && rp[0].first >= 8 && rp[0].first <= 10 && rp[0].second >= 6 && rp[0].second <= 10,
                           "holding REPEAT on beat 2 for a beat paints a REPEAT block there, snapped to 1/16 (%s)", blocksText (b).toRawUTF8());
                    CHECK (gl.size() == 1 && gl[0].first >= 32 && gl[0].first <= 34 && gl[0].second >= 2 && gl[0].second <= 6,
                           "a short GLITCH push on bar 1 beat 5 paints a short block");
                    CHECK (! b.isOn (glis::fxRepeat, 26), "the push before the pattern came round wasn't recorded (REC waits for the top)");
                    CHECK (savedOff, "a set saved while REC is on opens with REC off");

                    // plays back where it was pushed
                    const auto played = capture (*inst, sr, 5.0);
                    applyState (*inst, {}, b.toString());
                    // (up to the GLITCH block, whose dice roll fresh each time unless its LOCK is on)
                    const auto painted = capture (*inst, sr, 5.0);
                    const float pd = rmsDiff (played, painted, 0, (size_t) (4.0 * beatS)), moved = rmsDiff (played, plainTrack, (size_t) (1.25 * beatS) + 600, (size_t) (2.0 * beatS));
                    CHECK (pd < 1.0e-4f && moved > 0.02f, "recorded blocks play like painted ones, REPEAT on beat 2 (rms diff %g, %.3f from the dry track)", pd, moved);

                    // UNDO TAKE takes the pass back out
                    inst->prepareToPlay (sr, 512); inst->setPlayHead (&head);
                    applyState (*inst, {}, b.toString());
                    rec->setValue (1.0f);
                    recPlay (*inst, sr, head, 7.9, 17.0, [&] (double q) { glitch->setValue (q >= 14.0 && q < 15.0 ? 1.0f : 0.0f); });
                    rec->setValue (0.0f);
                    recPlay (*inst, sr, head, 17.0, 17.5);
                    const auto two = blocksNow (*inst);
                    undoTake->setValue (1.0f);
                    play (*inst, sr, 512, 0.05, true);   // the press reaches GLIS with the next block
                    pump (150);
                    const auto back = blocksNow (*inst);
                    CHECK (two.blocksOf (glis::fxGlitch).size() == 2 && back == b && undoTake->getValue() < 0.5f,
                           "UNDO TAKE takes back only the last pass (%s, then %s)", blocksText (two).toRawUTF8(), blocksText (back).toRawUTF8());

                    // REPLACE clears a row the first time its pad is pressed, and leaves the other rows alone
                    applyState (*inst, { { "rec_mode", 1.0f } }, "6:0:4 5:16:8");
                    rec->setValue (1.0f);
                    recPlay (*inst, sr, head, 7.9, 17.0, [&] (double q) { repeat->setValue (q >= 10.0 && q < 11.0 ? 1.0f : 0.0f); });
                    rec->setValue (0.0f);
                    recPlay (*inst, sr, head, 17.0, 17.5);
                    b = blocksNow (*inst);
                    const auto rr = b.blocksOf (glis::fxRepeat);
                    CHECK (rr.size() == 1 && rr[0].first >= 16 && rr[0].first <= 18 && b.blocksOf (glis::fxFreeze).size() == 1 && b.blocksOf (glis::fxFreeze)[0] == std::make_pair (16, 8),
                           "REPLACE: the old REPEAT block is gone, the new one is in, FREEZE is untouched (%s)", blocksText (b).toRawUTF8());

                    // ADD joins a push to the block it lands in
                    applyState (*inst, {}, "6:0:8");
                    rec->setValue (1.0f);
                    recPlay (*inst, sr, head, 7.9, 17.0, [&] (double q) { repeat->setValue (q >= 8.5 && q < 9.5 ? 1.0f : 0.0f); });
                    rec->setValue (0.0f);
                    recPlay (*inst, sr, head, 17.0, 17.5);
                    b = blocksNow (*inst);
                    const auto ra = b.blocksOf (glis::fxRepeat);
                    CHECK (ra.size() == 1 && ra[0].first == 0 && ra[0].second >= 11 && ra[0].second <= 14,
                           "ADD: a push that starts inside a block makes it longer (%s)", blocksText (b).toRawUTF8());

                    // the song stopped: nothing is recorded
                    applyState (*inst, {});
                    rec->setValue (1.0f);
                    head.playing = false;
                    recPlay (*inst, sr, head, 0.0, 1.0, [&] (double) { repeat->setValue (1.0f); });
                    repeat->setValue (0.0f);
                    recPlay (*inst, sr, head, 0.0, 1.0);
                    head.playing = true;
                    rec->setValue (0.0f);
                    CHECK (blocksNow (*inst).empty(), "with the song stopped, REC records nothing");

                    // a keyboard button tied to REC: each press switches it (a button sends 127 then 0)
                    {
                        juce::MemoryBlock s0; inst->getStateInformation (s0);
                        auto ws = unwrap (s0);
                        if (ws.plugin != nullptr)
                        {
                            auto* m = ws.plugin->createNewChildElement ("MIDIMAP");
                            auto* c1 = m->createNewChildElement ("CC"); c1->setAttribute ("cc", 102); c1->setAttribute ("param", "act_rec");
                            auto s1 = rewrap (ws);
                            inst->setStateInformation (s1.getData(), (int) s1.getSize());
                            pump (20);
                        }
                        auto press = [&]
                        {
                            for (int v : { 127, 0 })
                            {
                                juce::AudioBuffer<float> buf (bufferChannels (*inst), 512);
                                juce::MidiBuffer midi;
                                midi.addEvent (juce::MidiMessage::controllerEvent (1, 102, v), 0);
                                inst->processBlock (buf, midi);
                                pump (60);
                            }
                        };
                        press();
                        const bool on = rec->getValue() > 0.5f;
                        press();
                        CHECK (on && rec->getValue() < 0.5f, "a button on your keyboard tied to REC switches it on, then off");
                    }
                }
                applyState (*inst, {});
                inst->setPlayHead (nullptr);
                inst->releaseResources();
            }

            // every factory preset plays
            {
                inst->prepareToPlay (sr, 512);
                int good = 0, total = 0, withBlocks = 0; juce::String bad;
                for (const auto& fp : glis::factoryPresets())
                {
                    ++total;
                    withBlocks += fp.blocks.empty() ? 0 : 1;
                    applyState (*inst, fp.values, fp.blocks);
                    Head head; inst->setPlayHead (&head);
                    bool ok = true;
                    const float pk = play (*inst, sr, 512, 4.0, true, &ok, 0.0, &head);
                    inst->setPlayHead (nullptr);
                    if (ok && pk > 0.01f && pk <= kPeakLimit) ++good; else bad << fp.name << " (" << pk << ") ";
                }
                CHECK (good == total && total >= 40, "all %d factory presets play cleanly %s", total, bad.toRawUTF8());
                CHECK (withBlocks >= total - 1, "%d of them come with blocks painted", withBlocks);
                applyState (*inst, {});
            }

            // state round trip (what a DAW saves in a set), blocks included
            auto isPad = [] (juce::AudioProcessorParameter* p) { return p->getName (64).endsWith (" Pad"); };
            for (auto* p : params)
                if (p->isAutomatable() && ! isPad (p))
                    p->setValueNotifyingHost ((p->isBoolean() || p->getNumSteps() == 2) ? 1.0f : 0.37f);
            pump (200);
            {
                juce::MemoryBlock s0; inst->getStateInformation (s0);
                auto ws = unwrap (s0);
                ws.plugin->setAttribute ("blocks", "0:8:8 3:20:4 9:100:12 m512");
                auto s1 = rewrap (ws);
                inst->setStateInformation (s1.getData(), (int) s1.getSize());
                pump (100);
            }
            play (*inst, sr, 512, 0.05, false);
            juce::MemoryBlock state; inst->getStateInformation (state);
            inst->setStateInformation (state.getData(), (int) state.getSize());   // lets choices settle on their steps
            pump (200);
            std::vector<float> saved; for (auto* p : params) saved.push_back (p->getValue());
            for (auto* p : params) if (p->isAutomatable() && ! isPad (p)) p->setValueNotifyingHost ((p->isBoolean() || p->getNumSteps() == 2) ? 0.0f : 0.9f);
            applyState (*inst, {}, "5:0:32");
            pump (200);
            inst->setStateInformation (state.getData(), (int) state.getSize());
            pump (200);
            float maxDiff = 0; int checked = 0;
            for (int i = 0; i < params.size(); ++i)
            {
                const float d = std::abs (params[i]->getValue() - saved[(size_t) i]);
                if (d > 1.0e-3f) std::printf ("    differs: %s (%g vs %g)\n", params[i]->getName (64).toRawUTF8(), params[i]->getValue(), saved[(size_t) i]);
                maxDiff = std::max (maxDiff, d);
                if (std::abs (saved[(size_t) i] - 0.9f) > 1.0e-3f) ++checked;
            }
            CHECK (maxDiff < 1.0e-3f && checked >= 70, "save and reload restores every parameter (max diff %g, %d checked, %zu bytes)", maxDiff, checked, state.getSize());
            {
                auto x = savedXml (*inst);
                CHECK (x != nullptr && x->getStringAttribute ("blocks") == "0:8:8 3:20:4 9:100:12 m512", "and every painted block and muted row (%s)",
                       x ? x->getStringAttribute ("blocks").toRawUTF8() : "");
            }

            // a pad is a moment: a set saved while a pad is held opens with it let go
            {
                auto* spin = find (*inst, "Spinback Pad");
                spin->setValueNotifyingHost (1.0f);
                pump (20);
                auto x = savedXml (*inst);
                bool off = false;
                if (x != nullptr)
                    for (auto* e : x->getChildIterator())
                        if (e->hasTagName ("PARAM") && e->getStringAttribute ("id") == "fx_spin") off = e->getDoubleAttribute ("value") < 0.5;
                CHECK (x != nullptr && x->hasTagName ("GLIS"), "GLIS's own state is readable XML inside the VST3 state");
                CHECK (off, "a set saved with SPINBACK held stores it let go");
                spin->setValueNotifyingHost (0.0f);
            }
            applyState (*inst, {});

            // editor opens, resizes and closes while audio runs
            inst->prepareToPlay (sr, 512);
            std::unique_ptr<juce::AudioProcessorEditor> ed (inst->createEditorIfNeeded());
            CHECK (ed != nullptr && std::abs (ed->getWidth() - 1000) <= 2 && std::abs (ed->getHeight() - 944) <= 2, "editor opens at 1000 x 944 (%d x %d)",
                   ed ? ed->getWidth() : 0, ed ? ed->getHeight() : 0);
            if (ed)
            {
                Head head; inst->setPlayHead (&head);
                applyPreset (*inst, "Breakdown");
                auto* glitchPad = find (*inst, "Glitch Pad");
                play (*inst, sr, 512, 3.0, true, nullptr, 0.0, &head, [&] (int k, juce::MidiBuffer&)
                {
                    if (k == 30) glitchPad->setValue (1.0f);
                    if (k == 80) glitchPad->setValue (0.0f);
                    if (k % 4 == 0) pump (10);
                });
                ed->setSize (700, 661); pump (200);
                CHECK (std::abs (ed->getHeight() - 661) <= 3, "editor scales down and keeps its shape (%d x %d)", ed->getWidth(), ed->getHeight());
                ed->setSize (1500, 1416); pump (200);
                inst->setPlayHead (nullptr);
                ed.reset();
            }
            inst->releaseResources();
        }
        inst.reset();
        pump (50);
    }

    // sets made with an older GLIS (0.5 or before) open as blocks and play
    if (argc > 2)
    {
        juce::OwnedArray<juce::PluginDescription> oldTypes;
        vst3.findAllTypesForFile (oldTypes, juce::File::getCurrentWorkingDirectory().getChildFile (argv[2]).getFullPathName());
        CHECK (oldTypes.size() == 1, "older GLIS scanned (%d found)", oldTypes.size());
        if (oldTypes.size() == 1)
        {
            const double sr = 48000.0;
            juce::String err;
            auto older = fm.createPluginInstance (*oldTypes[0], sr, 512, err);
            auto newer = fm.createPluginInstance (*types[0], sr, 512, err);
            if (older != nullptr && newer != nullptr)
            {
                std::printf ("  opening sets from %s %s\n", oldTypes[0]->name.toRawUTF8(), oldTypes[0]->version.toRawUTF8());
                auto setNorm = [&] (const char* name, float v) { if (auto* p = find (*older, name)) p->setValue (v); };
                auto choice = [&] (const char* name, int idx) { if (auto* p = find (*older, name)) p->setValue ((float) idx / (float) std::max (1, p->getNumSteps() - 1)); };
                auto openInNew = [&]
                {
                    pump (20);
                    juce::MemoryBlock saved; older->getStateInformation (saved);
                    newer->setStateInformation (saved.getData(), (int) saved.getSize());
                    pump (20);
                    return savedXml (*newer);
                };
                auto hasLegacy = [] (const juce::XmlElement& x)
                {
                    for (auto* e : x.getChildIterator())
                        if (e->hasTagName ("PARAM") && glis::legacy::isLegacyId (e->getStringAttribute ("id").toStdString())) return true;
                    return false;
                };

                // a 1-bar set: points 5 to 8 (beat 2) at half speed, points 25 to 32 (beat 4) backwards, a RPT step and a GLCH step
                choice ("Pattern", 0);
                for (int i = 0; i < 32; ++i)
                {
                    const int q = i / 8;
                    setNorm (("Point " + std::to_string (i + 1)).c_str(), glis::legacy::speedToLane (q == 1 ? 0.5f : (q == 3 ? -1.0f : 1.0f)));
                }
                choice ("Step 5", glis::legacy::chopRepeat);
                choice ("Step 13", glis::legacy::chopGlitch);
                auto x = openInNew();
                const auto blocksText = x != nullptr ? x->getStringAttribute ("blocks").toStdString() : std::string();
                const auto b = glis::Blocks::fromString (blocksText);
                CHECK (x != nullptr && ! hasLegacy (*x) && x->getStringAttribute ("convertedFrom").isNotEmpty(), "an old set opens without its old lane and steps, marked as converted");
                CHECK (b.isOn (glis::fxHalf, 12) && b.isOn (glis::fxRev, 28) && b.isOn (glis::fxRepeat, 8) && b.isOn (glis::fxGlitch, 24) && b.rowEmpty (glis::fxStop),
                       "its slow beat, backwards beat, RPT and GLCH steps are now HALF, REVERSE, REPEAT and GLITCH blocks (%s)", blocksText.c_str());
                {
                    newer->prepareToPlay (sr, 512);
                    Head head; newer->setPlayHead (&head);
                    bool ok = true;
                    const float pk = play (*newer, sr, 512, 4.0, true, &ok, 0.0, &head);
                    newer->setPlayHead (nullptr);
                    newer->releaseResources();
                    CHECK (ok && pk > 0.02f && pk <= kPeakLimit, "and it plays (peak %.3f)", pk);
                }
                // opened again: converted once, not twice
                {
                    juce::MemoryBlock s; newer->getStateInformation (s);
                    newer->setStateInformation (s.getData(), (int) s.getSize());
                    pump (20);
                    auto y = savedXml (*newer);
                    CHECK (y != nullptr && y->getStringAttribute ("blocks").toStdString() == blocksText, "saved and opened again, the blocks stay exactly the same");
                }

                // twenty old sets with every old setting at random: each opens and plays cleanly
                std::mt19937 rng (99);
                int good = 0, converted = 0;
                juce::String bad;
                for (int n = 0; n < 20; ++n)
                {
                    for (auto* p : older->getParameters())
                    {
                        const auto nm = p->getName (64);
                        if (nm.containsIgnoreCase ("put") || nm == "Bypass" || nm.startsWith ("MIDI CC")) continue;
                    {
                        float v = std::uniform_real_distribution<float> (0, 1) (rng);
                        if (p->isBoolean() || p->getNumSteps() == 2) v = v < 0.5f ? 0.0f : 1.0f;   // a switch gets on or off, as a DAW sends it
                        p->setValue (v);
                    }
                    }
                    auto z = openInNew();
                    const auto bz = glis::Blocks::fromString (z != nullptr ? z->getStringAttribute ("blocks").toStdString() : "");
                    converted += (z != nullptr && ! hasLegacy (*z) && ! bz.empty()) ? 1 : 0;
                    newer->prepareToPlay (sr, 512);
                    Head head; newer->setPlayHead (&head);
                    bool ok = true;
                    const float pk = play (*newer, sr, 512, 3.0, true, &ok, 0.0, &head);
                    newer->setPlayHead (nullptr);
                    newer->releaseResources();
                    if (ok && pk <= kPeakLimit) ++good; else bad << n << " (" << pk << ") ";
                }
                CHECK (converted == 20, "%d of 20 random old sets turn into blocks", converted);
                CHECK (good == 20, "%d of 20 random old sets play cleanly %s", good, bad.toRawUTF8());

                // the older GLIS's own factory presets (a text file of them, written from its source), saved in a set and opened here
                if (argc > 3)
                {
                    auto fresh = fm.createPluginInstance (*oldTypes[0], sr, 512, err);
                    juce::MemoryBlock freshState; fresh->getStateInformation (freshState);
                    juce::StringArray lines; lines.addLines (juce::File::getCurrentWorkingDirectory().getChildFile (argv[3]).loadFileAsString());
                    std::vector<std::pair<juce::String, std::vector<std::pair<juce::String, double>>>> oldPresets;
                    for (auto& l : lines)
                    {
                        if (l.startsWith ("# ")) oldPresets.push_back ({ l.substring (2), {} });
                        else if (l.containsChar ('=') && ! oldPresets.empty())
                            oldPresets.back().second.push_back ({ l.upToFirstOccurrenceOf ("=", false, false), l.fromFirstOccurrenceOf ("=", false, false).getDoubleValue() });
                    }
                    int opened = 0, played = 0, withBlocks = 0, missing = 0;
                    juce::String badP;
                    for (auto& [name, vals] : oldPresets)
                    {
                        auto ws = unwrap (freshState);
                        if (ws.plugin == nullptr) break;
                        for (auto& [id, v] : vals)
                        {
                            bool found = false;
                            for (auto* e : ws.plugin->getChildIterator())
                                if (e->hasTagName ("PARAM") && e->getStringAttribute ("id") == id) { e->setAttribute ("value", v); found = true; }
                            if (! found) ++missing;
                        }
                        auto st = rewrap (ws);
                        older->setStateInformation (st.getData(), (int) st.getSize());
                        auto z = openInNew();
                        const auto bz = glis::Blocks::fromString (z != nullptr ? z->getStringAttribute ("blocks").toStdString() : "");
                        opened += (z != nullptr && ! hasLegacy (*z)) ? 1 : 0;
                        withBlocks += bz.empty() ? 0 : 1;
                        newer->prepareToPlay (sr, 512);
                        Head head; newer->setPlayHead (&head);
                        bool ok = true;
                        const float pk = play (*newer, sr, 512, 4.0, true, &ok, 0.0, &head);
                        newer->setPlayHead (nullptr);
                        newer->releaseResources();
                        if (ok && pk > 0.01f && pk <= kPeakLimit) ++played; else if (badP.length() < 300) badP << name << " (" << pk << ") ";
                    }
                    const int n = (int) oldPresets.size();
                    CHECK (n >= 50 && missing == 0, "read %d presets from the older GLIS (%d settings it didn't know)", n, missing);
                    CHECK (opened == n, "%d of %d of them open here with the old lane and steps gone", opened, n);
                    CHECK (played == n, "%d of %d play cleanly %s", played, n, badP.toRawUTF8());
                    std::printf ("  %d of %d came out with blocks painted (the rest only changed the sound)\n", withBlocks, n);
                }
            }
        }
    }

    std::printf ("\n%d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
