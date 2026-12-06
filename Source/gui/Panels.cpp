#include "Panels.h"
#include "../dsp/Bounce.h"
#include "../dsp/Modes.h"
#include "../PluginProcessor.h"

namespace glis::ui
{
void numberBadge (juce::Graphics& g, juce::Rectangle<float> r, int n, juce::Colour c)
{
    g.setColour (c);
    g.fillRoundedRectangle (r, 3.5f);
    text (g, r.getCentreX(), r.getY() + r.getHeight() * 0.5f - 5.5f, juce::String (n), col::onInk, 9.0f, W::extraBold, 0);
}

void DiceButton::paintButton (juce::Graphics& g, bool over, bool down)
{
    const auto r = getLocalBounds().toFloat().reduced (1.0f);
    g.setColour (colour.withAlpha (down ? 0.45f : (over ? 0.32f : 0.16f)));
    g.fillRoundedRectangle (r, 3.0f);
    g.setColour (colour);
    g.drawRoundedRectangle (r, 3.0f, 1.1f);
    g.setColour (col::ink);
    const float d = r.getWidth() * 0.16f;
    for (auto [fx, fy] : { std::pair { 0.27f, 0.27f }, { 0.73f, 0.27f }, { 0.5f, 0.5f }, { 0.27f, 0.73f }, { 0.73f, 0.73f } })
        g.fillEllipse (r.getX() + r.getWidth() * fx - d * 0.5f, r.getY() + r.getHeight() * fy - d * 0.5f, d, d);
}

/** A panel's title: a dot, the title, and a line after it. */
static void titleRow (juce::Graphics& g, const juce::String& title, const juce::String& line, juce::Colour dot)
{
    g.setColour (dot);
    g.fillEllipse (14.0f, 12.0f, 6.0f, 6.0f);
    const float x = text (g, 26.0f, 8.5f, title, col::ink, 10.5f, W::extraBold, -1, 3.0f);
    if (line.isNotEmpty()) text (g, x + 12.0f, 9.5f, line, col::muted, 9.0f, W::regular);
}

// ============================================================================ ModesPanel
ModesPanel::ModesPanel (GlisAudioProcessor& p)
    : proc (p), mode (p.apvts, "mode", { "OFF", "PURE", "DUSTY", "WARBLE", "HAZE", "SHRED", "JET", "GHOST" })
{
    mode.setFontSize (8.5f);
    mode.gap = 6;
    for (auto* b : mode.buttons) { b->getProperties().set ("radius", 9.0); makeBlue (*b); }
    for (int m = 0; m < kNumModes; ++m)
        mode.buttons[m]->setTooltip (juce::String (modeInfo (m).name) + ": " + modeInfo (m).line + ".");
    addAndMakeVisible (mode);
    for (int k = 1; k <= 4; ++k)
    {
        auto* kn = macros.add (new Knob (p.apvts, "macro_" + std::to_string (k), "MACRO " + juce::String (k)));
        kn->setBlue();
        kn->showTitle = false; kn->showValue = false;
        addAndMakeVisible (kn);
    }
    update();
}

void ModesPanel::resized()
{
    mode.setBounds (14, 28, 504, 20);
    for (int k = 0; k < 4; ++k) macros[k]->setBounds (574 + k * 62, 6, 40, 34);
}

void ModesPanel::update()
{
    const int m = juce::jlimit (0, kNumModes - 1, (int) std::lround (proc.getPlain ("mode")));
    if (m == shownMode) return;
    shownMode = m;
    const auto& info = modeInfo (m);
    for (int k = 0; k < 4; ++k)
    {
        auto* kn = macros[k];
        kn->setTitle (info.macros[(size_t) k]);
        kn->setTooltip (info.tips[(size_t) k]);
        kn->slider.setTooltip (info.tips[(size_t) k]);
        kn->setAlpha (m == 0 ? 0.4f : 1.0f);
    }
    repaint();
}

void ModesPanel::paint (juce::Graphics& g)
{
    drawPanel (g, getLocalBounds().toFloat(), true, true);
    titleRow (g, "MODES", "one click sets up a sound, the four macros play it", col::blue);
    const auto& info = modeInfo (shownMode);
    for (int k = 0; k < 4; ++k)
        text (g, 594.0f + (float) k * 62.0f, 42.0f, juce::String (info.macros[(size_t) k]).toUpperCase(), shownMode > 0 ? col::label : col::faint, 6.5f, W::bold, 0, 0.8f);
    g.setColour (shownMode > 0 ? col::label : col::muted);
    g.setFont (LnF::inter (W::regular, 8.5f));
    g.drawFittedText (juce::String (info.name) + ": " + info.line, 830, 10, 128, getHeight() - 16, juce::Justification::centredLeft, 3, 0.9f);
}

// ============================================================================ RecButton
RecButton::RecButton (GlisAudioProcessor& p) : juce::Button ("REC"), Learnable (*this, "act_rec"), proc (p)
{
    setTooltip ("REC: arm it and play your song. Hold a pad and it paints into its row, snapped to the GRID. "
                "It starts at the top of the pattern and stops when you press it again. Right-click to tie it to a button on your keyboard.");
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void RecButton::clicked (const juce::ModifierKeys& m)
{
    if (m.isPopupMenu()) return;
    if (proc.isLearning()) { proc.learnFor ("act_rec"); return; }
    proc.toggleRec();
}

void RecButton::update()
{
    const bool a = proc.isRecArmed();
    const int st = proc.getRecState();
    if (a && st < 2) pulse = std::fmod (pulse + 0.18f, juce::MathConstants<float>::twoPi);
    if (a != armed || st != state || (a && st < 2)) { armed = a; state = st; repaint(); }
}

void RecButton::paintButton (juce::Graphics& g, bool over, bool down)
{
    const auto r = getLocalBounds().toFloat().reduced (0.5f);
    const float rad = r.getHeight() * 0.5f;
    const bool rolling = armed && state == 2;
    if (armed)
    {
        // armed and waiting: it breathes; recording: solid red
        const float a = rolling ? 1.0f : 0.55f + 0.3f * std::sin (pulse);
        g.setColour (col::red.withAlpha (a));
        g.fillRoundedRectangle (r, rad);
    }
    else
    {
        g.setColour (col::panel2.brighter (down ? 0.15f : (over ? 0.08f : 0.0f)));
        g.fillRoundedRectangle (r, rad);
        g.setColour (col::red.withAlpha (over ? 0.9f : 0.55f));
        g.drawRoundedRectangle (r, rad, 1.0f);
    }
    const float d = 6.0f;
    g.setColour (armed ? juce::Colours::white : col::red);
    g.fillEllipse (r.getX() + 8.0f, r.getCentreY() - d * 0.5f, d, d);
    glis::ui::text (g, r.getX() + 18.0f, r.getCentreY() - 6.0f, "REC", armed ? juce::Colours::white : col::label, 9.0f, W::bold, -1, 0.8f);
}

// ============================================================================ SequencerPanel
SequencerPanel::SequencerPanel (GlisAudioProcessor& p)
    : proc (p), gridChips (p.apvts, "seq_grid"), catchUp (p.apvts, "catch_up", "CATCH UP"),
      lock ([&p] { return p.isLocked (0); }, [&p] (bool b) { p.setLocked (0, b); }),
      rec (p), recMode (p.apvts, "rec_mode")
{
    openShown.fill (-1.0f);
    addAndMakeVisible (rec);
    styleChip (undoTake, 8.5f);
    undoTake.getProperties().set ("radius", 9.0);
    undoTake.setTooltip ("UNDO TAKE: takes back the last pass you recorded (or the pass you're in). "
                         "Painting you did since stays. Right-click to tie it to a button on your keyboard.");
    undoTake.onClick = [this]
    {
        if (proc.isLearning()) { proc.learnFor ("act_undo_take"); return; }
        proc.undoTake();
    };
    addAndMakeVisible (undoTake);
    recMode.setFontSize (8.5f);
    recMode.gap = 4;
    for (auto* b : recMode.buttons) b->getProperties().set ("radius", 9.0);
    recMode.buttons[0]->setTooltip ("ADD: each pass adds what you play to the blocks already there.");
    recMode.buttons[1]->setTooltip ("REPLACE: the first pad you press on a row in a pass clears that row, then paints what you play.");
    addAndMakeVisible (recMode);
    gridChips.setFontSize (8.5f);
    gridChips.gap = 4;
    for (auto* b : gridChips.buttons) b->getProperties().set ("radius", 9.0);
    addAndMakeVisible (gridChips);
    catchUp.getProperties().set ("fontSize", 8.5f);
    catchUp.getProperties().set ("radius", 9.0);
    addAndMakeVisible (catchUp);
    for (auto* b : { &newBtn, &clearBtn })
    {
        styleChip (*b, 8.5f);
        b->getProperties().set ("radius", 9.0);
        addAndMakeVisible (b);
    }
    newBtn.getProperties().set ("iconPad", 18);
    newBtn.setTooltip ("NEW: deals two to four new blocks. UNDO brings yours back.");
    newBtn.onClick = [this] { proc.newBlocks(); };
    dice.setTooltip (newBtn.getTooltip());
    dice.onClick = [this] { proc.newBlocks(); };
    dice.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (dice);
    clearBtn.setTooltip ("CLEAR: takes every block off. UNDO brings them back.");
    clearBtn.onClick = [this] { proc.clearBlocks(); };
    lock.setTooltip ("LOCK: RANDOMISE leaves your blocks alone while it's locked.");
    addAndMakeVisible (lock);
    setMouseCursor (juce::MouseCursor::CrosshairCursor);
    update();
}

void SequencerPanel::resized()
{
    clearBtn.setBounds (904, 6, 50, 19);
    newBtn.setBounds (850, 6, 50, 19);
    dice.setBounds (855, 9, 13, 13);
    catchUp.setBounds (772, 6, 74, 19);
    gridChips.setBounds (640, 6, 128, 19);
    recMode.setBounds (482, 6, 104, 19);
    undoTake.setBounds (402, 6, 74, 19);
    rec.setBounds (350, 6, 48, 19);
    lock.setBounds (330, 8, 12, 15);
}

int SequencerPanel::rowAt (float y) const noexcept
{
    for (int r = 0; r < kNumFx; ++r)
        if (y >= rowY (r) && y < rowY (r) + rowH) return r;
    return -1;
}

int SequencerPanel::cellAt (float x) const noexcept
{
    return juce::jlimit (0, cells - 1, (int) std::floor ((x - gx0) / cellW()));
}

int SequencerPanel::grid() const { return gridCells ((int) std::lround (proc.getPlain ("seq_grid"))); }

int SequencerPanel::snap (float cellPos) const
{
    const int g = grid();
    return juce::jlimit (0, cells, (int) std::lround (cellPos / (float) g) * g);
}

juce::Rectangle<float> SequencerPanel::cellArea (int row, int cell) const
{
    return { xOf (cell), rowY (row), cellW(), rowH };
}

SequencerPanel::Drag SequencerPanel::edgeAt (int row, float x, int& first, int& len) const
{
    for (float probe : { x, x - 5.0f, x + 5.0f })
    {
        if (probe < gx0 || probe >= gx1) continue;
        if (! shown.blockAt (row, cellAt (probe), first, len) || first >= cells) continue;
        const float l = xOf (first), r = xOf (std::min (cells, first + len));
        const float grab = juce::jlimit (2.0f, 5.0f, (r - l) * 0.2f);
        if (std::abs (x - r) <= grab && r - l > 8.0f) return Drag::resizeRight;
        if (std::abs (x - l) <= grab && r - l > 8.0f) return Drag::resizeLeft;
        if (x >= l && x < r) return Drag::move;
    }
    return Drag::none;
}

void SequencerPanel::update()
{
    auto& e = proc.getEngine();
    const int num = std::max (1, e.sigNum.load()), den = std::max (1, e.sigDen.load());
    const double barQ = 4.0 * num / den;
    const int b = lengthBars ((int) std::lround (proc.getPlain ("pattern")), (int) std::lround (proc.getPlain ("long_len")));
    const int c = juce::jlimit (1, kCells, (int) std::lround (b * barQ / kCellQ));
    const float ph = e.phaseNow.load();
    const int act = e.fxActive.load();
    bool all = false;
    if (c != cells || b != bars || num != beatsPerBar) { cells = c; bars = b; beatsPerBar = num; barCells = barQ / kCellQ; all = true; }
    if (proc.getBlocks() != shown) { shown = proc.getBlocks(); all = true; }
    if (act != active) { active = act; all = true; }

    // REC
    rec.update();
    const bool armed = proc.isRecArmed();
    const int st = proc.getRecState();
    const int pass = proc.getRecPass();
    undoTake.setEnabled (proc.canUndoTake());
    if (armed != recArmed || st != recState || pass != recPass) { recArmed = armed; recState = st; recPass = pass; all = true; }
    bool open = false;
    for (int r = 0; r < kNumFx; ++r)
    {
        const float o = st == 2 ? proc.recOpenCell (r) : -1.0f;
        if (std::abs (o - openShown[(size_t) r]) > 1.0e-3f) { openShown[(size_t) r] = o; all = true; }
        open |= o >= 0.0f;
    }
    if (open && std::abs (ph - phase) > 1.0e-4f) all = true;   // a held pad's block grows with the play position

    if (all) { phase = ph; repaint(); return; }
    if (std::abs (ph - phase) > 1.0e-4f)
    {
        const float x0 = gx0 + phase * (gx1 - gx0), x1 = gx0 + ph * (gx1 - gx0);
        phase = ph;
        repaint ((int) x0 - 6, (int) gy0 - 10, 12, (int) (rowY (kNumFx - 1) + rowH - gy0) + 14);
        repaint ((int) x1 - 6, (int) gy0 - 10, 12, (int) (rowY (kNumFx - 1) + rowH - gy0) + 14);
    }
}

void SequencerPanel::drawBlock (juce::Graphics& g, int row, int first, int len, bool muted) const
{
    if (first >= cells) return;
    const auto c = fxColour (row);
    const float x0 = xOf (first) + 1.0f, x1 = xOf (std::min (cells, first + len)) - 1.0f;
    const float y0 = rowY (row) + 2.5f, y1 = rowY (row) + rowH - 2.5f;
    const juce::Rectangle<float> r (x0, y0, std::max (2.0f, x1 - x0), y1 - y0);
    const float a = muted ? 0.28f : 1.0f;
    const bool on = (active >> row & 1) != 0 && ! muted && phase >= 0.0f
                    && phase * (float) cells >= (float) first && phase * (float) cells < (float) (first + len);
    if (row == fxStop && r.getWidth() > 14.0f)
    {
        // a tape stop shows its slope
        g.setColour (col::bg.interpolatedWith (c, 0.3f).withMultipliedAlpha (a));
        g.fillRoundedRectangle (r, 3.0f);
        const float k = std::exp2 ((proc.getPlain ("stop_curve") / 100.0f - 0.5f) * 4.0f);
        juce::Path slope, fill;
        const auto in = r.reduced (3.0f, 3.0f);
        for (int i = 0; i <= 24; ++i)
        {
            const float f = (float) i / 24.0f;
            const float sp = 1.0f - std::pow (f, k);
            const juce::Point<float> pt (in.getX() + in.getWidth() * f, in.getBottom() - in.getHeight() * sp);
            if (i == 0) { slope.startNewSubPath (pt); fill.startNewSubPath (in.getX(), in.getBottom()); fill.lineTo (pt); }
            else { slope.lineTo (pt); fill.lineTo (pt); }
        }
        fill.lineTo (in.getRight(), in.getBottom());
        fill.closeSubPath();
        g.setColour (col::bg.interpolatedWith (c, 0.55f).withMultipliedAlpha (a));
        g.fillPath (fill);
        g.setColour (c.withMultipliedAlpha (a));
        g.strokePath (slope, juce::PathStrokeType (1.6f));
        g.drawRoundedRectangle (r, 3.0f, on ? 2.0f : 1.0f);
        if (r.getWidth() > 64.0f) text (g, r.getX() + 6.0f, r.getY() + 3.0f, "TAPE STOP", col::ink.withMultipliedAlpha (a), 7.0f, W::bold, -1, 0.8f);
        return;
    }
    g.setColour (c.withMultipliedAlpha (a));
    g.fillRoundedRectangle (r, 3.0f);
    if (on)
    {
        g.setColour (juce::Colours::white.withAlpha (0.85f));
        g.drawRoundedRectangle (r, 3.0f, 1.4f);
    }
    if (r.getWidth() > 64.0f) text (g, r.getX() + 5.0f, r.getY() + 3.0f, fxName (row), col::onInk.withMultipliedAlpha (a), 7.0f, W::bold, -1, 0.6f);
}

void SequencerPanel::paint (juce::Graphics& g)
{
    drawPanel (g, getLocalBounds().toFloat());
    const bool rolling = recArmed && recState == 2;
    titleRow (g, "SEQUENCER", "paint blocks, or arm REC and play the pads", recArmed ? col::red : col::acc);
    smallLabel (g, 632.0f, 11.0f, "GRID", 1, col::label);

    const float cw = cellW();
    const float gyEnd = rowY (kNumFx - 1) + rowH;

    // ruler: bar numbers, and beats where there's room
    const int bc = std::max (1, (int) std::lround (barCells));
    const int beatCells = std::max (1, (int) std::lround (barCells / beatsPerBar));
    for (int b = 0; b * bc < cells; ++b)
    {
        const float x = xOf (b * bc);
        if (bars <= 8 || b % 2 == 0)
            text (g, x + 3.0f, gy0 - 14.0f, juce::String (b + 1), b == 0 ? col::acc : col::label, 8.5f, W::bold);
        if ((float) beatCells * cw >= 40.0f)
            for (int k = 1; k < beatsPerBar; ++k)
                text (g, xOf (b * bc + k * beatCells) + 3.0f, gy0 - 13.0f, juce::String (b + 1) + "." + juce::String (k + 1), col::faint, 7.5f, W::medium);
    }

    // the two groups' backgrounds and grid lines
    const int gc = grid();
    for (auto [a, z] : { std::pair { 0, kNumTimeFx }, { kNumTimeFx, kNumFx } })
    {
        const float top = rowY (a), bot = rowY (z - 1) + rowH;
        g.setColour (juce::Colour (15, 15, 20));
        g.fillRoundedRectangle (gx0, top, gx1 - gx0, bot - top, 3.0f);
        const int step = (float) gc * cw >= 5.0f ? gc : ((float) beatCells * cw >= 5.0f ? beatCells : bc);
        for (int k = 0; k <= cells; k += step)
        {
            const juce::Colour lc = (k % bc == 0) ? juce::Colour (52, 54, 68) : (k % beatCells == 0 ? juce::Colour (36, 38, 48) : juce::Colour (25, 26, 33));
            g.setColour (lc);
            g.drawVerticalLine ((int) std::lround (xOf (k)), top, bot);
        }
        g.setColour (juce::Colour (29, 30, 38));
        for (int r = a + 1; r < z; ++r) g.drawHorizontalLine ((int) std::lround (rowY (r)), gx0, gx1);
    }

    // row names; the colour bar mutes the row
    for (int r = 0; r < kNumFx; ++r)
    {
        const bool muted = shown.isMuted (r);
        const bool on = (active >> r & 1) != 0;
        const auto c = fxColour (r);
        const float y = rowY (r);
        const juce::Rectangle<float> bar (12.0f, y + 2.0f, 4.0f, rowH - 4.0f);
        if (muted)
        {
            g.setColour (c.withAlpha (0.9f));
            g.drawRoundedRectangle (bar.expanded (0.5f), 2.0f, 1.0f);
        }
        else
        {
            g.setColour (c);
            g.fillRoundedRectangle (bar, 2.0f);
        }
        if (on && ! muted)
        {
            g.setColour (c.withAlpha (0.14f));
            g.fillRoundedRectangle (8.0f, y + 1.0f, gx0 - 14.0f, rowH - 2.0f, 4.0f);
        }
        const float tx = text (g, 24.0f, y + 4.5f, fxName (r), muted ? col::faint : (on ? c.brighter (0.3f) : col::ink), 9.0f, W::bold, -1, 0.6f);
        if (muted) text (g, tx + 6.0f, y + 6.0f, "MUTED", col::faint, 6.5f, W::bold, -1, 1.0f);
        if (r == hoverRow && drag == Drag::none)
        {
            g.setColour (col::acc.withAlpha (0.05f));
            g.fillRect (gx0, y, gx1 - gx0, rowH);
        }
    }

    // blocks
    for (int r = 0; r < kNumFx; ++r)
        for (auto [f, l] : shown.blocksOf (r)) drawBlock (g, r, f, l, shown.isMuted (r));

    // REC: a held pad's block grows from where it landed to the play position
    if (rolling && phase >= 0.0f)
    {
        const float now = phase * (float) cells;
        for (int r = 0; r < kNumFx; ++r)
        {
            const float o = openShown[(size_t) r];
            if (o < 0.0f || now <= o) continue;
            const auto c = fxColour (r);
            const float x0 = gx0 + o * cellW() + 1.0f, x1 = gx0 + now * cellW();
            const juce::Rectangle<float> box (x0, rowY (r) + 2.5f, std::max (2.0f, x1 - x0), rowH - 5.0f);
            g.setColour (c.withAlpha (0.35f));
            g.fillRoundedRectangle (box, 3.0f);
            g.setColour (c);
            g.drawRoundedRectangle (box, 3.0f, 1.4f);
        }
    }

    // play position (red while REC records)
    if (rolling)
    {
        g.setColour (col::red);
        g.fillRect (gx0, gy0 - 2.0f, gx1 - gx0, 1.5f);
    }
    if (phase >= 0.0f)
    {
        const float x = gx0 + phase * (gx1 - gx0);
        g.setColour (rolling ? col::red : col::ink);
        g.drawLine (x, gy0 - 4.0f, x, gyEnd, 1.2f);
        juce::Path tri;
        tri.addTriangle (x - 4.0f, gy0 - 7.0f, x + 4.0f, gy0 - 7.0f, x, gy0 - 1.0f);
        g.fillPath (tri);
    }

    // help lines
    if (! recArmed)
    {
        text (g, gx0, gyEnd + 8.0f, "click or drag to paint, right-click to erase, drag a block's edge to make it longer", col::muted, 8.5f, W::regular);
        text (g, gx1, gyEnd + 8.0f, "click a colour bar to mute that row", col::muted, 8.5f, W::regular, 1);
    }
    else
    {
        const bool replace = proc.getPlain ("rec_mode") > 0.5f;
        const juce::String line = recState == 2
            ? "Recording pass " + juce::String (std::max (1, recPass)) + ": hold a pad and it paints into its row, snapped to the GRID. "
                  + (replace ? "REPLACE clears a row the first time you press its pad." : "Every pass adds on.")
            : (recState == 1 ? juce::String ("REC is on: it starts recording at the top of the next pattern. Hold a pad to paint it in.")
                             : juce::String ("REC is on: it records from the top of the pattern while your song plays. Hold a pad to paint it in."));
        text (g, gx0, gyEnd + 8.0f, line, col::red, 8.5f, W::regular);
        text (g, gx1, gyEnd + 8.0f, "press REC again to stop", col::red.withAlpha (0.75f), 8.5f, W::regular, 1);
    }
}

void SequencerPanel::mouseMove (const juce::MouseEvent& e)
{
    const int r = rowAt (e.position.y);
    if (r != hoverRow) { hoverRow = r; repaint(); }
    if (r < 0) { setMouseCursor (juce::MouseCursor::NormalCursor); return; }
    if (e.position.x < gx0) { setMouseCursor (juce::MouseCursor::PointingHandCursor); return; }
    int f = 0, l = 0;
    const auto d = edgeAt (r, e.position.x, f, l);
    setMouseCursor (d == Drag::resizeLeft || d == Drag::resizeRight ? juce::MouseCursor::LeftRightResizeCursor
                    : d == Drag::move ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::CrosshairCursor);
}

void SequencerPanel::mouseExit (const juce::MouseEvent&)
{
    if (hoverRow >= 0) { hoverRow = -1; repaint(); }
}

juce::String SequencerPanel::getTooltip()
{
    const auto pos = getMouseXYRelative().toFloat();
    const int r = rowAt (pos.y);
    if (r < 0 || pos.x > gx1) return {};
    if (pos.x < gx0)
        return juce::String (fxName (r)) + ": " + fxLine (r) + ". Click its colour bar to " + (shown.isMuted (r) ? "unmute" : "mute") + " the row.";
    return {};
}

void SequencerPanel::mouseDown (const juce::MouseEvent& e)
{
    drag = Drag::none;
    const int r = rowAt (e.position.y);
    if (r < 0 || e.position.x > gx1 + 2.0f) return;
    if (e.position.x < gx0)
    {
        if (! e.mods.isPopupMenu() && e.position.x < 22.0f + 80.0f) proc.toggleRowMute (r);
        return;
    }
    startBlocks = proc.getBlocks();
    dragRow = r;
    proc.beginEdit();
    const int c = cellAt (e.position.x);
    if (e.mods.isPopupMenu())
    {
        drag = Drag::erase;
        mouseDrag (e);
        return;
    }
    int f = 0, l = 0;
    const auto d = edgeAt (r, e.position.x, f, l);
    if (d != Drag::none)
    {
        drag = d;
        dragFirst = f;
        dragLen = l;
        grabOffset = c - f;
        return;
    }
    const int g = grid();
    drag = Drag::paint;
    anchor = (c / g) * g;
    mouseDrag (e);
}

void SequencerPanel::mouseDrag (const juce::MouseEvent& e)
{
    if (drag == Drag::none) return;
    const int g = grid();
    const float cellPos = (e.position.x - gx0) / cellW();
    const int c = cellAt (e.position.x);
    auto b = startBlocks;
    switch (drag)
    {
        case Drag::paint:
        {
            const int cur = (c / g) * g;
            const int from = std::min (anchor, cur), to = std::min (cells, std::max (anchor, cur) + g);
            b.addBlock (dragRow, from, std::max (1, to - from));
            break;
        }
        case Drag::erase:
        {
            b = proc.getBlocks();
            const int r = rowAt (e.position.y);
            int f = 0, l = 0;
            if (r >= 0 && e.position.x >= gx0 && e.position.x < gx1 && b.blockAt (r, c, f, l)) b.eraseRange (r, f, l);
            break;
        }
        case Drag::move:
        {
            const int nf = juce::jlimit (0, std::max (0, cells - dragLen), snap ((float) (c - grabOffset)));
            b.eraseRange (dragRow, dragFirst, dragLen);
            b.addBlock (dragRow, nf, dragLen);
            break;
        }
        case Drag::resizeRight:
        {
            const int end = std::max (dragFirst + std::min (g, dragLen), snap (cellPos));
            b.eraseRange (dragRow, dragFirst, dragLen);
            b.addBlock (dragRow, dragFirst, std::min (cells, end) - dragFirst);
            break;
        }
        case Drag::resizeLeft:
        {
            const int last = dragFirst + dragLen;
            const int nf = std::min (last - std::min (g, dragLen), snap (cellPos));
            b.eraseRange (dragRow, dragFirst, dragLen);
            b.addBlock (dragRow, std::max (0, nf), last - std::max (0, nf));
            break;
        }
        case Drag::none: break;
    }
    proc.setBlocks (b);
    update();
}

void SequencerPanel::mouseUp (const juce::MouseEvent&)
{
    if (drag != Drag::none) proc.endEdit();
    drag = Drag::none;
}

// ============================================================================ PadTile
void PadTile::Dots::paintButton (juce::Graphics& g, bool over, bool)
{
    const auto r = getLocalBounds().toFloat().reduced (1.0f);
    g.setColour (col::panel.interpolatedWith (colour, open ? 0.55f : (over ? 0.35f : 0.18f)));
    g.fillEllipse (r);
    g.setColour (open || over ? colour : col::panel.interpolatedWith (colour, 0.6f));
    g.drawEllipse (r, 1.0f);
    g.setColour (col::ink);
    const float d = 2.2f;
    for (int i = -1; i <= 1; ++i)
        g.fillEllipse (r.getCentreX() + (float) i * 3.5f - d * 0.5f, r.getCentreY() - d * 0.5f, d, d);
}

PadTile::PadTile (GlisAudioProcessor& p, int e)
    : Learnable (*this, fxPadId (e)), fx (e), proc (p), dots (fxColour (e)), dice (fxColour (e))
{
    setTooltip (juce::String (def (fxPadId (e)).tip) + " Right-click for MIDI learn.");
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
    dots.setTooltip (juce::String (fxName (e)) + "'s settings. They shape its pad and every " + fxName (e) + " block you paint.");
    dots.onClick = [this] { if (onSettings) onSettings(); };
    addAndMakeVisible (dots);
    if (e == fxGlitch || e == fxShuffle)
    {
        dice.setTooltip (e == fxGlitch ? "NEW GLITCH: rolls new jumps and switches LOCK on, so every glitch plays this one."
                                       : "NEW SHUFFLE: deals a new order and switches LOCK on, so every shuffle plays this one.");
        dice.onClick = [this] { if (fx == fxGlitch) proc.rollGlitch(); else proc.rollShuffle(); };
        addAndMakeVisible (dice);
    }
}

void PadTile::resized()
{
    dots.setBounds (getWidth() - 25, 7, 17, 17);
    dice.setBounds (getWidth() - 47, 8, 15, 15);
}

juce::String PadTile::valueText() const
{
    auto txt = [this] (const char* id) { return proc.apvts.getParameter (id)->getCurrentValueAsText().toUpperCase(); };
    switch (fx)
    {
        case fxStop:    return "LENGTH " + txt ("stop_len");
        case fxSpin:    return "SPEED " + txt ("spin_speed");
        case fxHalf:    return "SPEED " + txt ("half_speed") + (proc.getPlain ("half_key") > 0.5f ? "  KEEP KEY" : "");
        case fxRev:     return "SLICE " + txt ("rev_slice");
        case fxStretch: return "AMOUNT " + txt ("str_amount");
        case fxFreeze:  return txt ("frz_hold");
        case fxRepeat:  return "SLICE " + txt ("rep_slice");
        case fxShuffle: return "SLICE " + txt ("shf_slice") + (proc.getPlain ("shf_lock") > 0.5f ? "  LOCKED" : "");
        case fxScratch: return txt ("scr_move");
        case fxGlitch:  return txt ("gl_mode") + (proc.getPlain ("gl_lock") > 0.5f ? "  LOCKED" : "");
        case fxCrush:   return txt ("cr_bits");
        default: return {};
    }
}

void PadTile::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu())
    {
        if (Learnable::host() != nullptr) Learnable::host()->learnMenu (fxPadId (fx), *this);
        return;
    }
    down = true;
    proc.padPress (fx, true);
    repaint();
}

