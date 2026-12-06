#include "GlisLookAndFeel.h"
#include "BinaryData.h"

namespace glis::ui
{
juce::ColourGradient col::orange (juce::Rectangle<float> r, float alpha)
{
    juce::ColourGradient g (lo.withMultipliedAlpha (alpha), r.getX(), r.getY(), hi.withMultipliedAlpha (alpha), r.getRight(), r.getY(), false);
    g.addColour (0.55, juce::Colour (30, 210, 200).withMultipliedAlpha (alpha));
    return g;
}

juce::ColourGradient col::blueGrad (juce::Rectangle<float> r, float alpha)
{
    juce::ColourGradient g (blueLo.withMultipliedAlpha (alpha), r.getX(), r.getY(), blueHi.withMultipliedAlpha (alpha), r.getRight(), r.getY(), false);
    g.addColour (0.55, juce::Colour (255, 130, 95).withMultipliedAlpha (alpha));
    return g;
}

GlisLookAndFeel::GlisLookAndFeel()
{
    if (auto tf = typeface (Weight::regular)) setDefaultSansSerifTypeface (tf);
    setColour (juce::ResizableWindow::backgroundColourId, col::bg);
    setColour (juce::Label::textColourId, col::ink);
    setColour (juce::TextButton::buttonColourId, col::panel2);
    setColour (juce::TextButton::buttonOnColourId, col::acc);
    setColour (juce::TextButton::textColourOffId, col::ink);
    setColour (juce::TextButton::textColourOnId, col::onInk);
    setColour (juce::TooltipWindow::backgroundColourId, col::panel2);
    setColour (juce::TooltipWindow::textColourId, col::ink);
    setColour (juce::PopupMenu::backgroundColourId, col::panel2);
    setColour (juce::PopupMenu::textColourId, col::ink);
    setColour (juce::PopupMenu::headerTextColourId, col::acc);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, col::lo);
    setColour (juce::PopupMenu::highlightedTextColourId, juce::Colours::white);
    setColour (juce::AlertWindow::backgroundColourId, col::panel);
    setColour (juce::AlertWindow::textColourId, col::ink);
    setColour (juce::AlertWindow::outlineColourId, col::acc);
    setColour (juce::TextEditor::backgroundColourId, col::bg);
    setColour (juce::TextEditor::textColourId, col::ink);
    setColour (juce::TextEditor::highlightColourId, col::lo.withAlpha (0.5f));
    setColour (juce::TextEditor::outlineColourId, col::edge);
    setColour (juce::TextEditor::focusedOutlineColourId, col::acc);
    setColour (juce::CaretComponent::caretColourId, col::acc);
    setColour (juce::ScrollBar::thumbColourId, col::edge);
}

juce::Typeface::Ptr GlisLookAndFeel::typeface (Weight w)
{
    static juce::Typeface::Ptr faces[6];
    auto& f = faces[(int) w];
    if (f == nullptr)
    {
        switch (w)
        {
            case Weight::light:        f = juce::Typeface::createSystemTypefaceFor (BinaryData::InterLight_otf, BinaryData::InterLight_otfSize); break;
            case Weight::regular:      f = juce::Typeface::createSystemTypefaceFor (BinaryData::InterRegular_otf, BinaryData::InterRegular_otfSize); break;
            case Weight::medium:       f = juce::Typeface::createSystemTypefaceFor (BinaryData::InterMedium_otf, BinaryData::InterMedium_otfSize); break;
            case Weight::bold:         f = juce::Typeface::createSystemTypefaceFor (BinaryData::InterBold_otf, BinaryData::InterBold_otfSize); break;
            case Weight::extraBold:    f = juce::Typeface::createSystemTypefaceFor (BinaryData::InterExtraBold_otf, BinaryData::InterExtraBold_otfSize); break;
            case Weight::displayBlack: f = juce::Typeface::createSystemTypefaceFor (BinaryData::InterDisplayBlack_otf, BinaryData::InterDisplayBlack_otfSize); break;
        }
    }
    return f;
}

juce::Font GlisLookAndFeel::inter (Weight w, float size, float tracking)
{
    auto tf = typeface (w);
    auto o = tf != nullptr ? juce::FontOptions (tf) : juce::FontOptions();
    o = o.withPointHeight (size);
    if (std::abs (tracking) > 0.0f) o = o.withKerningFactor (tracking / size);
    return juce::Font (o);
}

