#pragma once
#include "Widgets.h"
#include "../dsp/Blocks.h"

class GlisAudioProcessor;

namespace glis::ui
{
/** A small number badge in a colour (the SOUND knobs: they're the eight knobs on your keyboard). */
void numberBadge (juce::Graphics& g, juce::Rectangle<float> r, int n, juce::Colour c);

/** A little dice: rolls something new. */
class DiceButton final : public juce::Button
{
public:
    explicit DiceButton (juce::Colour c) : juce::Button ("dice"), colour (c) { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    void paintButton (juce::Graphics&, bool over, bool down) override;
    juce::Colour colour;
};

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

/** REC (0.7): while it's on, what you play on the PADS paints into the SEQUENCER. Right-click ties it to a
    button on your keyboard. */
class RecButton final : public juce::Button, public Learnable
{
public:
    explicit RecButton (GlisAudioProcessor& p);
    void paintButton (juce::Graphics&, bool over, bool down) override;
    void clicked (const juce::ModifierKeys&) override;
    void update();
private:
    GlisAudioProcessor& proc;
    bool armed = false;
    int state = 0;
    float pulse = 0.0f;
    LearnClick learn { *this, "act_rec" };
};

/** A button that does one thing and can be tied to a button on your keyboard (UNDO TAKE). */
class ActionChip final : public juce::TextButton, public Learnable
{
public:
    ActionChip (const juce::String& t, const std::string& paramId) : juce::TextButton (t), Learnable (*this, paramId), id (paramId) {}
    void clicked (const juce::ModifierKeys& m) override { if (! m.isPopupMenu()) juce::TextButton::clicked (m); }
    const std::string id;
private:
    LearnClick learn { *this, id };
};

/** The SEQUENCER: eleven rows, one for each effect. Paint a block and its effect plays every time the pattern
    comes round. Drag a block to move it, drag its edge to make it longer, right-click to erase it, click a row's
    colour bar to mute the row. */
class SequencerPanel final : public juce::Component, public juce::TooltipClient
{
public:
    explicit SequencerPanel (GlisAudioProcessor& p);
    void paint (juce::Graphics&) override;
    void resized() override;
    void update();
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    juce::String getTooltip() override;

    /** For the tests: the screen area of a cell, and the cells the pattern shows right now. */
    juce::Rectangle<float> cellArea (int row, int cell) const;
    int visibleCells() const { return cells; }
    static float rowY (int row) noexcept { return gy0 + (float) row * rowH + (row >= kNumTimeFx ? groupGap : 0.0f); }

    static constexpr float gx0 = 134.0f, gx1 = 954.0f, gy0 = 46.0f, rowH = 19.5f, groupGap = 8.0f;
private:
    enum class Drag { none, paint, erase, move, resizeRight, resizeLeft };
    int rowAt (float y) const noexcept;
    float cellW() const noexcept { return (gx1 - gx0) / (float) std::max (1, cells); }
    float xOf (int cell) const noexcept { return gx0 + (float) cell * cellW(); }
    int cellAt (float x) const noexcept;
    int grid() const;
    int snap (float cellPos) const;
    Drag edgeAt (int row, float x, int& first, int& len) const;
    void drawBlock (juce::Graphics&, int row, int first, int len, bool muted) const;

    GlisAudioProcessor& proc;
    ChoiceChips gridChips;
    ParamToggle catchUp;
    juce::TextButton newBtn { "NEW" }, clearBtn { "CLEAR" };
    DiceButton dice { col::acc };
    LockButton lock;
    RecButton rec;
    ActionChip undoTake { "UNDO TAKE", "act_undo_take" };
    ChoiceChips recMode;
    int recState = 0, recPass = 0;
    bool recArmed = false;
    std::array<float, kNumFx> openShown {};

    Blocks shown;
    int cells = 64, bars = 2, beatsPerBar = 4, active = 0, hoverRow = -1;
    float phase = -1.0f;
    double barCells = 32.0;