void PadTile::mouseUp (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu() || ! down) return;
    down = false;
    proc.padPress (fx, false);
    repaint();
}

void PadTile::update()
{
    auto& e = proc.getEngine();
    const bool on = ((e.fxActive.load() >> fx) & 1) != 0;
    const bool pad = ((e.padsActive.load() >> fx) & 1) != 0;
    const bool wait = ((e.padsWaiting.load() >> fx) & 1) != 0;
    const bool lat = proc.getPlain ("latch") > 0.5f && proc.getPlain (fxPadId (fx)) > 0.5f;
    const bool rec = proc.isRecArmed() && proc.getRecState() == 2;
    pulse = wait ? std::fmod (pulse + 0.2f, juce::MathConstants<float>::twoPi) : 0.0f;
    const auto v = valueText();
    if (on != lit || pad != fromPad || wait != waiting || lat != latched || v != value || rec != recording || wait)
    {
        lit = on; fromPad = pad; waiting = wait; latched = lat; value = v; recording = rec;
        repaint();
    }
}

void PadTile::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat().reduced (1.0f);
    const auto c = fxColour (fx);
    const bool hot = fromPad || down;
    const float fill = hot ? 0.42f : (lit ? 0.24f : (waiting ? 0.12f + 0.1f * std::sin (pulse) : (latched ? 0.2f : 0.1f)));
    g.setColour (col::panel.interpolatedWith (c, fill));
    g.fillRoundedRectangle (r, 7.0f);
    const bool edge = hot || dots.open || latched;
    g.setColour (edge ? c : col::panel.interpolatedWith (c, isMouseOver() || lit ? 0.75f : 0.45f));
    g.drawRoundedRectangle (r, 7.0f, edge ? 2.0f : 1.0f);
    text (g, 11.0f, 8.0f, fxName (fx), col::ink, 11.0f, W::extraBold, -1, 1.0f);
    g.setColour (c);
    g.fillRoundedRectangle (11.0f, 27.0f, 24.0f, 2.0f, 1.0f);
    const juce::String sub = hot ? (recording ? juce::String (juce::CharPointer_UTF8 ("playing \xe2\x80\xa2 recording")) : juce::String ("playing"))
                                 : (waiting ? "waiting for the beat" : (latched ? "latched" : (lit ? "playing a block" : "hold to play")));
    text (g, 11.0f, 33.0f, sub, hot && recording ? col::red.brighter (0.2f) : (hot || lit || latched ? col::label : col::muted), 8.5f, W::regular);
    const juce::Rectangle<float> strip (8.0f, r.getBottom() - 17.0f, r.getWidth() - 14.0f, 13.0f);
    g.setColour (juce::Colours::black.withAlpha (0.28f));
    g.fillRoundedRectangle (strip, 3.0f);
    text (g, strip.getCentreX(), strip.getY() + 1.5f, value, col::label, 7.5f, W::bold, 0, 1.0f);
}