float text (juce::Graphics& g, float x, float y, const juce::String& t, juce::Colour c, float size, W w, int align, float tracking)
{
    const auto f = LnF::inter (w, size, tracking);
    const float tw = juce::GlyphArrangement::getStringWidth (f, t);
    const float left = align < 0 ? x : (align == 0 ? x - tw * 0.5f : x - tw);
    g.setColour (c);
    g.setFont (f);
    g.drawSingleLineText (t, juce::roundToInt (left), juce::roundToInt (y + f.getAscent()));
    return left + tw;
}

void smallLabel (juce::Graphics& g, float x, float y, const juce::String& t, int align, juce::Colour c)
{
    text (g, x, y, t, c, 7.5f, W::bold, align, 2.0f);
}

void drawPanel (juce::Graphics& g, juce::Rectangle<float> r, bool topLine, bool blue, float radius)
{
    juce::ColourGradient body (col::panel.brighter (0.04f), r.getX(), r.getY(), col::panel, r.getX(), r.getBottom(), false);
    g.setGradientFill (body);
    g.fillRoundedRectangle (r, radius);
    g.setColour (col::edge);
    g.drawRoundedRectangle (r.reduced (0.5f), radius, 1.0f);
    if (topLine)
    {
        const auto line = juce::Rectangle<float> (r.getX() + 2.0f, r.getY(), r.getWidth() - 4.0f, 2.0f);
        auto gr = blue ? col::blueGrad (line) : col::orange (line);
        // fade the ends so the line sits inside the rounded corners
        g.setGradientFill (gr);
        g.fillRoundedRectangle (line, 1.0f);
    }
}

void panelTitle (juce::Graphics& g, float x, float y, const juce::String& title, const juce::String& line, int dot)
{
    float tx = x;
    if (dot != 0)
    {
        g.setColour (dot > 0 ? col::acc : col::blue);
        g.fillEllipse (x, y + 2.5f, 6.0f, 6.0f);
        tx += 11.0f;
    }
    text (g, tx, y, title, col::ink, 10.5f, W::extraBold, -1, 3.0f);
    if (line.isNotEmpty()) text (g, x, y + 16.0f, line, col::muted, 8.5f, W::regular);
}

