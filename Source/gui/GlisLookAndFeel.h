#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "ParamDefs.h"

namespace glis::ui
{
/** The Tape Teal look: near-black panels, teal for the time lane and anything that is on, coral for the moves
    and the "something is happening" accents. In code the coral is still called blue (the family's second colour). */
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

    // ---- one colour for each effect (0.4), shared by the lane, the chop steps, the legend and the pads
    const juce::Colour fxFast  { 255, 193, 69 };    // faster than normal: amber
    const juce::Colour fxSlow  { 79, 157, 255 };    // slower: blue
    const juce::Colour fxStop  { 255, 77, 106 };    // stopped: red
    const juce::Colour fxRev   { 165, 123, 255 };   // reverse: violet
    const juce::Colour fxRpt   { 155, 227, 90 };    // RPT: lime
    const juce::Colour fxGate  { 169, 182, 196 };   // GATE: slate
    const juce::Colour fxSkip  { 255, 127, 58 };    // SKIP: orange
    const juce::Colour fxGlch  { 255, 92, 214 };    // GLCH: pink
    const juce::Colour fxSpin  { 214, 124, 255 };   // SPINBACK: orchid, in the reverse family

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

/** What a speed does, for colour: 0 normal, 1 slower, 2 stopped, 3 reverse, 4 faster. */
inline int speedZone (float s) noexcept
{
    if (s < -0.04f) return 3;
    if (std::abs (s) <= 0.04f) return 2;
    if (s < 0.96f) return 1;
    if (s > 1.04f) return 4;
    return 0;
}
inline juce::Colour zoneColour (int zone)
{
    switch (zone) { case 1: return col::fxSlow; case 2: return col::fxStop; case 3: return col::fxRev; case 4: return col::fxFast; default: return col::acc; }
}
/** A chop step's colour (RPT, GATE, SKIP, GLCH). */
inline juce::Colour chopColour (int kind)
{
    switch (kind) { case 1: return col::fxRpt; case 2: return col::fxGate; case 3: return col::fxSkip; case 4: return col::fxGlch; default: return col::track; }
}
/** A move pad's colour: the colour of what it does on the lane. */
inline juce::Colour moveColour (int move)
{
    switch (move) { case 0: return col::fxSpin; case 1: return col::fxStop; case 2: return col::fxSlow; case 3: return col::fxRpt; case 4: return col::fxRev; default: return col::fxGlch; }
}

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