// ============================================================================ PadCard
namespace
{
struct CardSpec
{
    const char* chipsId; const char* chipsLabel; std::vector<const char*> chipLabels;
    const char* extraId; std::vector<const char*> extraLabels;
    bool dice; const char* lockId; const char* seedId;
    std::vector<std::pair<const char*, const char*>> knobs;
    bool freqBar, graph;
    const char* note;
};

const CardSpec& cardSpec (int fx)
{
    static const CardSpec specs[] = {
        { "stop_len", "LENGTH", { "1/8", "1/4", "1/2", "1 BAR", "2 BARS" }, nullptr, {}, false, nullptr, nullptr,
          { { "stop_curve", "CURVE" }, { "stop_pitch", "PITCH" }, { "stop_start", "START UP" }, { "stop_wobble", "WOBBLE" } }, false, true,
          "START UP speeds the tape back up when the block or pad ends" },
        { "spin_len", "LENGTH", { "1/8", "1/4", "1/2", "1 BAR" }, nullptr, {}, false, nullptr, nullptr,
          { { "spin_speed", "SPEED" }, { "spin_curve", "CURVE" }, { "spin_blur", "BLUR" } }, false, false,
          "SPEED: how fast the hand pulls the record back" },
        { "half_speed", "SPEED", { "1/2", "1/3", "1/4", "2x" }, "half_key", { "TAPE", "KEEP KEY" }, false, nullptr, nullptr,
          { { "half_glide", "GLIDE IN" }, { "half_smooth", "SMOOTH" }, { "half_tone", "TONE" } }, false, false,
          "TAPE gets lower as it slows, KEEP KEY stays in key" },
        { "rev_slice", "SLICE", { "1/16", "1/8", "1/4", "1/2", "1 BAR" }, nullptr, {}, false, nullptr, nullptr,
          { { "rev_fade", "FADE" }, { "rev_pitch", "PITCH" }, { "rev_tail", "TAIL" } }, false, false,
          "TAIL lets the backwards sound ring past the block" },
        { "str_amount", "AMOUNT", { "2x", "4x", "8x", "16x" }, nullptr, {}, false, nullptr, nullptr,
          { { "str_grain", "GRAIN" }, { "str_smear", "SMEAR" }, { "str_spread", "SPREAD" } }, false, false,
          "smears the slice out, the pitch stays put" },
        { "frz_hold", "HOLD", { "BUZZ", "DRONE" }, nullptr, {}, false, nullptr, nullptr,
          { { "frz_size", "SIZE" }, { "frz_drift", "DRIFT" }, { "frz_tone", "TONE" }, { "frz_fade", "FADE IN" } }, false, false,
          "BUZZ is short and gritty, DRONE is smooth and wide" },
        { "rep_slice", "SLICE", { "1/4", "1/8", "1/16", "1/32", "1/64" }, nullptr, {}, false, nullptr, nullptr,
          { { "rep_decay", "DECAY" }, { "rep_pitch", "PITCH STEP" }, { "rep_ramp", "RAMP" }, { "rep_gate", "GATE" } }, false, false,
          "RAMP speeds the repeats up, GATE cuts each one short" },
        { "shf_slice", "SLICE", { "1/8", "1/16", "1/32" }, nullptr, {}, true, "shf_lock", "shf_seed",
          { { "shf_amount", "AMOUNT" }, { "shf_back", "BACKWARDS" }, { "shf_skip", "SKIP" } }, false, false,
          "the dice deals a new order and locks it, so every loop plays it" },
        { "scr_move", "MOVE", { "BACK & FORTH", "CHIRP", "CUTS" }, nullptr, {}, false, nullptr, nullptr,
          { { "scr_rate", "RATE" }, { "scr_depth", "DEPTH" }, { "scr_fader", "FADER" } }, false, false,
          "FADER cuts the sound on the pull back, like a DJ" },
        { "gl_mode", "MODE", { "CLASSIC", "JUMP", "SWEEP UP", "SWEEP DOWN" }, nullptr, {}, true, "gl_lock", "gl_seed",
          { { "gl_chaos", "CHAOS" }, { "gl_range", "RANGE" }, { "gl_rate", "RATE" }, { "gl_accel", "ACCEL" }, { "gl_spread", "SPREAD" } }, true, false,
          nullptr },
        { "cr_burst", "BURST", { "1/32", "1/16", "1/8", "1/4" }, nullptr, {}, false, nullptr, nullptr,
          { { "cr_bits", "BITS" }, { "cr_rate", "RATE" }, { "cr_drive", "DRIVE" }, { "cr_mix", "MIX" } }, false, false,
          "short bursts of crunch, the rest stays clean" } };
    return specs[juce::jlimit (0, kNumFx - 1, fx)];
}

constexpr int kCardW = 452, kChipsY = 38, kKnobsY = 68, kKnobsH = 74;
}

