#pragma once
#include "Widgets.h"

class GlisAudioProcessor;

namespace glis::ui
{
/** A small badge with a number, for the CONTROLLER knobs. */
void numberBadge (juce::Graphics& g, juce::Rectangle<float> r, int n, bool blue, bool on = true);

/** MODES: one click sets up a kind of sound, and four macro knobs play it. */
class ModesPanel final : public juce::Component
{
public:
    explicit ModesPanel (GlisAudioProcessor& p);
    void paint (juce::Graphics&) override;
    void resized() override;
    void update();
private:
    GlisAudioProcessor& proc;
    ChoiceChips mode;
    juce::OwnedArray<Knob> macros;
    int shownMode = -1;
};

/** A small tag in a panel's corner saying a mode is shaping it. */
void modeTag (juce::Graphics& g, float right, float y, int mode);

/** GRAINS: how the audio is cut up and glued back. */
class GrainsPanel final : public juce::Component
{
public:
    explicit GrainsPanel (GlisAudioProcessor& p);
    void paint (juce::Graphics&) override;
    void resized() override;
    void update();
private:
    GlisAudioProcessor& proc;
    int shownMode = 0;
    Knob size, smooth, scatter, pitch, regrab, width;
    ChoiceChips keepKey;
    LockButton lock;
};

/** One hold pad. */
class MovePad final : public juce::Component, public juce::SettableTooltipClient, public Learnable
{
public:
    MovePad (GlisAudioProcessor& p, int move);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void update (int key);
private:
    GlisAudioProcessor& proc;
    const int move;
    bool down = false, lit = false, waiting = false, held = false;
    int key = 48;
    float pulse = 0.0f;
};

/** MOVES: six pads, QUANTISE and LATCH. */
class MovesPanel final : public juce::Component
{
public:
    explicit MovesPanel (GlisAudioProcessor& p);
    void paint (juce::Graphics&) override;
    void resized() override;
    void update();
private:
    GlisAudioProcessor& proc;
    juce::OwnedArray<MovePad> pads;
    ChoiceChips quantise;
    ParamToggle latch;
    juce::String shownKeys, lastNoteText;
    int hitsSeen = 0;
    float midiGlow = 0.0f;
    bool keyLearn = false;
};

/** A pill switch bound to an on/off parameter. */
class Switch final : public juce::Button, public Learnable
{
public:
    Switch (APVTS& s, const std::string& paramId);
    void paintButton (juce::Graphics&, bool over, bool down) override;
    const std::string id;
private:
    std::unique_ptr<APVTS::ButtonAttachment> attach;
    LearnClick learn { *this, id };
};

/** COLOUR: tape, crush, filter and echo, each with a switch and an amount. */
class ColourPanel final : public juce::Component
{
public:
    explicit ColourPanel (GlisAudioProcessor& p);
    void paint (juce::Graphics&) override;
    void resized() override;
    void update();
private:
    struct Row
    {
        Row (GlisAudioProcessor& p, const std::string& on, const std::string& amt, juce::String t, juce::String s);
        Switch sw;
        Knob knob;
        juce::String title, sub;
    };
    GlisAudioProcessor& proc;
    std::array<std::unique_ptr<Row>, 4> rows;
    std::array<bool, 4> shownOn {};
    int shownMode = 0;
    LockButton lock;
};

/** The warped sound against the dry track, as two small waveforms. Drag it into your DAW to drop the last
    pattern GLIS played there as audio. */
class WetDryView final : public juce::Component, public juce::TooltipClient
{
public:
    explicit WetDryView (GlisAudioProcessor& p) : proc (p) { setMouseCursor (juce::MouseCursor::DraggingHandCursor); }
    void paint (juce::Graphics&) override;
    void update();
    juce::String getTooltip() override;
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    /** For the tests: makes the file a drag would hand out. */
    juce::Result makeFile (juce::File& made) { return startFile (made); }
private:
    juce::Result startFile (juce::File& made);
    void note (const juce::String& s, bool good);
    GlisAudioProcessor& proc;
    std::array<float, 48> wet {}, dry {};
    int readPos = -1;
    bool dragging = false, popup = false;
    float flash = 0.0f;
    bool flashGood = true;
    juce::String status;
    juce::uint32 statusUntil = 0;
};

/** MASTER: LOW KEEP, DUCK, TONE, the wet/dry view and MIX. */
class MasterPanel final : public juce::Component
{
public:
    explicit MasterPanel (GlisAudioProcessor& p);
    void paint (juce::Graphics&) override;
    void resized() override;
    void update() { view.update(); }
private:
    GlisAudioProcessor& proc;
    Knob lowKeep, duck, tone, mix;
    WetDryView view;
};

/** CONTROLLER: the eight controls a keyboard's knobs land on first, and MIDI LEARN. */
class ControllerPanel final : public juce::Component
{
public:
    explicit ControllerPanel (GlisAudioProcessor& p);
    void paint (juce::Graphics&) override;
    void resized() override;
    void update();
    juce::TextButton learn { "MIDI LEARN" };
private:
    GlisAudioProcessor& proc;
    juce::OwnedArray<Knob> knobs;
    juce::String footer;
};
} // namespace glis::ui
