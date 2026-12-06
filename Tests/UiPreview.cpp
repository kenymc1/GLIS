// GLIS - opens the built GLIS.vst3 in a window and plays a track through it in real time at 128 BPM,
// so the screen can be checked (and screenshotted) without a DAW.
// Usage: GlisUiPreview /path/to/GLIS.vst3 [seconds] [width] [preset=Name] [Param Name=0..1 ...] [hold=Pad Name@seconds] [blocks="row:start:len ..."] [shot=out.png]
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <cstdio>
#include "Presets.h"

struct Head final : juce::AudioPlayHead
{
    std::atomic<double> ppq { 0.0 };
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo i; i.setIsPlaying (true); i.setBpm (128.0); i.setPpqPosition (ppq.load());
        i.setTimeSignature (TimeSignature { 4, 4 }); return i;
    }
};

class Player final : public juce::Thread
{
public:
    Player (juce::AudioPluginInstance& p, double rate, Head& h) : juce::Thread ("player"), plug (p), sr (rate), head (h) {}
    void run() override
    {
        const int block = 512;
        juce::AudioBuffer<float> buf (std::max (2, std::max (plug.getTotalNumInputChannels(), plug.getTotalNumOutputChannels())), block);
        juce::MidiBuffer midi;
        long long pos = 0;
        auto next = juce::Time::getMillisecondCounterHiRes();
        const double tau = juce::MathConstants<double>::twoPi;
        while (! threadShouldExit())
        {
            buf.clear();
            // a four-on-the-floor thump under a pulsing chord
            for (int i = 0; i < block; ++i)
            {
                const double t = (double) (pos + i) / sr;
                const double beat = std::fmod (t * 128.0 / 60.0, 1.0) * 60.0 / 128.0;
                const double kick = std::exp (-beat * 18.0) * std::sin (tau * (50.0 + 90.0 * std::exp (-beat * 30.0)) * beat);
                const double env = 0.55 + 0.45 * std::sin (tau * 0.4 * t);
                const float x = (float) (0.35 * kick + 0.1 * env * (std::sin (tau * 220.0 * t) + std::sin (tau * 261.6 * t) + std::sin (tau * 329.6 * t)));
                buf.setSample (0, i, x); buf.setSample (1, i, x);
            }
            plug.processBlock (buf, midi);
            pos += block;
            head.ppq = (double) pos / sr * (128.0 / 60.0);
            next += block * 1000.0 / sr;
            const auto wait = next - juce::Time::getMillisecondCounterHiRes();
            if (wait > 0) juce::Thread::sleep ((int) wait);
        }
    }
private:
    juce::AudioPluginInstance& plug;
    double sr;
    Head& head;
};

/** Loads a factory preset into the plugin's saved state, the way a set would bring it back. */
static void loadPreset (juce::AudioPluginInstance& inst, const juce::String& name)
{
    const glis::FactoryPreset* fp = nullptr;
    for (const auto& p : glis::factoryPresets()) if (name == p.name) fp = &p;
    if (fp == nullptr) { std::printf ("no preset called %s\n", name.toRawUTF8()); return; }
    juce::MemoryBlock s0; inst.getStateInformation (s0);
    auto host = juce::AudioProcessor::getXmlFromBinary (s0.getData(), (int) s0.getSize());
    if (host == nullptr) return;
    auto* ic = host->getChildByName ("IComponent");
    juce::MemoryBlock comp;
    if (ic == nullptr || ! comp.fromBase64Encoding (ic->getAllSubText()) || comp.getSize() < 8) return;
    auto plugin = juce::AudioProcessor::getXmlFromBinary (comp.getData(), (int) comp.getSize());
    const auto len = (size_t) 8 + (size_t) juce::ByteOrder::littleEndianInt (static_cast<const char*> (comp.getData()) + 4);
    juce::MemoryBlock trailer;
    if (len < comp.getSize()) trailer.append (static_cast<const char*> (comp.getData()) + len, comp.getSize() - len);
    if (plugin == nullptr) return;
    for (auto* e : plugin->getChildIterator())
        if (e->hasTagName ("PARAM"))
            for (const auto& d : glis::paramDefs())
                if (d.id == e->getStringAttribute ("id").toStdString())
                {
                    float v = d.def;
                    for (auto& kv : fp->values) if (kv.first == d.id) v = kv.second;
                    e->setAttribute ("value", v);
                }
    plugin->setAttribute ("presetName", fp->name);
    plugin->setAttribute ("blocks", juce::String (fp->blocks));
    juce::MemoryBlock c2;
    juce::AudioProcessor::copyXmlToBinary (*plugin, c2);
    c2.append (trailer.getData(), trailer.getSize());
    ic->deleteAllChildElements();
    ic->addTextElement (c2.toBase64Encoding());
    juce::MemoryBlock out;
    juce::AudioProcessor::copyXmlToBinary (*host, out);
    inst.setStateInformation (out.getData(), (int) out.getSize());
}