PadCard::PadCard (GlisAudioProcessor& p, int e)
    : fx (e), proc (p), colour (fxColour (e))
{
    const auto& s = cardSpec (e);
    juce::StringArray labels;
    for (auto* l : s.chipLabels) labels.add (l);
    chips = std::make_unique<ChoiceChips> (p.apvts, s.chipsId, labels);
    chipsLabel = s.chipsLabel;
    chips->setFontSize (8.5f);
    chips->gap = 5;
    for (auto* b : chips->buttons) { b->getProperties().set ("radius", 9.0); setFill (*b, colour); }
    addAndMakeVisible (*chips);
    if (s.extraId != nullptr)
    {
        juce::StringArray el;
        for (auto* l : s.extraLabels) el.add (l);
        extra = std::make_unique<ChoiceChips> (p.apvts, s.extraId, el);
        extra->setFontSize (8.5f);
        extra->gap = 5;
        for (auto* b : extra->buttons) { b->getProperties().set ("radius", 9.0); setFill (*b, colour); }
        addAndMakeVisible (*extra);
    }
    if (s.dice)
    {
        dice = std::make_unique<DiceButton> (colour);
        dice->setTooltip (e == fxGlitch ? "NEW: rolls new jumps and switches LOCK on, so you hear it every time."
                                        : "NEW: deals a new order and switches LOCK on, so you hear it every time.");
        dice->onClick = [this] { if (fx == fxGlitch) proc.rollGlitch(); else proc.rollShuffle(); repaint(); };
        addAndMakeVisible (*dice);
        lock = std::make_unique<ParamToggle> (p.apvts, s.lockId, "LOCK");
        lock->getProperties().set ("fontSize", 8.0f);
        lock->getProperties().set ("radius", 9.0);
        setFill (*lock, colour);
        addAndMakeVisible (*lock);
        seedId = s.seedId;
    }
    for (auto [id, title] : s.knobs)
    {
        auto* k = knobs.add (new Knob (p.apvts, id, title));
        setArc (k->slider, colour);
        k->titleSize = 7.5f; k->valueSize = 9.0f; k->titleH = 14; k->valueH = 15;
        addAndMakeVisible (k);
        if (juce::String (id) == "gl_range")
            k->format = [] (float v) { return juce::String (juce::CharPointer_UTF8 ("\xc2\xb1")) + juce::String (v, 1) + " oct"; };
    }
    freqBar = s.freqBar;
    graph = s.graph;
    note = s.note != nullptr ? s.note : "";

    int h = kKnobsY + kKnobsH + 6;
    if (freqBar) h += 40;
    if (graph) h += 82;
    if (note.isNotEmpty()) h += 18;
    setSize (kCardW, h);

    // repaint when anything the card draws by hand changes
    if (graph) watchIds = { "stop_curve", "stop_pitch", "stop_start", "stop_len", "stop_wobble" };
    if (freqBar) watchIds = { "gl_lo", "gl_hi" };
    if (! seedId.empty()) watchIds.push_back (seedId);
    watched.assign (watchIds.size(), -1.0e9f);
    ticker.f = [this]
    {
        bool changed = false;
        for (size_t i = 0; i < watchIds.size(); ++i)
        {
            const float v = proc.getPlain (watchIds[i]);
            if (std::abs (v - watched[i]) > 1.0e-6f) { watched[i] = v; changed = true; }
        }
        if (changed) repaint();
    };
    ticker.startTimerHz (20);
}

