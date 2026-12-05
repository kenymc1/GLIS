// GLIS - loads the built GLIS.vst3 the way a DAW does and plays audio through it.
// Usage: GlisHostTest /path/to/GLIS.vst3 [/path/to/an older GLIS.vst3, to check sets made with it sound the same]
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <cstdio>
#include <random>
#include <functional>
#include "Presets.h"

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
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo i; i.setIsPlaying (true); i.setBpm (bpm); i.setPpqPosition (ppq);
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
static void applyState (juce::AudioPluginInstance& inst, const std::vector<std::pair<std::string, float>>& values)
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
    auto s1 = rewrap (ws);
    inst.setStateInformation (s1.getData(), (int) s1.getSize());
    pump (20);
}

static const juce::StringArray moveNames { "Spinback", "Brake", "Half", "Repeat", "Reverse", "Glitch" };

static const glis::FactoryPreset* preset (const char* name)
{
    for (const auto& p : glis::factoryPresets()) if (juce::String (p.name) == name) return &p;
    return nullptr;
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

static float rmsDiff (const std::vector<float>& a, const std::vector<float>& b, size_t from)
{
    double s = 0.0; size_t n = 0;
    for (size_t i = from; i < std::min (a.size(), b.size()); ++i) { const double d = a[i] - b[i]; s += d * d; ++n; }
    return n > 0 ? (float) std::sqrt (s / (double) n) : 0.0f;
}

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
    std::printf ("  plugin: %s by %s, category %s\n", types[0]->name.toRawUTF8(), types[0]->manufacturerName.toRawUTF8(), types[0]->category.toRawUTF8());
    CHECK (! types[0]->isInstrument, "shows up as an audio effect, not an instrument");
    CHECK (types[0]->manufacturerName == "McEastlandAudio", "made by McEastlandAudio");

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
            CHECK (automatable >= 90 && automatable < 200, "%d GLIS parameters can be automated", automatable);
            // 0.4: the lane's nodes are saved with the set but aren't offered for automation
            auto* nodeCount = find (*inst, "Lane Nodes");
            CHECK (nodeCount != nullptr && find (*inst, "Node 64 Bend") != nullptr && ! nodeCount->isAutomatable() && ! find (*inst, "Node 1 Speed")->isAutomatable(),
                   "the lane's 64 nodes are saved with the set but kept off the automation list");
            CHECK (nodeCount != nullptr && nodeCount->getValue() < 0.001f, "a fresh GLIS starts with no nodes, so the 32 points play as before");
            CHECK (inst->getName() == "GLIS", "name is GLIS");
            CHECK (inst->acceptsMidi(), "takes MIDI, so keys can play the moves");
            CHECK (inst->getMainBusNumInputChannels() == 2 && inst->getMainBusNumOutputChannels() == 2, "stereo in, stereo out (%d in, %d out)",
                   inst->getMainBusNumInputChannels(), inst->getMainBusNumOutputChannels());
            CHECK (find (*inst, "Point 1") != nullptr && find (*inst, "Point 32") != nullptr && find (*inst, "Step 32") != nullptr && find (*inst, "Spinback") != nullptr,
                   "every lane point, chop step and move can be automated");
            juce::String firstEight;
            for (int i = 0; i < 8 && i < params.size(); ++i) firstEight << params[i]->getName (16) << (i < 7 ? ", " : "");
            CHECK (firstEight == "Speed, Size, Scatter, Pitch, Tape, Filter, Crush, Echo", "the first eight parameters are the FX row (%s)", firstEight.toRawUTF8());

            // 0.3: a fresh GLIS starts on the 1/16 grid with CATCH UP on
            auto* grid = find (*inst, "Grid");
            auto* catchUp = find (*inst, "Catch Up");
            CHECK (grid != nullptr && catchUp != nullptr && find (*inst, "Mode") != nullptr && find (*inst, "Macro 4") != nullptr,
                   "GRID, CATCH UP, MODE and the four macros can be automated");
            if (grid != nullptr && catchUp != nullptr)
            {
                CHECK (grid->getCurrentValueAsText() == "1/16" && catchUp->getValue() > 0.5f, "a fresh GLIS starts on the 1/16 grid with CATCH UP on (%s, %.0f)",
                       grid->getCurrentValueAsText().toRawUTF8(), catchUp->getValue());

                // a set saved with GLIS 0.2 has none of the new settings: it must play the way it did
                juce::MemoryBlock s0; inst->getStateInformation (s0);
                auto ws = unwrap (s0);
                if (ws.plugin != nullptr)
                {
                    juce::Array<juce::XmlElement*> drop;
                    for (auto* e : ws.plugin->getChildIterator())
                        if (e->hasTagName ("PARAM"))
                        {
                            const auto id = e->getStringAttribute ("id");
                            if (id == "grid" || id == "catch_up" || id == "mode" || id.startsWith ("macro_")) drop.add (e);
                        }
                    for (auto* e : drop) ws.plugin->removeChildElement (e, true);
                    auto s1 = rewrap (ws);
                    inst->setStateInformation (s1.getData(), (int) s1.getSize());
                    pump (50);
                    CHECK (drop.size() == 7 && grid->getCurrentValueAsText() == "Auto" && catchUp->getValue() < 0.5f && find (*inst, "Mode")->getValue() < 0.01f,
                           "a set from GLIS 0.2 opens on AUTO, CATCH UP off and no mode, so it plays as before (%s, %.0f)",
                           grid->getCurrentValueAsText().toRawUTF8(), catchUp->getValue());
                }
            }
        }

        inst->prepareToPlay (sr, 512);
        CHECK (inst->getLatencySamples() == 3, "%.0f Hz: reports %d samples of latency, so the DAW lines it up", sr, inst->getLatencySamples());
        {
            bool ok = true;
            const float silent = play (*inst, sr, 512, 0.5, false, &ok);
            CHECK (ok && silent < 1.0e-5f, "%.0f Hz: silent with silence going in (peak %g)", sr, silent);
            const float peak = play (*inst, sr, 512, 2.0, true, &ok, 0.5);
            CHECK (ok && peak > 0.05f && peak <= 1.2f, "%.0f Hz: your track passes through at normal speed (peak %.3f)", sr, peak);
        }
        inst->releaseResources();

        // a playing host, a busy lane and chops, at several block sizes, with automation flying
        for (int block : { 32, 441, 1024 })
        {
            inst->prepareToPlay (sr, block);
            Head head; inst->setPlayHead (&head);
            if (auto* fp = preset ("Scratch Hands")) applyState (*inst, fp->values);
            bool ok = true;
            std::mt19937 rng ((unsigned) block);
            const float peak = play (*inst, sr, block, 6.0, true, &ok, 0.0, &head, [&] (int k, juce::MidiBuffer& midi)
            {
                if (k % 7 == 0)
                {
                    auto* p = params[(int) (rng() % (unsigned) params.size())];
                    const auto nm = p->getName (64);
                    if (p->isAutomatable() && ! nm.containsIgnoreCase ("put") && nm != "Bypass")
                        p->setValue (std::uniform_real_distribution<float> (0, 1) (rng));
                }
                if (k % 50 == 10) midi.addEvent (juce::MidiMessage::noteOn (1, 48 + (int) (rng() % 6), (juce::uint8) 100), 0);
                if (k % 50 == 30) midi.addEvent (juce::MidiMessage::allNotesOff (1), 0);
            });
            CHECK (ok && peak > 0.02f && peak <= kPeakLimit, "%.0f Hz / %d-sample blocks: lane, chops, moves and automation all at once stay sound (peak %.3f)", sr, block, peak);
            applyState (*inst, {});
            const float after = play (*inst, sr, block, 3.0, true, &ok, 1.5, &head);
            CHECK (ok && after > 0.05f && after <= 1.2f, "%.0f Hz / %d-sample blocks: back to your track at normal speed afterwards (peak %.3f)", sr, block, after);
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
                if (auto* fp = preset ("Tape Stop Bar")) applyState (*inst, fp->values);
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

            // the pad keys: E2 plays REVERSE, so does E in other octaves, a key outside the six does nothing
            {
                const auto plain = capture (*inst, sr, 3.0);
                const auto again = capture (*inst, sr, 3.0);
                const auto rev = capture (*inst, sr, 3.0, [] (int k, juce::MidiBuffer& m)
                { if (k == 100) m.addEvent (juce::MidiMessage::noteOn (1, 52, (juce::uint8) 100), 0); if (k == 220) m.addEvent (juce::MidiMessage::noteOff (1, 52), 0); });
                const auto revUp = capture (*inst, sr, 3.0, [] (int k, juce::MidiBuffer& m)
                { if (k == 100) m.addEvent (juce::MidiMessage::noteOn (1, 64, (juce::uint8) 100), 0); if (k == 220) m.addEvent (juce::MidiMessage::noteOff (1, 64), 0); });
                const auto revDown = capture (*inst, sr, 3.0, [] (int k, juce::MidiBuffer& m)
                { if (k == 100) m.addEvent (juce::MidiMessage::noteOn (1, 28, (juce::uint8) 100), 0); if (k == 220) m.addEvent (juce::MidiMessage::noteOff (1, 28), 0); });
                const auto other = capture (*inst, sr, 3.0, [] (int k, juce::MidiBuffer& m)
                { if (k == 100) m.addEvent (juce::MidiMessage::noteOn (1, 55, (juce::uint8) 100), 0); if (k == 220) m.addEvent (juce::MidiMessage::noteOff (1, 55), 0); });
                const auto tap = capture (*inst, sr, 3.0, [] (int k, juce::MidiBuffer& m)
                { if (k == 100) { m.addEvent (juce::MidiMessage::noteOn (1, 52, (juce::uint8) 100), 0); m.addEvent (juce::MidiMessage::noteOff (1, 52), 200); } });
                const float same = rmsDiff (plain, again, 0), moved = rmsDiff (plain, rev, 100 * 512), none = rmsDiff (plain, other, 0);
                CHECK (same < 1.0e-5f, "two plays from the same start come out the same (rms diff %g)", same);
                CHECK (moved > 0.02f, "E2 plays REVERSE and changes the sound (rms diff %.3f)", moved);
                CHECK (rmsDiff (rev, revUp, 0) < 1.0e-5f && rmsDiff (rev, revDown, 0) < 1.0e-5f,
                       "E3 and E0 (Live's names) play REVERSE exactly like E2 (rms diff %g, %g)", rmsDiff (rev, revUp, 0), rmsDiff (rev, revDown, 0));
                CHECK (none < 1.0e-5f, "G2, outside the six pad keys, changes nothing (rms diff %g)", none);
                {
                    // the tap waits for the next 1/16 line, then plays REVERSE for a 1/16
                    std::vector<float> pw (plain.begin() + 100 * 512, plain.begin() + 125 * 512), tw (tap.begin() + 100 * 512, tap.begin() + 125 * 512);
                    std::vector<float> pl (plain.begin() + 140 * 512, plain.end()), tl (tap.begin() + 140 * 512, tap.end());
                    std::vector<float> rw (rev.begin() + 100 * 512, rev.begin() + 125 * 512);
                    const float during = rmsDiff (pw, tw, 0), held = rmsDiff (pw, rw, 0), later = rmsDiff (pl, tl, 0);
                    CHECK (during > 0.25f * held && later < 2.0e-3f,
                           "a quick tap on E2, let go within the same block, plays a 1/16 of REVERSE and lets go (rms diff %.3f, held %.3f, after %.5f)", during, held, later);
                }
                inst->releaseResources();
            }

            // every factory preset plays: loaded the way a saved set would bring it back
            {
                inst->prepareToPlay (sr, 512);
                int good = 0, total = 0; juce::String bad;
                for (const auto& fp : glis::factoryPresets())
                {
                    ++total;
                    applyState (*inst, fp.values);
                    Head head; inst->setPlayHead (&head);
                    bool ok = true;
                    const float pk = play (*inst, sr, 512, 4.0, true, &ok, 0.0, &head);
                    inst->setPlayHead (nullptr);
                    if (ok && pk > 0.01f && pk <= kPeakLimit) ++good; else bad << fp.name << " (" << pk << ") ";
                }
                CHECK (good == total && total >= 18, "all %d factory presets play cleanly %s", total, bad.toRawUTF8());
                applyState (*inst, {});
            }

            // state round trip (what a DAW saves in a set)
            auto isMove = [] (juce::AudioProcessorParameter* p) { return moveNames.contains (p->getName (64)); };
            for (auto* p : params)
                if (p->isAutomatable() && ! isMove (p))
                    p->setValueNotifyingHost ((p->isBoolean() || p->getNumSteps() == 2) ? 1.0f : 0.37f);
            pump (200);
            play (*inst, sr, 512, 0.05, false);
            juce::MemoryBlock state; inst->getStateInformation (state);
            inst->setStateInformation (state.getData(), (int) state.getSize());   // lets choices settle on their steps
            pump (200);
            std::vector<float> saved; for (auto* p : params) saved.push_back (p->getValue());
            for (auto* p : params) if (p->isAutomatable() && ! isMove (p)) p->setValueNotifyingHost ((p->isBoolean() || p->getNumSteps() == 2) ? 0.0f : 0.9f);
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
            CHECK (maxDiff < 1.0e-3f && checked >= 80, "save and reload restores every parameter (max diff %g, %d checked, %zu bytes)", maxDiff, checked, state.getSize());

            // a move is a moment: a set saved while a pad is held opens with it let go
            {
                auto* spin = find (*inst, "Spinback");
                spin->setValueNotifyingHost (1.0f);
                pump (20);
                juce::MemoryBlock s; inst->getStateInformation (s);
                auto ws = unwrap (s);
                bool off = false;
                if (ws.plugin != nullptr)
                    for (auto* e : ws.plugin->getChildIterator())
                        if (e->hasTagName ("PARAM") && e->getStringAttribute ("id") == "mv_spin") off = e->getDoubleAttribute ("value") < 0.5;
                CHECK (ws.plugin != nullptr && ws.plugin->hasTagName ("GLIS"), "GLIS's own state is readable XML inside the VST3 state");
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
                if (auto* fp = preset ("Backspin Tail")) applyState (*inst, fp->values);
                play (*inst, sr, 512, 3.0, true, nullptr, 0.0, &head, [&] (int k, juce::MidiBuffer& m)
                {
                    if (k == 30) m.addEvent (juce::MidiMessage::noteOn (1, 48, (juce::uint8) 100), 0);
                    if (k == 80) m.addEvent (juce::MidiMessage::noteOff (1, 48), 0);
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
    // sets and presets made with an older GLIS: its saved state, opened in this GLIS, plays sample for sample the same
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
                std::printf ("  comparing with %s %s\n", oldTypes[0]->name.toRawUTF8(), oldTypes[0]->version.toRawUTF8());
                auto render = [&] (juce::AudioPluginInstance& inst, bool pads)
                {
                    inst.prepareToPlay (sr, 512);
                    Head head; inst.setPlayHead (&head);
                    std::vector<float> out;
                    juce::AudioBuffer<float> buf (bufferChannels (inst), 512);
                    juce::MidiBuffer midi;
                    for (int k = 0; k < (int) (sr * 6.0) / 512; ++k)
                    {
                        midi.clear();
                        if (pads)
                        {
                            // tap and hold every pad in turn, GLITCH (F2) last
                            static const int on[] = { 40, 80, 120, 160, 200, 240 }, len[] = { 30, 3, 25, 18, 1, 30 };
                            for (int m = 0; m < 6; ++m)
                            {
                                if (k == on[m]) midi.addEvent (juce::MidiMessage::noteOn (1, 48 + m, (juce::uint8) 100), 100);
                                if (k == on[m] + len[m]) midi.addEvent (juce::MidiMessage::noteOff (1, 48 + m), 300);
                            }
                        }
                        fillInput (buf, mainChannels (inst), sr, (long long) k * 512, true);
                        inst.processBlock (buf, midi);
                        for (int i = 0; i < 512; ++i) { out.push_back (buf.getSample (0, i)); out.push_back (buf.getSample (std::min (1, buf.getNumChannels() - 1), i)); }
                        head.ppq += 512 / sr * (head.bpm / 60.0);
                    }
                    inst.setPlayHead (nullptr);
                    inst.releaseResources();
                    return out;
                };
                int same = 0, total = 0; juce::String diff;
                float worst = 0.0f;
                for (const auto& fp : glis::factoryPresets())
                {
                    for (bool pads : { false, true })
                    {
                        ++total;
                        applyState (*older, fp.values);
                        juce::MemoryBlock saved; older->getStateInformation (saved);
                        newer->setStateInformation (saved.getData(), (int) saved.getSize());
                        pump (20);
                        const auto a = render (*older, pads), b = render (*newer, pads);
                        float d = 0.0f;
                        for (size_t i = 0; i < std::min (a.size(), b.size()); ++i) d = std::max (d, std::abs (a[i] - b[i]));
                        worst = std::max (worst, d);
                        if (a.size() == b.size() && d == 0.0f) ++same; else if (diff.length() < 300) diff << fp.name << (pads ? " +pads" : "") << " (" << d << ") ";
                    }
                }
                // and the check can see a change: the new glitch (JUMP) against the old one
                {
                    applyState (*older, {});
                    applyState (*newer, { { "gl_mode", 1.0f } });
                    const auto a = render (*older, true), b = render (*newer, true);
                    float d = 0.0f;
                    for (size_t i = 0; i < std::min (a.size(), b.size()); ++i) d = std::max (d, std::abs (a[i] - b[i]));
                    CHECK (d > 0.01f, "the new JUMP glitch sounds different from the old one, so this comparison can hear a change (%.3f)", d);
                }
                CHECK (same == total, "%d of %d older sets (every factory preset, with and without the pads) play sample for sample the same, worst %.6f %s",
                       same, total, worst, diff.toRawUTF8());
            }
        }
    }

    std::printf ("\n%d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
