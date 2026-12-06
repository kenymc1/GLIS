#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "ParamDefs.h"

namespace glis::ui
{
/** The Tape Teal look: near-black panels, teal for anything that is on, coral for MODES and the
    "something is happening" accents. Each effect has its own colour (fxColour). In code the coral is still called blue (the family's second colour). */
namespace col
{
    const juce::Colour bg     { 11, 11, 14 };
    const juce::Colour panel  { 19, 19, 24 };
    const juce::Colour panel2 { 26, 26, 32 };
    const juce::Colour edge   { 46, 46, 56 };
    const juce::Colour ink    { 236, 238, 244 };
    const juce::Colour label  { 176, 182, 196 };
    const juce::Colour muted  { 128, 136, 150 };
    const juce::Colour faint  { 78, 84, 98 };
    const juce::Colour track  { 44, 48, 60 };

    const juce::Colour acc    { 40, 220, 200 };    // teal
    const juce::Colour lo     { 20, 140, 180 };
    const juce::Colour hi     { 140, 255, 220 };
    const juce::Colour blue   { 255, 120, 90 };    // coral
    const juce::Colour blueLo { 255, 100, 80 };
    const juce::Colour blueHi { 255, 170, 120 };
    const juce::Colour onInk  { 6, 22, 26 };       // text on a teal or coral fill

    // the SOUND knobs' colours
    const juce::Colour amber  { 255, 193, 69 };
    const juce::Colour red    { 255, 77, 106 };
    const juce::Colour violet { 165, 123, 255 };
    const juce::Colour sky    { 79, 157, 255 };
    const juce::Colour pink   { 255, 92, 214 };
    const juce::Colour mint   { 120, 232, 190 };

    /** The teal gradient, left to right. */
    juce::ColourGradient orange (juce::Rectangle<float> r, float alpha = 1.0f);
    /** The coral gradient, left to right. */
    juce::ColourGradient blueGrad (juce::Rectangle<float> r, float alpha = 1.0f);
}

class GlisLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    GlisLookAndFeel();

    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider&) override;
    void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float pos, float minPos, float maxPos,
                           juce::Slider::SliderStyle, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool over, bool down) override;
    void drawTooltip (juce::Graphics&, const juce::String& text, int w, int h) override;
    juce::Rectangle<int> getTooltipBounds (const juce::String& text, juce::Point<int> pos, juce::Rectangle<int> parent) override;
    juce::Font getTextButtonFont (juce::TextButton&, int h) override;
    juce::Font getPopupMenuFont() override;
    void drawPopupMenuBackground (juce::Graphics&, int w, int h) override;
    void drawCallOutBoxBackground (juce::CallOutBox&, juce::Graphics&, const juce::Path&, juce::Image&) override;
    int getCallOutBoxBorderSize (const juce::CallOutBox&) override { return 14; }
    float getCallOutBoxCornerSize (const juce::CallOutBox&) override { return 10.0f; }
    juce::Font getAlertWindowTitleFont() override;
    juce::Font getAlertWindowMessageFont() override;
    juce::Font getAlertWindowFont() override;

    enum class Weight { light, regular, medium, bold, extraBold, displayBlack };
    /** Inter (embedded) at a given point height, with optional letter spacing in points. */
    static juce::Font inter (Weight w, float size, float tracking = 0.0f);
    static juce::Typeface::Ptr typeface (Weight w);
};

using W = GlisLookAndFeel::Weight;
using LnF = GlisLookAndFeel;
/** Marks a component as blue (the detail colour) instead of orange. */
inline void makeBlue (juce::Component& c) { c.getProperties().set ("blue", true); }
/** Gives a knob's arc its own colour (the FX row and the big knobs). */
inline void setArc (juce::Component& c, juce::Colour a) { c.getProperties().set ("arc", (juce::int64) a.getARGB()); }
inline bool isBlue (const juce::Component& c) { return (bool) c.getProperties().getWithDefault ("blue", false); }

/** Each effect's colour (0.6), shared by its SEQUENCER row, its pad and its settings card. */
inline juce::Colour fxColour (int e)
{
    static const juce::Colour c[] = {
        { 255, 77, 106 },    // STOP: red
        { 214, 124, 255 },   // SPINBACK: orchid
        { 79, 157, 255 },    // HALF: blue
        { 128, 112, 255 },   // REVERSE: violet
        { 40, 200, 235 },    // STRETCH: cyan
        { 170, 228, 255 },   // FREEZE: ice
        { 155, 227, 90 },    // REPEAT: lime
        { 255, 127, 58 },    // SHUFFLE: orange
        { 255, 193, 69 },    // SCRATCH: amber
        { 255, 92, 214 },    // GLITCH: pink
        { 120, 232, 190 } }; // CRUSH: mint
    return c[juce::jlimit (0, 10, e)];
}
/** Gives a toggle chip its own fill colour when it's on (the settings cards). */
inline void setFill (juce::Component& c, juce::Colour f) { c.getProperties().set ("fill", (juce::int64) f.getARGB()); }

/** Draws text whose top sits at y. align: -1 left of x, 0 centred on x, 1 right of x. Returns the right edge. */
float text (juce::Graphics& g, float x, float y, const juce::String& t, juce::Colour c, float size, W w, int align = -1, float tracking = 0.0f);
/** A dark rounded panel with a hairline of colour along its top. */
void drawPanel (juce::Graphics&, juce::Rectangle<float> r, bool topLine = true, bool blue = false, float radius = 9.0f);
/** A panel's heading, with its coloured dot, and a one-line explanation under it. */
void panelTitle (juce::Graphics&, float x, float y, const juce::String& title, const juce::String& line = {}, int dot = 0);
/** A small spaced label, like LENGTH or START. */
void smallLabel (juce::Graphics&, float x, float y, const juce::String& t, int align = -1, juce::Colour c = col::muted);
/** The GLIS wordmark with its spinning record, top-left at (x, y). */
void drawWordmark (juce::Graphics&, float x, float y, float height);
/** The McEastlandAudio name (McEastland bold, Audio light, one word) with level bars on each side, centred on cx. */
void drawCompanyLogo (juce::Graphics&, float cx, float cy, float height);
/** A padlock, open or shut, in a w x h box. */
void drawLock (juce::Graphics&, juce::Rectangle<float> r, bool locked, bool over);
} // namespace glis::ui