PadCard::~PadCard() { ticker.stopTimer(); }

void PadCard::resized()
{
    const auto f = LnF::inter (W::bold, 7.5f, 1.2f);
    const int lx = 14 + (int) juce::GlyphArrangement::getStringWidth (f, chipsLabel) + 10;
    int cw = 0;
    for (auto* b : chips->buttons) cw += std::max (34, (int) juce::GlyphArrangement::getStringWidth (LnF::inter (W::medium, 8.5f), b->getButtonText()) + 18) + chips->gap;
    chips->setBounds (lx, kChipsY, cw - chips->gap, 19);
    if (extra != nullptr) extra->setBounds (getWidth() - 14 - 132, kChipsY, 132, 19);
    if (dice != nullptr)
    {
        lock->setBounds (getWidth() - 14 - 46, 8, 46, 19);
        dice->setBounds (getWidth() - 14 - 46 - 26, 9, 17, 17);
    }
    const int n = knobs.size();
    const float span = (float) (getWidth() - 28) / (float) std::max (1, n);
    for (int i = 0; i < n; ++i)
        knobs[i]->setBounds ((int) (14.0f + span * (float) i + span * 0.5f) - 42, kKnobsY, 84, kKnobsH);
}

juce::Rectangle<float> PadCard::barArea() const { return { 104.0f, (float) (kKnobsY + kKnobsH + 18), (float) getWidth() - 128.0f, 8.0f }; }
juce::Rectangle<float> PadCard::graphArea() const { return { 14.0f, (float) (kKnobsY + kKnobsH + 4), (float) getWidth() - 28.0f, 74.0f }; }