void drawWordmark (juce::Graphics& g, float x, float y, float h)
{
    juce::GlyphArrangement ga;
    ga.addLineOfText (LnF::inter (W::displayBlack, h * 1.36f, -0.5f), "GLIS", 0.0f, 0.0f);
    juce::Path t;
    ga.createPath (t);
    const auto b = t.getBounds();
    t.applyTransform (juce::AffineTransform::translation (x - b.getX(), y - b.getY()));
    const auto tb = t.getBounds();
    for (int i = 3; i > 0; --i)
    {
        g.setColour (col::acc.withAlpha (0.06f));
        g.strokePath (t, juce::PathStrokeType ((float) i * 3.0f));
    }
    juce::ColourGradient gr (col::lo, tb.getX(), tb.getBottom(), col::hi, tb.getRight(), tb.getY(), false);
    gr.addColour (0.5, col::acc);
    g.setGradientFill (gr);
    g.fillPath (t);

    // a record spinning back: grooves, a teal label and an arrow curving round it
    const float r = h * 0.5f, cx = tb.getRight() + h * 0.28f + r, cy = tb.getCentreY();
    g.setColour (juce::Colour (24, 26, 32));
    g.fillEllipse (cx - r, cy - r, 2 * r, 2 * r);
    for (int i = 0; i < 4; ++i)
    {
        const float rr = r * (0.92f - 0.13f * (float) i);
        g.setColour (juce::Colour (70, 76, 90).withAlpha (0.8f));
        g.drawEllipse (cx - rr, cy - rr, 2 * rr, 2 * rr, std::max (0.8f, h * 0.025f));
    }
    const float lr = r * 0.3f;
    g.setColour (col::acc);
    g.fillEllipse (cx - lr, cy - lr, 2 * lr, 2 * lr);
    g.setColour (juce::Colour (24, 26, 32));
    g.fillEllipse (cx - lr * 0.35f, cy - lr * 0.35f, lr * 0.7f, lr * 0.7f);
    juce::Path arc;
    const float ar = r * 1.18f;
    arc.addCentredArc (cx, cy, ar, ar, 0.0f, -2.2f, 0.9f, true);
    g.setColour (col::acc);
    g.strokePath (arc, juce::PathStrokeType (std::max (1.5f, h * 0.07f), juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    const float ea = 0.9f;
    const juce::Point<float> tip (cx + ar * std::sin (ea), cy - ar * std::cos (ea));
    juce::Path head;
    const float hs = h * 0.16f;
    head.addTriangle (tip.x + hs * 0.9f, tip.y + hs * 0.2f, tip.x - hs * 0.5f, tip.y - hs * 0.8f, tip.x - hs * 0.2f, tip.y + hs * 0.9f);
    g.fillPath (head);
}

void drawCompanyLogo (juce::Graphics& g, float cx, float cy, float h)
{
    // logo C: McEastland bold + Audio light, one word, level bars on each side that shrink outward
    const auto fb = LnF::inter (W::extraBold, h * 1.38f), fl = LnF::inter (W::light, h * 1.38f);
    const float w1 = juce::GlyphArrangement::getStringWidth (fb, "McEastland");
    const float w2 = juce::GlyphArrangement::getStringWidth (fl, "Audio");
    const float tw = w1 + w2, x = cx - tw * 0.5f;
    const float base = cy + fb.getAscent() * 0.36f;
    g.setFont (fb); g.setColour (col::ink);
    g.drawSingleLineText ("McEastland", juce::roundToInt (x), juce::roundToInt (base));
    g.setFont (fl); g.setColour (col::label);
    g.drawSingleLineText ("Audio", juce::roundToInt (x + w1), juce::roundToInt (base));

    static const float heights[] = { 1.0f, 0.8f, 0.66f, 0.92f, 0.55f, 0.7f, 0.42f };   // nearest the word first
    const float bw = h * 0.22f, gap = h * 0.2f, pad = h * 0.55f, mh = h * 1.15f;
    for (int side = -1; side <= 1; side += 2)
        for (int i = 0; i < 7; ++i)
        {
            const float hh = heights[i] * mh * (1.0f - 0.06f * (float) i);
            const float xc = side < 0 ? cx - tw * 0.5f - pad - (float) i * (bw + gap) - bw * 0.5f
                                      : cx + tw * 0.5f + pad + (float) i * (bw + gap) + bw * 0.5f;
            const float alpha = 1.0f - 0.1f * (float) i;
            juce::ColourGradient gr (col::lo.withAlpha (alpha), xc, cy - hh * 0.5f, col::lo.withAlpha (alpha), xc, cy + hh * 0.5f, false);
            gr.addColour (0.5, col::hi.withAlpha (alpha));
            g.setGradientFill (gr);
            g.fillRect (xc - bw * 0.5f, cy - hh * 0.5f, bw, hh);
        }
}

void drawLock (juce::Graphics& g, juce::Rectangle<float> r, bool locked, bool over)
{
    const float s = std::min (r.getWidth(), r.getHeight());
    const auto c = r.getCentre();
    const juce::Rectangle<float> body (c.x - s * 0.36f, c.y - s * 0.02f, s * 0.72f, s * 0.5f);
    juce::Path shackle;
    const float sw = s * 0.24f, top = c.y - s * 0.42f;
    shackle.startNewSubPath (c.x - sw, body.getY());
    shackle.lineTo (c.x - sw, top + sw);
    shackle.addCentredArc (c.x, top + sw, sw, sw, 0.0f, -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi);
    if (locked) shackle.lineTo (c.x + sw, body.getY());
    else shackle.lineTo (c.x + sw, top + sw + s * 0.04f);
    const auto colour = locked ? col::acc : (over ? col::label : col::faint);
    g.setColour (colour);
    g.strokePath (shackle, juce::PathStrokeType (std::max (1.2f, s * 0.1f), juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.fillRoundedRectangle (body, s * 0.08f);
}

//==============================================================================
void GlisLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s)
{
    const bool blue = isBlue (s);
    auto b = juce::Rectangle<int> (x, y, w, h).toFloat().reduced (1.0f);
    const float r = std::min (b.getWidth(), b.getHeight()) * 0.5f;
    const auto c = b.getCentre();
    const float trackW = std::max (2.5f, r * 0.12f);
    const float angle = a0 + pos * (a1 - a0);
    const float ar = r - trackW * 0.5f;

    juce::Path bgArc;
    bgArc.addCentredArc (c.x, c.y, ar, ar, 0.0f, a0, a1, true);
    g.setColour (col::track);
    g.strokePath (bgArc, juce::PathStrokeType (trackW, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    const bool bipolar = s.getMinimum() < 0.0 && s.getMaximum() > 0.0 && std::abs (s.getMinimum() + s.getMaximum()) < 1.0e-3;
    const float from = bipolar ? (a0 + a1) * 0.5f : a0;
    if (std::abs (angle - from) > 0.01f)
    {
        juce::Path val;
        val.addCentredArc (c.x, c.y, ar, ar, 0.0f, std::min (from, angle), std::max (from, angle), true);
        auto lo = blue ? col::blueLo : col::lo, hi = blue ? col::blueHi : col::hi;
        if (s.getProperties().contains ("arc"))
        {
            const juce::Colour a ((juce::uint32) (juce::int64) s.getProperties()["arc"]);
            lo = a.darker (0.25f); hi = a.brighter (0.2f);
        }
        juce::ColourGradient gr (lo, c.x - r, c.y + r, hi, c.x + r, c.y - r, false);
        g.setGradientFill (gr);
        g.strokePath (val, juce::PathStrokeType (trackW, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour ((s.getProperties().contains ("arc") ? juce::Colour ((juce::uint32) (juce::int64) s.getProperties()["arc"]) : (blue ? col::blue : col::acc)).withAlpha (0.16f));
        g.strokePath (val, juce::PathStrokeType (trackW * 2.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    const float br = r - trackW * 2.1f;
    juce::ColourGradient body (juce::Colour (52, 52, 62), c.x, c.y - br, juce::Colour (18, 18, 22), c.x, c.y + br, false);
    g.setGradientFill (body);
    g.fillEllipse (c.x - br, c.y - br, br * 2.0f, br * 2.0f);
    g.setColour (juce::Colour (66, 66, 78));
    g.drawEllipse (c.x - br, c.y - br, br * 2.0f, br * 2.0f, 1.0f);

    juce::Path ptr;
    ptr.startNewSubPath (0.0f, -br * 0.36f);
    ptr.lineTo (0.0f, -br * 0.82f);
    g.setColour (s.isMouseOverOrDragging() ? (blue ? col::blueHi : col::hi) : col::ink);
    g.strokePath (ptr, juce::PathStrokeType (std::max (1.8f, br * 0.11f), juce::PathStrokeType::curved, juce::PathStrokeType::rounded),
                  juce::AffineTransform::rotation (angle).translated (c.x, c.y));
}

void GlisLookAndFeel::drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float,
                                        juce::Slider::SliderStyle, juce::Slider& s)
{
    // a level bar: thin track, gradient fill up to a round thumb
    const bool blue = isBlue (s);
    const float cy = (float) y + (float) h * 0.5f;
    const float th = 4.0f;
    const juce::Rectangle<float> tr ((float) x, cy - th * 0.5f, (float) w, th);
    g.setColour (col::track);
    g.fillRoundedRectangle (tr, th * 0.5f);
    const auto fill = tr.withRight (pos);
    if (fill.getWidth() > 0.5f)
    {
        g.setGradientFill (blue ? col::blueGrad (tr) : col::orange (tr));
        g.fillRoundedRectangle (fill, th * 0.5f);
    }
    const float tr2 = s.isMouseOverOrDragging() ? 6.0f : 5.0f;
    g.setColour ((blue ? col::blue : col::acc).withAlpha (0.25f));
    g.fillEllipse (pos - tr2 - 2.0f, cy - tr2 - 2.0f, (tr2 + 2.0f) * 2.0f, (tr2 + 2.0f) * 2.0f);
    g.setColour (blue ? col::blueHi : col::hi);
    g.fillEllipse (pos - tr2, cy - tr2, tr2 * 2.0f, tr2 * 2.0f);
    g.setColour (col::bg);
    g.drawEllipse (pos - tr2, cy - tr2, tr2 * 2.0f, tr2 * 2.0f, 1.2f);
}

void GlisLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    const float radius = (float) b.getProperties().getWithDefault ("radius", 6.0);
    const bool blue = isBlue (b);
    const bool outline = (bool) b.getProperties().getWithDefault ("outline", false);
    if (b.getToggleState() && ! outline && b.getProperties().contains ("fill"))
    {
        const juce::Colour f ((juce::uint32) (juce::int64) b.getProperties()["fill"]);
        g.setColour (f.withAlpha (0.16f));
        g.fillRoundedRectangle (r.expanded (2.0f), radius + 2.0f);
        g.setColour (f);
        g.fillRoundedRectangle (r, radius);
        return;
    }
    if (b.getToggleState() && ! outline)
    {
        g.setColour ((blue ? col::blue : col::acc).withAlpha (0.14f));
        g.fillRoundedRectangle (r.expanded (2.0f), radius + 2.0f);
        g.setGradientFill (blue ? col::blueGrad (r) : col::orange (r));
        g.fillRoundedRectangle (r, radius);
        return;
    }
    auto fill = col::panel2;
    if (over && b.isEnabled()) fill = fill.brighter (0.12f);
    if (down) fill = fill.brighter (0.2f);
    g.setColour (fill);
    g.fillRoundedRectangle (r, radius);
    const auto accent = blue ? col::blue : col::acc;
    g.setColour (outline ? accent.withAlpha (b.getToggleState() || over ? 1.0f : 0.7f) : (over && b.isEnabled() ? col::edge.brighter (0.5f) : col::edge));
    g.drawRoundedRectangle (r, radius, outline ? 1.4f : 1.0f);
}

void GlisLookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool)
{
    g.setFont (getTextButtonFont (b, b.getHeight()));
    const bool outline = (bool) b.getProperties().getWithDefault ("outline", false);
    auto c = col::ink;
    if (outline) c = isBlue (b) ? col::blueHi : col::acc;
    else if (b.getToggleState()) c = isBlue (b) ? juce::Colours::white : col::onInk;
    g.setColour (c.withMultipliedAlpha (b.isEnabled() ? 1.0f : 0.35f));
    auto area = b.getLocalBounds().reduced (3, 1);
    if (const int pad = (int) b.getProperties().getWithDefault ("iconPad", 0); pad > 0) area.removeFromLeft (pad - 3);
    g.drawFittedText (b.getButtonText(), area, juce::Justification::centred, 1, 0.8f);
}

juce::Font GlisLookAndFeel::getTextButtonFont (juce::TextButton& b, int h)
{
    const float sz = (float) b.getProperties().getWithDefault ("fontSize", 0.0);
    return inter (Weight::bold, sz > 0.0f ? sz : std::min (11.0f, (float) h * 0.45f));
}

juce::Font GlisLookAndFeel::getPopupMenuFont() { return inter (Weight::medium, 11.0f); }
juce::Font GlisLookAndFeel::getAlertWindowTitleFont() { return inter (Weight::bold, 14.0f); }
juce::Font GlisLookAndFeel::getAlertWindowMessageFont() { return inter (Weight::regular, 12.0f); }
juce::Font GlisLookAndFeel::getAlertWindowFont() { return inter (Weight::regular, 12.0f); }

void GlisLookAndFeel::drawPopupMenuBackground (juce::Graphics& g, int w, int h)
{
    g.fillAll (col::panel2);
    g.setColour (col::acc.withAlpha (0.5f));
    g.drawRect (0, 0, w, h, 1);
}

juce::Rectangle<int> GlisLookAndFeel::getTooltipBounds (const juce::String& t, juce::Point<int> pos, juce::Rectangle<int> parent)
{
    juce::AttributedString s; s.append (t, inter (Weight::regular, 10.5f), col::ink);
    juce::TextLayout tl; tl.createLayoutWithBalancedLineLengths (s, 280.0f);
    const int w = (int) tl.getWidth() + 20, h = (int) tl.getHeight() + 14;
    return juce::Rectangle<int> (pos.x > parent.getCentreX() ? pos.x - (w + 12) : pos.x + 12,
                                 pos.y > parent.getCentreY() ? pos.y - (h + 6) : pos.y + 18, w, h).constrainedWithin (parent);
}

void GlisLookAndFeel::drawTooltip (juce::Graphics& g, const juce::String& t, int w, int h)
{
    auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h);
    g.setColour (col::panel2); g.fillRoundedRectangle (r, 6.0f);
    g.setColour (col::acc.withAlpha (0.6f)); g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 1.0f);
    juce::AttributedString s; s.append (t, inter (Weight::regular, 10.5f), col::ink);
    juce::TextLayout tl; tl.createLayoutWithBalancedLineLengths (s, 280.0f);
    tl.draw (g, r.reduced (10.0f, 7.0f));
}
} // namespace glis::ui

namespace glis::ui
{
void GlisLookAndFeel::drawCallOutBoxBackground (juce::CallOutBox& box, juce::Graphics& g, const juce::Path& path, juce::Image&)
{
    const juce::Colour edgeC ((juce::uint32) (juce::int64) box.getProperties().getWithDefault ("edge", (juce::int64) col::acc.getARGB()));
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.fillPath (path, juce::AffineTransform::translation (0.0f, 3.0f));
    g.setColour (col::panel);
    g.fillPath (path);
    g.setColour (edgeC);
    g.strokePath (path, juce::PathStrokeType (1.6f));
}
} // namespace glis::ui
