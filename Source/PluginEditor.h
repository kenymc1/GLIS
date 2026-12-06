#pragma once
#include "PluginProcessor.h"
#include "gui/GlisLookAndFeel.h"
#include "gui/Widgets.h"
#include "gui/Panels.h"
#include "gui/PresetBar.h"
#include "gui/AboutSplash.h"

/** GLIS's window. Everything sits on a 1000 x 944 board that scales with the window: the SEQUENCER, the PADS,
    MODES and the eight SOUND knobs, all on one screen. */
class GlisAudioProcessorEditor final : public juce::AudioProcessorEditor, private juce::Timer, private glis::ui::LearnHost
{
public:
    explicit GlisAudioProcessorEditor (GlisAudioProcessor&);
    ~GlisAudioProcessorEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

    static constexpr int designW = 1000, designH = 944;

    /** For the tests: opens the About splash as a click on the logo would. */
    void openAbout() { if (about != nullptr) about->show(); }
    bool aboutShowing() const { return about != nullptr && about->isVisible(); }
    glis::ui::SequencerPanel& getSequencer() { return seq; }
    glis::ui::PadsPanel& getPads() { return pads; }

private:
    class Board final : public juce::Component
    {
    public:
        explicit Board (GlisAudioProcessorEditor& e) : ed (e) {}
        void paint (juce::Graphics& g) override { ed.paintBoard (g); }
        GlisAudioProcessorEditor& ed;
    };
    /** Marks every control while MIDI learn is on, and shows which knob moves each one. */
    class LearnOverlay final : public juce::Component
    {
    public:
        explicit LearnOverlay (GlisAudioProcessorEditor& e) : ed (e) { setInterceptsMouseClicks (false, false); }
        void paint (juce::Graphics&) override;
        GlisAudioProcessorEditor& ed;
    };

    /** LENGTH: 1, 2, 4, 8 or 16 bars. 8 and 16 have their own setting, so sets made before 0.5 keep theirs. */
    class LengthChips final : public juce::Component
    {
    public:
        explicit LengthChips (GlisAudioProcessor& p);
        void resized() override;
        void update();
    private:
        GlisAudioProcessor& proc;
        juce::OwnedArray<juce::TextButton> buttons;
        int shown = -1;
    };

    void paintBoard (juce::Graphics&);
    void timerCallback() override;
    juce::String hoverText() const;
    void learnMenu (const std::string& paramId, juce::Component& target) override;
    glis::ui::AboutInfo makeAboutInfo();

    GlisAudioProcessor& proc;
    glis::ui::GlisLookAndFeel lnf;
    Board board { *this };
    LengthChips length;
    glis::ui::Knob input, output;
    glis::ui::PresetBar presetBar;
    glis::ui::SequencerPanel seq;
    glis::ui::PadsPanel pads;
    glis::ui::ModesPanel modes;
    glis::ui::SoundPanel sound;
    glis::ui::WetDryView dragOut;
    glis::ui::LogoHotspot logoHotspot;
    std::unique_ptr<glis::ui::AboutSplash> about;
    LearnOverlay overlay { *this };
    juce::TooltipWindow tooltips { nullptr, 900 };

    juce::String info, tempoText, sigText;
    bool tempoSync = false, learning = false;
    int learnTarget = -2;
    std::vector<int> shownMap;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GlisAudioProcessorEditor)
};