float PadCard::freqToX (float hz) const
{
    const auto b = barArea();
    return b.getX() + b.getWidth() * (float) (std::log (juce::jlimit (20.0f, 20000.0f, hz) / 20.0f) / std::log (1000.0f));
}

float PadCard::xToFreq (float x) const
{
    const auto b = barArea();
    const float t = juce::jlimit (0.0f, 1.0f, (x - b.getX()) / b.getWidth());
    return 20.0f * std::pow (1000.0f, t);
}

void PadCard::mouseDown (const juce::MouseEvent& e)
{
    if (! freqBar || ! barArea().expanded (8.0f, 10.0f).contains (e.position)) return;
    const float xl = freqToX (proc.getPlain ("gl_lo")), xh = freqToX (proc.getPlain ("gl_hi"));
    dragThumb = std::abs (e.position.x - xl) <= std::abs (e.position.x - xh) ? 0 : 1;
    proc.beginEdit();
    mouseDrag (e);
}

void PadCard::mouseDrag (const juce::MouseEvent& e)
{
    if (dragThumb < 0) return;
    const float f = xToFreq (e.position.x);
    if (dragThumb == 0) proc.setParamPlain ("gl_lo", std::min (f, proc.getPlain ("gl_hi")));
    else proc.setParamPlain ("gl_hi", std::max (f, proc.getPlain ("gl_lo")));
    repaint();
}

void PadCard::mouseUp (const juce::MouseEvent&)
{
    if (dragThumb >= 0) proc.endEdit();
    dragThumb = -1;
}