    Drag drag = Drag::none;
    int dragRow = -1, anchor = 0, dragFirst = 0, dragLen = 0, grabOffset = 0;
    Blocks startBlocks;
};

/** One of the eleven PADS: hold it and its effect plays over the pattern, landing on the beat. The dots open its
    settings card (the same settings shape its blocks). SHUFFLE and GLITCH also have a dice. */
class PadTile final : public juce::Component, public juce::SettableTooltipClient, public Learnable
{
public:
    PadTile (GlisAudioProcessor& p, int fx);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    void update();
    void setCardOpen (bool o) { if (o != dots.open) { dots.open = o; repaint(); dots.repaint(); } }
    std::function<void()> onSettings;
    const int fx;
private:
    struct Dots final : public juce::Button
    {
        explicit Dots (juce::Colour c) : juce::Button ("settings"), colour (c) { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
        void paintButton (juce::Graphics&, bool over, bool down) override;
        juce::Colour colour;
        bool open = false;
    };
    juce::String valueText() const;
    GlisAudioProcessor& proc;
    Dots dots;
    DiceButton dice;
    bool down = false, lit = false, fromPad = false, waiting = false, latched = false, recording = false;
    float pulse = 0.0f;
    juce::String value;
};

/** An effect's own settings, in a card that pops out of its pad. */
class PadCard final : public juce::Component
{
public:
    PadCard (GlisAudioProcessor& p, int fx);
    ~PadCard() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    const int fx;
private:
    struct Ticker final : public juce::Timer { std::function<void()> f; void timerCallback() override { if (f) f(); } } ticker;
    juce::Rectangle<float> barArea() const;
    juce::Rectangle<float> graphArea() const;
    float freqToX (float hz) const;
    float xToFreq (float x) const;
    void paintStopGraph (juce::Graphics&, juce::Rectangle<float>) const;

    GlisAudioProcessor& proc;
    const juce::Colour colour;
    std::unique_ptr<ChoiceChips> chips, extra;
    juce::String chipsLabel;
    std::unique_ptr<DiceButton> dice;
    std::unique_ptr<ParamToggle> lock;
    juce::OwnedArray<Knob> knobs;
    juce::String note;
    std::string seedId;
    bool freqBar = false, graph = false;
    int dragThumb = -1;
    std::vector<std::string> watchIds;
    std::vector<float> watched;
};

/** PADS: the eleven pads, and LATCH and LANDS ON in the twelfth spot. */
class PadsPanel final : public juce::Component
{
public:
    explicit PadsPanel (GlisAudioProcessor& p);
    ~PadsPanel() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void update();
    /** Opens an effect's settings card (also for the tests). */
    void openCard (int fx);
    PadTile& getPad (int fx) { return *pads[fx]; }
    static juce::Rectangle<int> tileArea (int slot);
private:
    GlisAudioProcessor& proc;
    juce::OwnedArray<PadTile> pads;
    ParamToggle latch;
    ChoiceBox quant;
    LockButton lock;
    bool recShown = false;
    juce::String gridShown;
    juce::Component::SafePointer<juce::CallOutBox> card;
    int cardFx = -1;
};

/** SOUND: eight big knobs, the same eight as the first eight knobs on your keyboard. */
class SoundPanel final : public juce::Component
{
public:
    explicit SoundPanel (GlisAudioProcessor& p);
    void paint (juce::Graphics&) override;
    void resized() override;
    void update();
    static juce::Colour colourFor (int i);
private:
    GlisAudioProcessor& proc;
    juce::OwnedArray<Knob> knobs;
    juce::StringArray shown;
    LockButton lock;
};

/** The warped sound against the dry track. Drag it into your DAW to drop the last pattern GLIS played there as audio. */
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
    std::array<float, 40> wet {}, dry {};
    int readPos = -1;
    bool dragging = false, popup = false;
    float flash = 0.0f;
    bool flashGood = true;
    juce::String status;
    juce::uint32 statusUntil = 0;
};
} // namespace glis::ui
