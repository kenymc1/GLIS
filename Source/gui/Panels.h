#pragma once
#include "Widgets.h"

class GlisAudioProcessor;

namespace glis::ui
{
/** A small badge with a number, for the CONTROLLER knobs. */
void numberBadge (juce::Graphics& g, juce::Rectangle<float> r, int n, bool blue, bool on = true);
/** The same badge in its own colour (the FX row). */
void numberBadge (juce::Graphics& g, juce::Rectangle<float> r, int n, juce::Colour c);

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

/** One PERFORM pad: hold it (or play its key) and its move plays over the pattern, landing on the beat.
    Each pad has its own HOLD length and a ••• menu; GLITCH also has a dice and its own settings card. */
class PerformPad final : public juce::Component, public juce::SettableTooltipClient, public Learnable
{
public:
    PerformPad (GlisAudioProcessor& p, int move);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void update (int key, bool simple);
    std::function<void()> onSettings, onShowRow;
    juce::Rectangle<int> settingsArea() const { return dots.getBounds(); }
private:
    struct Dots final : public juce::Button
    {
        Dots (juce::Colour c, bool dice) : juce::Button ("..."), colour (c), isDice (dice) {}
        void paintButton (juce::Graphics&, bool over, bool down) override;
        juce::Colour colour;
        bool isDice;
    };
    GlisAudioProcessor& proc;
    const int move;
    ChoiceBox hold;
    Dots dots, dice;
    bool down = false, lit = false, waiting = false, held = false, simple = false;
    int key = 48;
    float pulse = 0.0f;
    void menu();
};

/** GLITCH's own settings, in a card that pops out of its pad. */
class GlitchCard final : public juce::Component
{
public:
    explicit GlitchCard (GlisAudioProcessor& p);
    ~GlitchCard() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
private:
    struct Ticker final : public juce::Timer { std::function<void()> f; void timerCallback() override { if (f) f(); } } ticker;
    float freqToX (float hz) const;
    float xToFreq (float x) const;
    juce::Rectangle<float> barArea() const { return { 104.0f, 164.0f, (float) getWidth() - 128.0f, 8.0f }; }
    GlisAudioProcessor& proc;
    ChoiceChips mode;
    juce::TextButton dice { "NEW" };
    ParamToggle lock;
    Knob chaos, range, rate, accel, spread;
    int dragThumb = -1, seedShown = -1;
    float loShown = 0.0f, hiShown = 0.0f;
};

/** PERFORM: six pads, LATCH, QUANT, and the pad keys. */
class PerformPanel final : public juce::Component
{
public:
    explicit PerformPanel (GlisAudioProcessor& p);
    void paint (juce::Graphics&) override;
    void resized() override;
    void update();
    void setSimple (bool s) { if (s != simple) { simple = s; resized(); repaint(); } }
    std::function<void (int pad)> onShowRow;
    /** Opens the GLITCH card (also for the tests). */
    void openGlitchCard();
private:
    GlisAudioProcessor& proc;
    juce::OwnedArray<PerformPad> pads;
    ParamToggle latch;
    ChoiceBox quant;
    juce::TextButton keys;
    juce::String shownKeys, lastNoteText;
    int hitsSeen = 0;
    float midiGlow = 0.0f;
    bool keyLearn = false, simple = false;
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

/** FX: the eight controls a keyboard's first eight knobs land on, each with its number and colour, and MIDI LEARN. */
class FxPanel final : public juce::Component
{
public:
    explicit FxPanel (GlisAudioProcessor& p);
    void paint (juce::Graphics&) override;
    void resized() override;
    void update();
    static juce::Colour colourFor (int i);
    juce::TextButton learn { "MIDI LEARN" };
private:
    GlisAudioProcessor& proc;
    juce::OwnedArray<Knob> knobs;
    juce::StringArray shown;
};

/** SIMPLE's five big knobs: BEND, CHOP, TAPE, DIRT and SPACE, each moving several things at once. */
class BigKnobsPanel final : public juce::Component
{
public:
    explicit BigKnobsPanel (GlisAudioProcessor& p);
    void paint (juce::Graphics&) override;
    void resized() override;
    void update();
    static juce::Colour colourFor (int i);
private:
    GlisAudioProcessor& proc;
    juce::OwnedArray<Knob> knobs;
};

/** SIMPLE's MASTER: MIX and LOW KEEP. */
class SimpleMasterPanel final : public juce::Component
{
public:
    explicit SimpleMasterPanel (GlisAudioProcessor& p);
    void paint (juce::Graphics&) override;
    void resized() override;
private:
    Knob mix, lowKeep;
};
} // namespace glis::ui