void PadCard::paintStopGraph (juce::Graphics& g, juce::Rectangle<float> a) const
{
    g.setColour (juce::Colour (15, 15, 20));
    g.fillRoundedRectangle (a, 5.0f);
    text (g, a.getX() + 8.0f, a.getY() + 5.0f, "tape speed", col::faint, 7.5f, W::medium);
    const float k = std::exp2 ((proc.getPlain ("stop_curve") / 100.0f - 0.5f) * 4.0f);
    const bool startUp = proc.getPlain ("stop_start") > 0.5f;
    const float wob = proc.getPlain ("stop_wobble") / 100.0f;
    const auto in = a.reduced (8.0f, 6.0f).withTrimmedTop (12.0f);
    const float fallEnd = 0.72f, holdEnd = startUp ? 0.84f : 1.0f;
    juce::Path pth;
    for (int i = 0; i <= 120; ++i)
    {
        const float f = (float) i / 120.0f;
        float v;
        if (f < 0.08f) v = 1.0f;
        else if (f < fallEnd)
        {
            const float x = (f - 0.08f) / (fallEnd - 0.08f);
            v = (1.0f - std::pow (x, k)) * (1.0f + wob * 0.06f * std::sin (x * 40.0f));
        }
        else if (f < holdEnd) v = 0.0f;
        else v = std::pow ((f - holdEnd) / (1.0f - holdEnd), 0.6f);
        const juce::Point<float> pt (in.getX() + in.getWidth() * f, in.getBottom() - in.getHeight() * juce::jlimit (0.0f, 1.05f, v));
        if (i == 0) pth.startNewSubPath (pt); else pth.lineTo (pt);
    }
    g.setColour (colour);
    g.strokePath (pth, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    text (g, in.getX() + in.getWidth() * 0.42f, in.getBottom() - 16.0f, "slows, pitch drops", col::muted, 7.5f, W::regular, 0);
    if (startUp) text (g, in.getRight(), in.getBottom() - 16.0f, "START UP", col::muted, 7.5f, W::regular, 1);
}

void PadCard::paint (juce::Graphics& g)
{
    g.setColour (colour);
    g.fillEllipse (14.0f, 13.0f, 7.0f, 7.0f);
    const float x = text (g, 28.0f, 9.0f, fxName (fx), col::ink, 11.0f, W::extraBold, -1, 1.6f);
    text (g, x + 10.0f, 10.5f, fxLine (fx), col::muted, 8.5f, W::regular);
    smallLabel (g, 14.0f, (float) kChipsY + 5.0f, chipsLabel, -1, col::label);
    if (! seedId.empty())
        text (g, (float) getWidth() - 14.0f - 46.0f - 32.0f, 12.0f, "#" + juce::String ((int) std::lround (proc.getPlain (seedId))), col::label, 8.0f, W::bold, 1);

    int y = kKnobsY + kKnobsH + 4;
    if (graph) { paintStopGraph (g, graphArea()); y += 82; }
    if (freqBar)
    {
        const auto b = barArea();
        smallLabel (g, 14.0f, b.getY() - 2.0f, "FREQ JUMP", -1, col::label);
        g.setColour (col::track);
        g.fillRoundedRectangle (b, 4.0f);
        const float lo = proc.getPlain ("gl_lo"), hi = proc.getPlain ("gl_hi");
        const float xl = freqToX (lo), xh = freqToX (hi);
        g.setColour (colour.withAlpha (0.55f));
        g.fillRoundedRectangle (xl, b.getY(), std::max (1.0f, xh - xl), b.getHeight(), 4.0f);
        auto fmt = [] (float hz) { return hz >= 1000.0f ? juce::String (hz / 1000.0f, hz < 10000.0f ? 1 : 0) + " kHz" : juce::String ((int) std::lround (hz)) + " Hz"; };
        for (auto [px, v] : { std::pair { xl, lo }, { xh, hi } })
        {
            g.setColour (colour);
            g.fillEllipse (px - 6.0f, b.getCentreY() - 6.0f, 12.0f, 12.0f);
            g.setColour (col::ink);
            g.drawEllipse (px - 6.0f, b.getCentreY() - 6.0f, 12.0f, 12.0f, 1.3f);
            text (g, px, b.getBottom() + 6.0f, fmt (v), col::label, 8.0f, W::medium, 0);
        }
        y += 40;
    }
    if (note.isNotEmpty()) text (g, 14.0f, (float) getHeight() - 17.0f, note, col::muted, 8.5f, W::regular);
}

// ============================================================================ PadsPanel
juce::Rectangle<int> PadsPanel::tileArea (int slot)
{
    const int w = 149, h = 64, gap = 9;
    const int r = slot / 6, c = slot % 6;
    return { 14 + c * (w + gap), 32 + r * (h + 8), w, h };
}

PadsPanel::PadsPanel (GlisAudioProcessor& p)
    : proc (p), latch (p.apvts, "latch", "LATCH"), quant (p.apvts, "quantise"),
      lock ([&p] { return p.isLocked (1); }, [&p] (bool b) { p.setLocked (1, b); })
{
    for (int e = 0; e < kNumFx; ++e)
    {
        auto* pad = pads.add (new PadTile (p, e));
        pad->onSettings = [this, e] { openCard (e); };
        addAndMakeVisible (pad);
    }
    latch.getProperties().set ("fontSize", 9.0f);
    latch.getProperties().set ("radius", 9.0);
    latch.setTooltip (def ("latch").tip);
    quant.big = true;
    quant.fontSize = 9.0f;
    quant.setTooltip (def ("quantise").tip);
    lock.setTooltip ("LOCK: RANDOMISE leaves the pads' settings alone while it's locked.");
    addAndMakeVisible (latch);
    addAndMakeVisible (quant);
    addAndMakeVisible (lock);
}

PadsPanel::~PadsPanel()
{
    if (card != nullptr) card->dismiss();
}

void PadsPanel::openCard (int fx)
{
    auto* parent = getParentComponent();
    if (parent == nullptr || fx < 0 || fx >= kNumFx) return;
    if (card != nullptr) card->dismiss();
    const auto area = pads[fx]->getBounds().translated (getX(), getY());
    auto& box = juce::CallOutBox::launchAsynchronously (std::make_unique<PadCard> (proc, fx), area, parent);
    box.getProperties().set ("edge", (juce::int64) fxColour (fx).getARGB());
    card = &box;
    cardFx = fx;
}

void PadsPanel::resized()
{
    for (int e = 0; e < kNumFx; ++e) pads[e]->setBounds (tileArea (e));
    const auto t = tileArea (11);
    latch.setBounds (t.getX() + 10, t.getY() + 8, t.getWidth() - 20, 20);
    quant.setBounds (t.getX() + 72, t.getY() + 36, t.getWidth() - 82, 20);
    lock.setBounds (getWidth() - 26, 8, 12, 15);
}

void PadsPanel::update()
{
    const bool rec = proc.isRecArmed();
    static const char* gridNames[] = { "1/4", "1/8", "1/16", "1/32" };
    const juce::String gn = gridNames[juce::jlimit (0, 3, (int) std::lround (proc.getPlain ("seq_grid")))];
    if (rec != recShown || gn != gridShown)
    {
        recShown = rec; gridShown = gn;
        quant.setVisible (! rec);
        repaint (tileArea (11));
    }
    if (card == nullptr) cardFx = -1;
    for (auto* p : pads)
    {
        p->setCardOpen (p->fx == cardFx);
        p->update();
    }
}

void PadsPanel::paint (juce::Graphics& g)
{
    drawPanel (g, getLocalBounds().toFloat());
    titleRow (g, "PADS", "hold one to play it live: it lands on the beat and records into your DAW as automation", col::acc);
    const auto t = tileArea (11).toFloat().reduced (1.0f);
    g.setColour (col::panel2);
    g.fillRoundedRectangle (t, 7.0f);
    g.setColour (col::edge);
    g.drawRoundedRectangle (t, 7.0f, 1.0f);
    smallLabel (g, t.getX() + 10.0f, t.getY() + 41.0f, "LANDS ON", -1, recShown ? col::red : col::muted);
    if (recShown)
    {
        // while REC is on the pads land on the SEQUENCER's GRID, so what you hear is what gets painted
        const juce::Rectangle<float> box ((float) t.getX() + 71.0f, (float) t.getY() + 35.0f, t.getWidth() - 81.0f, 20.0f);
        g.setColour (col::red.withAlpha (0.14f));
        g.fillRoundedRectangle (box, 4.0f);
        g.setColour (col::red.withAlpha (0.7f));
        g.drawRoundedRectangle (box, 4.0f, 1.0f);
        text (g, box.getCentreX(), box.getY() + 4.5f, "GRID " + gridShown, col::ink, 9.0f, W::bold, 0, 0.5f);
    }
}

// ============================================================================ SoundPanel
namespace
{
struct SoundInfo { const char* id; const char* title; const char* line; };
const SoundInfo& soundInfo (int i)
{
    static const SoundInfo s[] = {
        { "s_bend", "BEND", "how hard the effects push" }, { "s_chop", "CHOP", "grain size and chaos" },
        { "s_tape", "TAPE", "wow and warmth" }, { "s_dirt", "DIRT", "crush and a darker tone" },
        { "s_space", "SPACE", "synced echo and width" }, { "sweep", "FILTER", "sweep it by hand" },
        { "low_keep", "LOW KEEP", "kick and bass stay dry" }, { "mix", "MIX", "how much you hear" } };
    return s[juce::jlimit (0, 7, i)];
}
}

juce::Colour SoundPanel::colourFor (int i)
{
    static const juce::Colour c[] = { col::acc, col::pink, col::amber, col::red, col::violet, col::sky, col::mint, col::acc };
    return c[juce::jlimit (0, 7, i)];
}

SoundPanel::SoundPanel (GlisAudioProcessor& p)
    : proc (p), lock ([&p] { return p.isLocked (2); }, [&p] (bool b) { p.setLocked (2, b); })
{
    for (int i = 0; i < 8; ++i)
    {
        auto* k = knobs.add (new Knob (p.apvts, soundInfo (i).id));
        k->showTitle = false;
        k->showValue = false;
        setArc (k->slider, colourFor (i));
        addAndMakeVisible (k);
        shown.add ({});
    }
    lock.setTooltip ("LOCK: RANDOMISE leaves SOUND and MODES alone while it's locked.");
    addAndMakeVisible (lock);
}

void SoundPanel::resized()
{
    const float cw = (float) getWidth() / 8.0f;
    for (int i = 0; i < 8; ++i)
        knobs[i]->setBounds ((int) (cw * ((float) i + 0.5f)) - 34, 72, 68, 68);
    lock.setBounds (getWidth() - 26, 8, 12, 15);
}

void SoundPanel::update()
{
    for (int i = 0; i < knobs.size(); ++i)
    {
        const auto t = proc.apvts.getParameter (knobs[i]->id)->getCurrentValueAsText();
        if (t != shown[i])
        {
            shown.set (i, t);
            const float cw = (float) getWidth() / 8.0f;
            repaint ((int) (cw * (float) i), 144, (int) cw, 26);
        }
    }
}

void SoundPanel::paint (juce::Graphics& g)
{
    drawPanel (g, getLocalBounds().toFloat());
    titleRow (g, "SOUND", "eight big knobs, the same eight as on your keyboard", col::acc);
    const float cw = (float) getWidth() / 8.0f;
    for (int i = 0; i < 8; ++i)
    {
        const auto& s = soundInfo (i);
        const float cx = cw * ((float) i + 0.5f);
        if (i > 0) { g.setColour (col::edge); g.drawVerticalLine ((int) (cw * (float) i), 34.0f, (float) getHeight() - 12.0f); }
        text (g, cx, 36.0f, s.title, colourFor (i), 13.0f, W::extraBold, 0, 1.3f);
        text (g, cx, 55.0f, s.line, col::muted, 8.0f, W::regular, 0);
        const auto f = LnF::inter (W::medium, 10.0f);
        const float tw = juce::GlyphArrangement::getStringWidth (f, shown[i]);
        const float x0 = cx - (tw + 18.0f) * 0.5f;
        numberBadge (g, { x0, 150.0f, 14.0f, 14.0f }, i + 1, colourFor (i));
        text (g, x0 + 18.0f, 150.5f, shown[i], col::ink, 10.0f, W::medium);
    }
}

// ============================================================================ WetDryView
void WetDryView::update()
{
    auto& e = proc.getEngine();
    const int w = e.fifoWrite.load();
    if (readPos < 0) { readPos = w; return; }
    int n = (w - readPos + Engine::fifoSize) % Engine::fifoSize;
    if (n == 0) return;
    float pw = 0.0f, pd = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        const int k = (readPos + i) % Engine::fifoSize;
        pw = std::max (pw, std::abs (e.fifo[k]));
        pd = std::max (pd, std::abs (e.fifoDry[k]));
    }
    readPos = w;
    std::rotate (wet.begin(), wet.begin() + 1, wet.end());
    std::rotate (dry.begin(), dry.begin() + 1, dry.end());
    wet.back() = std::min (1.0f, pw);
    dry.back() = std::min (1.0f, pd);
    if (flash > 0.0f) flash = std::max (0.0f, flash - 0.04f);
    repaint();
}

