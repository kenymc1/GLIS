#pragma once
#include "PluginProcessor.h"
#include "gui/GlisLookAndFeel.h"
#include "gui/Widgets.h"
#include "gui/TimeLane.h"
#include "gui/Panels.h"
#include "gui/PresetBar.h"
#include "gui/AboutSplash.h"

/** GLIS's window. Everything sits on a 1000 x 944 board that scales with the window. SIMPLE and FULL are two
    layouts of the same controls and the same sound. */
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
    /** SIMPLE or FULL (stored with the set). */
    void setView (bool simple);
    bool simpleShown() const { return simpleView; }
    glis::ui::TimeLane& getLane() { return lane; }
    glis::ui::PerformPanel& getPerform() { return perform; }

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
    void layoutView();
    void timerCallback() override;
    juce::String hoverText() const;
    void learnMenu (const std::string& paramId, juce::Component& target) override;
    glis::ui::AboutInfo makeAboutInfo();

    GlisAudioProcessor& proc;
    glis::ui::GlisLookAndFeel lnf;
    Board board { *this };
    LengthChips length;
    juce::TextButton simpleBtn { "SIMPLE" }, fullBtn { "FULL" };
    glis::ui::Knob input, output;
    glis::ui::PresetBar presetBar;
    glis::ui::TimeLane lane;
    glis::ui::ModesPanel modes;
    glis::ui::GrainsPanel grains;
    glis::ui::PerformPanel perform;
    glis::ui::ColourPanel colour;
    glis::ui::MasterPanel master;
    glis::ui::FxPanel fx;
    glis::ui::BigKnobsPanel bigKnobs;
    glis::ui::SimpleMasterPanel simpleMaster;
    glis::ui::LogoHotspot logoHotspot;
    std::unique_ptr<glis::ui::AboutSplash> about;
    LearnOverlay overlay { *this };
    juce::TooltipWindow tooltips { nullptr, 900 };

    juce::String info, tempoText, sigText;
    bool tempoSync = false, learning = false, simpleView = false;
    int learnTarget = -2;
    std::vector<int> shownMap;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GlisAudioProcessorEditor)
};
