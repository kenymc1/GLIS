#pragma once
#include "PluginProcessor.h"
#include "gui/GlisLookAndFeel.h"
#include "gui/Widgets.h"
#include "gui/TimeLane.h"
#include "gui/Panels.h"
#include "gui/PresetBar.h"
#include "gui/AboutSplash.h"

/** GLIS's window. Everything sits on a 1000 x 890 board that scales with the window. */
class GlisAudioProcessorEditor final : public juce::AudioProcessorEditor, private juce::Timer, private glis::ui::LearnHost
{
public:
    explicit GlisAudioProcessorEditor (GlisAudioProcessor&);
    ~GlisAudioProcessorEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

    static constexpr int designW = 1000, designH = 890;

    /** For the tests: opens the About splash as a click on the logo would. */
    void openAbout() { if (about != nullptr) about->show(); }
    bool aboutShowing() const { return about != nullptr && about->isVisible(); }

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

    void paintBoard (juce::Graphics&);
    void timerCallback() override;
    juce::String hoverText() const;
    void learnMenu (const std::string& paramId, juce::Component& target) override;
    glis::ui::AboutInfo makeAboutInfo();

    GlisAudioProcessor& proc;
    glis::ui::GlisLookAndFeel lnf;
    Board board { *this };
    glis::ui::ChoiceChips pattern;
    glis::ui::Knob input, output;
    glis::ui::PresetBar presetBar;
    glis::ui::TimeLane lane;
    glis::ui::ModesPanel modes;
    glis::ui::GrainsPanel grains;
    glis::ui::MovesPanel moves;
    glis::ui::ColourPanel colour;
    glis::ui::MasterPanel master;
    glis::ui::ControllerPanel controller;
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