juce::String WetDryView::getTooltip()
{
    if (status.isNotEmpty() && juce::Time::getMillisecondCounter() < statusUntil) return status;
    return "DRAG OUT: drag this into your DAW to drop the last pattern GLIS played as audio. Right-click to open the folder.";
}

void WetDryView::note (const juce::String& s, bool good)
{
    status = s;
    statusUntil = juce::Time::getMillisecondCounter() + 6000;
    flash = 1.0f;
    flashGood = good;
    repaint();
}

juce::Result WetDryView::startFile (juce::File& made)
{
    auto r = proc.bounceForDrag (made);
    if (r.failed()) note (r.getErrorMessage(), false);
    return r;
}

void WetDryView::mouseDown (const juce::MouseEvent& e)
{
    dragging = false;
    popup = e.mods.isPopupMenu();
    if (! popup) return;
    juce::PopupMenu m;
    m.addSectionHeader ("DRAG OUT");
    m.addItem (1, "Show the GLIS Bounces folder");
    juce::Component::SafePointer<WetDryView> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [safe] (int r)
    {
        if (safe != nullptr && r == 1) glis::bounceFolder().revealToUser();
    });
}

void WetDryView::mouseDrag (const juce::MouseEvent& e)
{
    if (popup || dragging || e.getDistanceFromDragStart() < 4) return;
    dragging = true;
    juce::File made;
    if (startFile (made).failed()) return;
    note ("Drop it on an audio track: " + made.getFileName(), true);
    juce::DragAndDropContainer::performExternalDragDropOfFiles ({ made.getFullPathName() }, false, this);
}

void WetDryView::mouseUp (const juce::MouseEvent& e)
{
    if (! popup && ! dragging && e.mouseWasClicked())
        note ("Drag this tile out of GLIS and onto a track to drop the last pattern as audio.", true);
    dragging = false;
}

void WetDryView::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat().reduced (0.5f);
    const bool over = isMouseOver (true) || dragging;
    g.setColour (col::panel);
    g.fillRoundedRectangle (r, 7.0f);
    if (flash > 0.0f)
    {
        g.setColour ((flashGood ? col::acc : col::blue).withAlpha (0.18f * flash));
        g.fillRoundedRectangle (r, 7.0f);
    }
    g.setColour (over ? col::acc : col::edge);
    g.drawRoundedRectangle (r, 7.0f, over ? 1.4f : 1.0f);
    // the waves on the left, DRAG OUT on the right
    const auto area = r.reduced (8.0f, 4.0f).withTrimmedRight (74.0f);
    const float mid = area.getCentreY();
    const float bw = area.getWidth() / (float) wet.size();
    for (size_t i = 0; i < wet.size(); ++i)
    {
        const float x = area.getX() + (float) i * bw;
        const float d = std::sqrt (dry[i]) * area.getHeight() * 0.5f;
        const float w = std::sqrt (wet[i]) * area.getHeight() * 0.5f;
        g.setColour (col::muted.withAlpha (0.35f));
        g.fillRect (x, mid - d, std::max (1.0f, bw - 1.0f), d * 2.0f);
        g.setColour (col::acc.withAlpha (0.9f));
        g.fillRect (x + bw * 0.25f, mid - w, std::max (1.0f, bw * 0.5f), w * 2.0f);
    }
    const auto c = over ? col::acc : col::label;
    const float x0 = r.getRight() - 70.0f, y = r.getCentreY();
    juce::Path arrow;
    arrow.startNewSubPath (x0 + 3.0f, y + 4.0f);
    arrow.lineTo (x0 + 3.0f, y - 4.0f);
    arrow.startNewSubPath (x0, y - 1.0f);
    arrow.lineTo (x0 + 3.0f, y - 4.0f);
    arrow.lineTo (x0 + 6.0f, y - 1.0f);
    g.setColour (c);
    g.strokePath (arrow, juce::PathStrokeType (1.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    text (g, x0 + 11.0f, y - 5.0f, "DRAG OUT", c, 7.0f, W::bold, -1, 1.4f);
}
} // namespace glis::ui