int main (int argc, char** argv)
{
    if (argc < 2) { std::printf ("usage: GlisUiPreview GLIS.vst3 [seconds] [width] [preset=Name] [Param=value ...] [hold=Pad Name@seconds] [blocks=row:start:len,...] [shot=out.png]\n"); return 2; }
    const double seconds = argc > 2 ? std::atof (argv[2]) : 6.0;
    const int width = argc > 3 ? std::atoi (argv[3]) : 1000;
    juce::ScopedJuceInitialiser_GUI gui;
    juce::AudioPluginFormatManager fm;
    fm.addFormat (new juce::VST3PluginFormat());
    juce::OwnedArray<juce::PluginDescription> types;
    juce::VST3PluginFormat().findAllTypesForFile (types, juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]).getFullPathName());
    if (types.isEmpty()) { std::printf ("could not load the plugin\n"); return 1; }
    const double sr = 48000.0;
    juce::String err;
    auto inst = fm.createPluginInstance (*types[0], sr, 512, err);
    if (! inst) { std::printf ("%s\n", err.toRawUTF8()); return 1; }
    inst->prepareToPlay (sr, 512);

    juce::String shotPath;
    double goAt = -1.0;
    juce::AudioProcessorParameter* go = nullptr;
    for (int a = 4; a < argc; ++a)
    {
        const auto kv = juce::String (argv[a]);
        const auto name = kv.upToFirstOccurrenceOf ("=", false, false), value = kv.fromFirstOccurrenceOf ("=", false, false);
        if (name == "shot") { shotPath = value; continue; }
        if (name == "preset") { loadPreset (*inst, value); continue; }
        if (name == "blocks")
        {
            // the painted blocks live in GLIS's own state, not in a parameter
            juce::MemoryBlock st; inst->getStateInformation (st);
            auto host = juce::AudioProcessor::getXmlFromBinary (st.getData(), (int) st.getSize());
            juce::MemoryBlock comp;
            if (auto* c = host != nullptr ? host->getChildByName ("IComponent") : nullptr; c != nullptr && comp.fromBase64Encoding (c->getAllSubText()))
            {
                auto plugin = juce::AudioProcessor::getXmlFromBinary (comp.getData(), (int) comp.getSize());
                const auto len = (size_t) 8 + (size_t) juce::ByteOrder::littleEndianInt (static_cast<const char*> (comp.getData()) + 4);
                juce::MemoryBlock trailer;
                if (len < comp.getSize()) trailer.append (static_cast<const char*> (comp.getData()) + len, comp.getSize() - len);
                if (plugin != nullptr)
                {
                    plugin->setAttribute ("blocks", value);
                    juce::MemoryBlock nc; juce::AudioProcessor::copyXmlToBinary (*plugin, nc);
                    nc.append (trailer.getData(), trailer.getSize());
                    c->deleteAllChildElements(); c->addTextElement (nc.toBase64Encoding());
                    juce::MemoryBlock out; juce::AudioProcessor::copyXmlToBinary (*host, out);
                    inst->setStateInformation (out.getData(), (int) out.getSize());
                }
            }
            continue;
        }
        if (name == "hold")
        {
            for (auto* p : inst->getParameters()) if (p->getName (64) == value.upToFirstOccurrenceOf ("@", false, false)) go = p;
            goAt = value.fromFirstOccurrenceOf ("@", false, false).getDoubleValue();
            continue;
        }
        bool found = false;
        for (auto* p : inst->getParameters())
            if (p->getName (64) == name) { p->setValueNotifyingHost (value.getFloatValue()); found = true; }
        if (! found) std::printf ("no parameter called %s\n", name.toRawUTF8());
    }
    juce::MessageManager::getInstance()->runDispatchLoopUntil (100);

    Head head;
    inst->setPlayHead (&head);
    Player player (*inst, sr, head);
    player.startThread();
    juce::DocumentWindow win ("GLIS", juce::Colours::black, 0, false);
    win.setUsingNativeTitleBar (false);
    auto* ed = inst->createEditorIfNeeded();
    if (width != ed->getWidth()) ed->setSize (width, width * ed->getHeight() / ed->getWidth());
    if (shotPath.isEmpty())
    {
        win.addToDesktop();
        win.setContentNonOwned (ed, true);
        win.setTopLeftPosition (0, 0);
        win.setVisible (true);
    }
    auto* mm = juce::MessageManager::getInstance();
    if (goAt >= 0.0 && go != nullptr)
    {
        mm->runDispatchLoopUntil ((int) (goAt * 1000.0));
        go->setValueNotifyingHost (1.0f);   // held until the shot is taken
        mm->runDispatchLoopUntil (std::max (0, (int) ((seconds - goAt) * 1000.0)));
    }
    else
        mm->runDispatchLoopUntil ((int) (seconds * 1000.0));
    if (shotPath.isNotEmpty())
    {
        ed->setVisible (true);
        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
        juce::File f (juce::File::getCurrentWorkingDirectory().getChildFile (shotPath));
        f.deleteFile();
        juce::FileOutputStream os (f);
        juce::PNGImageFormat().writeImageToStream (img, os);
    }
    if (go != nullptr) go->setValueNotifyingHost (0.0f);
    std::printf ("READY\n"); std::fflush (stdout);
    mm->runDispatchLoopUntil (500);
    player.stopThread (2000);
    inst->setPlayHead (nullptr);
    win.clearContentComponent();
    delete ed;
    return 0;
}
