#include "Panels.h"
#include "../dsp/Bounce.h"
#include "../dsp/Modes.h"
#include "../PluginProcessor.h"

namespace glis::ui
{
void numberBadge (juce::Graphics& g, juce::Rectangle<float> r, int n, bool blue, bool on)
{
    if (on) { g.setGradientFill (blue ? col::blueGrad (r) : col::orange (r)); g.fillRoundedRectangle (r, 3.5f); }
    else { g.setColour (col::track); g.fillRoundedRectangle (r, 3.5f); }
    text (g, r.getCentreX(), r.getY() + r.getHeight() * 0.5f - 5.5f, juce::String (n), on ? col::onInk : col::muted, 9.0f, W::extraBold, 0);
}

namespace
{
const juce::String dot (juce::CharPointer_UTF8 ("  \xc2\xb7  "));
void bigKnob (Knob& k) { k.titleSize = 8.5f; k.valueSize = 10.0f; k.titleH = 15; k.valueH = 16; }
}

// ============================================================================ ModesPanel
void modeTag (juce::Graphics& g, float right, float y, int m)
{
    if (m <= 0) return;
    const juce::String t = juce::String (modeInfo (m).name) + " IS SHAPING THIS";
    const auto f = LnF::inter (W::bold, 6.5f, 0.8f);
    const float tw = juce::GlyphArrangement::getStringWidth (f, t) + 12.0f;
    const juce::Rectangle<float> r (right - tw, y, tw, 13.0f);
    g.setColour (col::blue.withAlpha (0.18f));
    g.fillRoundedRectangle (r, 6.5f);
    g.setColour (col::blue.withAlpha (0.8f));
    g.drawRoundedRectangle (r.reduced (0.5f), 6.5f, 1.0f);
    text (g, r.getCentreX(), r.getY() + 2.5f, t, col::blueHi, 6.5f, W::bold, 0, 0.8f);
}

ModesPanel::ModesPanel (GlisAudioProcessor& p)
    : proc (p), mode (p.apvts, "mode", { "OFF", "PURE", "DUSTY", "WARBLE", "HAZE", "SHRED", "JET", "GHOST" })
{
    mode.setFontSize (8.5f);
    mode.gap = 4;
    for (auto* b : mode.buttons) b->getProperties().set ("radius", 9.0);
    for (int m = 0; m < kNumModes; ++m)
        mode.buttons[m]->setTooltip (juce::String (modeInfo (m).name) + ": " + modeInfo (m).line + ".");
    addAndMakeVisible (mode);
    for (int k = 1; k <= 4; ++k)
    {
        auto* kn = macros.add (new Knob (p.apvts, "macro_" + std::to_string (k), "MACRO " + juce::String (k)));
        kn->setBlue();
        kn->titleSize = 8.0f; kn->valueSize = 9.0f; kn->titleH = 14; kn->valueH = 14;
        addAndMakeVisible (kn);
    }
    update();
}

void ModesPanel::resized()
{
    mode.setBounds (14, 48, 520, 22);
    for (int k = 0; k < 4; ++k) macros[k]->setBounds (590 + k * 92, 8, 84, 84);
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
    panelTitle (g, 14.0f, 12.0f, "MODES", {}, -1);
    text (g, 90.0f, 13.5f, "one click sets up a sound, the four macros play it (the middle is the mode's own sound)", col::label, 8.5f, W::regular);
    const auto& info = modeInfo (shownMode);
    juce::String line = juce::String (info.name) + ":  " + info.line;
    if (shownMode > 0) line << "   " << juce::String (juce::CharPointer_UTF8 ("\xc2\xb7")) << "   lays over GRAINS and COLOUR, your lane and chops stay yours";
    text (g, 14.0f, 78.0f, line, shownMode > 0 ? col::ink : col::muted, 8.0f, W::regular);
    g.setColour (col::edge);
    g.drawVerticalLine (566, 14.0f, (float) getHeight() - 14.0f);
}

// ============================================================================ GrainsPanel
GrainsPanel::GrainsPanel (GlisAudioProcessor& p)
    : proc (p), size (p.apvts, "size", "SIZE"), smooth (p.apvts, "smooth", "SMOOTH"), scatter (p.apvts, "scatter", "SCATTER"),
      pitch (p.apvts, "pitch", "PITCH"), regrab (p.apvts, "regrab", "REGRAB"), width (p.apvts, "width", "WIDTH"),
      keepKey (p.apvts, "keep_key", { "TAPE", "KEEP KEY" }),
      lock ([&p] { return p.isLocked (2); }, [&p] (bool b) { p.setLocked (2, b); })
{
    for (auto* k : { &size, &smooth, &scatter, &pitch, &regrab, &width }) { bigKnob (*k); addAndMakeVisible (k); }
    keepKey.setFontSize (8.0f);
    keepKey.gap = 4;
    for (auto* b : keepKey.buttons) b->getProperties().set ("radius", 9.0);
    lock.setTooltip ("LOCK: RANDOMISE leaves GRAINS alone while it's locked.");
    addAndMakeVisible (keepKey);
    addAndMakeVisible (lock);
}

void GrainsPanel::resized()
{
    const int xs[] = { 8, 112, 216 };
    Knob* top[] = { &size, &smooth, &scatter };
    Knob* bottom[] = { &pitch, &regrab, &width };
    for (int i = 0; i < 3; ++i)
    {
        top[i]->setBounds (xs[i], 44, 92, 80);
        bottom[i]->setBounds (xs[i], 128, 92, 80);
    }
    keepKey.setBounds (148, 216, 122, 18);
    lock.setBounds (290, 218, 12, 14);
}

void GrainsPanel::update()
{
    const int m = (int) std::lround (proc.getPlain ("mode"));
    if (m != shownMode) { shownMode = m; repaint(); }
}

void GrainsPanel::paint (juce::Graphics& g)
{
    drawPanel (g, getLocalBounds().toFloat(), true, false);
    panelTitle (g, 14.0f, 14.0f, "GRAINS", "how the audio is cut up and glued back", 1);
    modeTag (g, 302.0f, 12.0f, shownMode);
    smallLabel (g, 14.0f, 221.0f, "SPEED BENDS PITCH");
}

// ============================================================================ MovePad
MovePad::MovePad (GlisAudioProcessor& p, int m) : Learnable (*this, moveId (m)), proc (p), move (m)
{
    setTooltip (def (moveId (m)).tip);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void MovePad::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu())
    {
        if (Learnable::host() != nullptr) Learnable::host()->learnMenu (moveId (move), *this);
        return;
    }
    down = true;
    proc.padPress (move, true);
    repaint();
}

void MovePad::mouseUp (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu() || ! down) return;
    down = false;
    proc.padPress (move, false);
    repaint();
}

void MovePad::update (int k)
{
    auto& e = proc.getEngine();
    const bool on = ((e.movesActive.load() >> move) & 1) != 0;
    const bool wait = ((e.movesWaiting.load() >> move) & 1) != 0;
    const bool h = proc.getPlain (moveId (move)) > 0.5f;
    pulse = wait ? std::fmod (pulse + 0.18f, juce::MathConstants<float>::twoPi) : 0.0f;
    if (on != lit || wait != waiting || h != held || k != key || wait)
    {
        lit = on; waiting = wait; held = h; key = k;
        repaint();
    }
}

void MovePad::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (1.0f);
    const bool hot = lit || down;
    const auto mc = moveColour (move);
    if (hot)
    {
        for (int i = 3; i > 0; --i)
        {
            g.setColour (mc.withAlpha (0.08f));
            g.fillRoundedRectangle (r.expanded ((float) i * 1.2f), 8.0f + (float) i);
        }
        g.setGradientFill (juce::ColourGradient (mc.brighter (0.25f), r.getX(), r.getY(), mc.darker (0.35f), r.getX(), r.getBottom(), false));
        g.fillRoundedRectangle (r, 8.0f);
    }
    else
    {
        g.setColour (col::panel2.interpolatedWith (mc, waiting ? 0.12f + 0.1f * std::sin (pulse) : (held ? 0.14f : 0.0f)));
        g.fillRoundedRectangle (r, 8.0f);
        g.setColour (waiting || held ? mc.withAlpha (0.85f) : (isMouseOver() ? mc.withAlpha (0.55f) : col::edge.interpolatedWith (mc, 0.25f)));
        g.drawRoundedRectangle (r, 8.0f, 1.0f);
        // colour strip: matches this move's colour on the time lane
        g.setColour (mc.withAlpha (0.9f));
        g.fillRoundedRectangle (r.getCentreX() - 10.0f, r.getBottom() - 6.0f, 20.0f, 2.5f, 1.25f);
    }
    text (g, r.getCentreX(), r.getCentreY() - 13.0f, moveName (move), hot ? col::onInk : col::ink, 9.5f, W::extraBold, 0, 1.2f);
    text (g, r.getCentreX(), r.getCentreY() + 4.0f, waiting ? juce::String ("WAITING") : juce::String (noteName (key + move)),
          hot ? col::onInk.withAlpha (0.75f) : col::muted, 7.5f, W::bold, 0, 0.8f);
}

// ============================================================================ MovesPanel
MovesPanel::MovesPanel (GlisAudioProcessor& p)
    : proc (p), quantise (p.apvts, "quantise", { "OFF", "1/16", "1/8", "1/4" }), latch (p.apvts, "latch", "ON")
{
    for (int m = 0; m < kNumMoves; ++m) addAndMakeVisible (pads.add (new MovePad (p, m)));
    quantise.setBlue();
    quantise.setFontSize (8.0f);
    quantise.gap = 4;
    makeBlue (latch);
    latch.getProperties().set ("fontSize", 8.0f);
    addAndMakeVisible (quantise);
    addAndMakeVisible (latch);
}

void MovesPanel::resized()
{
    for (int m = 0; m < kNumMoves; ++m)
        pads[m]->setBounds (14 + (m % 3) * 98, 44 + (m / 3) * 66, 92, 60);
    quantise.setBounds (78, 188, 152, 17);
    latch.setBounds (78, 213, 40, 17);
}

void MovesPanel::update()
{
    const int k = (int) std::lround (proc.getPlain ("move_key"));
    for (auto* p : pads) p->update (k);
    // the pads answer the same six keys in every octave: C to F by default
    juce::String keys = juce::String (noteName (k)) + " to " + juce::String (noteName (k + kNumMoves - 1));
    keys = keys.removeCharacters ("-0123456789");
    const bool l = proc.isLearningKey();
    if (keys != shownKeys || l != keyLearn) { shownKeys = keys; keyLearn = l; repaint (0, 26, getWidth(), 16); }

    // MIDI in light: flashes on every note GLIS hears and shows the last one
    const int hits = proc.getNoteHits();
    if (hits != hitsSeen)
    {
        hitsSeen = hits;
        midiGlow = 1.0f;
        const int n = proc.getLastNote();
        lastNoteText = n >= 0 ? juce::String (noteName (n)) : juce::String();
        repaint (getWidth() - 110, 8, 106, 20);
    }
    else if (midiGlow > 0.0f)
    {
        midiGlow = std::max (0.0f, midiGlow - 0.06f);
        repaint (getWidth() - 110, 8, 106, 20);
    }
}

void MovesPanel::paint (juce::Graphics& g)
{
    drawPanel (g, getLocalBounds().toFloat(), true, true);
    panelTitle (g, 14.0f, 14.0f, "MOVES", keyLearn ? "play the key you want for SPINBACK..." : "hold a pad or play " + shownKeys + " in any octave, it lands in time", -1);
    {
        // MIDI in light
        const float x = (float) getWidth() - 16.0f;
        g.setColour (col::track);
        g.fillEllipse (x - 7.0f, 15.0f, 7.0f, 7.0f);
        if (midiGlow > 0.0f || hitsSeen > 0)
        {
            g.setColour (col::blueHi.withAlpha (std::max (midiGlow, hitsSeen > 0 ? 0.25f : 0.0f)));
            g.fillEllipse (x - 7.0f, 15.0f, 7.0f, 7.0f);
        }
        const juce::String t = hitsSeen > 0 ? "MIDI IN  " + lastNoteText : juce::String ("NO MIDI YET");
        text (g, x - 12.0f, 14.0f, t, hitsSeen > 0 ? col::label : col::faint, 6.5f, W::bold, 1, 1.0f);
    }
    smallLabel (g, 14.0f, 192.0f, "QUANTISE");
    smallLabel (g, 14.0f, 217.0f, "LATCH");
    text (g, 126.0f, 216.0f, "tap once to hold, tap again to let go", col::muted, 8.0f, W::regular);
}

// ============================================================================ Switch
Switch::Switch (APVTS& s, const std::string& paramId) : juce::Button (paramId), Learnable (*this, paramId), id (paramId)
{
    setClickingTogglesState (true);
    attach = std::make_unique<APVTS::ButtonAttachment> (s, paramId, *this);
    setTooltip (def (paramId).tip);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void Switch::paintButton (juce::Graphics& g, bool over, bool)
{
    const auto r = getLocalBounds().toFloat().reduced (1.0f);
    const bool on = getToggleState();
    if (on) { g.setGradientFill (col::orange (r)); g.fillRoundedRectangle (r, r.getHeight() * 0.5f); }
    else
    {
        g.setColour (col::track);
        g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
        g.setColour (over ? col::edge.brighter (0.5f) : col::edge);
        g.drawRoundedRectangle (r, r.getHeight() * 0.5f, 1.0f);
    }
    const float d = r.getHeight() - 4.0f;
    const float x = on ? r.getRight() - d - 2.0f : r.getX() + 2.0f;
    g.setColour (juce::Colours::white.withAlpha (on ? 1.0f : 0.85f));
    g.fillEllipse (x, r.getY() + 2.0f, d, d);
}

// ============================================================================ ColourPanel
ColourPanel::Row::Row (GlisAudioProcessor& p, const std::string& on, const std::string& amt, juce::String t, juce::String s)
    : sw (p.apvts, on), knob (p.apvts, amt), title (std::move (t)), sub (std::move (s))
{
    knob.showTitle = false;
    knob.showValue = false;
}

ColourPanel::ColourPanel (GlisAudioProcessor& p)
    : proc (p), lock ([&p] { return p.isLocked (3); }, [&p] (bool b) { p.setLocked (3, b); })
{
    rows[0] = std::make_unique<Row> (p, "tape_on", "tape_amt", "TAPE", "wow, flutter, warmth");
    rows[1] = std::make_unique<Row> (p, "crush_on", "crush_amt", "CRUSH", "bits and sample rate");
    rows[2] = std::make_unique<Row> (p, "filter_on", "filter_amt", "FILTER", "sweeps with the speed");
    rows[3] = std::make_unique<Row> (p, "echo_on", "echo_amt", "ECHO", "synced repeats");
    for (auto& r : rows) { addAndMakeVisible (r->sw); addAndMakeVisible (r->knob); }
    lock.setTooltip ("LOCK: RANDOMISE leaves COLOUR alone while it's locked.");
    addAndMakeVisible (lock);
}

void ColourPanel::resized()
{
    for (int i = 0; i < 4; ++i)
    {
        const int y = 44 + i * 46;
        rows[(size_t) i]->sw.setBounds (24, y + 11, 32, 18);
        rows[(size_t) i]->knob.setBounds (258, y + 3, 36, 34);
    }
    lock.setBounds (288, 14, 12, 14);
}

void ColourPanel::update()
{
    bool changed = false;
    for (int i = 0; i < 4; ++i)
    {
        const bool on = rows[(size_t) i]->sw.getToggleState();
        if (on != shownOn[(size_t) i]) { shownOn[(size_t) i] = on; changed = true; }
        rows[(size_t) i]->knob.repaint();
    }
    const int m = (int) std::lround (proc.getPlain ("mode"));
    if (m != shownMode) { shownMode = m; changed = true; }
    if (changed) repaint();
}

void ColourPanel::paint (juce::Graphics& g)
{
    drawPanel (g, getLocalBounds().toFloat(), true, false);
    panelTitle (g, 14.0f, 14.0f, "COLOUR", "flavour on the warped sound only", 1);
    modeTag (g, 280.0f, 12.0f, shownMode);
    for (int i = 0; i < 4; ++i)
    {
        const auto& row = *rows[(size_t) i];
        const bool on = shownOn[(size_t) i];
        const juce::Rectangle<float> box (14.0f, 44.0f + (float) i * 46.0f, 288.0f, 40.0f);
        g.setColour (on ? col::lo.withAlpha (0.10f) : col::panel2.withAlpha (0.6f));
        g.fillRoundedRectangle (box, 7.0f);
        g.setColour (on ? col::acc.withAlpha (0.75f) : col::edge);
        g.drawRoundedRectangle (box.reduced (0.5f), 7.0f, 1.0f);
        text (g, 68.0f, box.getY() + 7.0f, row.title, on ? col::ink : col::label, 9.5f, W::bold, -1, 0.8f);
        text (g, 68.0f, box.getY() + 22.0f, row.sub, col::muted, 7.5f, W::regular);
        auto* param = proc.apvts.getParameter (row.knob.id);
        text (g, 250.0f, box.getY() + 14.5f, param->getCurrentValueAsText(), on ? col::label : col::faint, 8.0f, W::medium, 1);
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
    const auto r = getLocalBounds().toFloat();
    const bool over = isMouseOver (true) || dragging;
    g.setColour (col::bg.withAlpha (0.6f));
    g.fillRoundedRectangle (r, 6.0f);
    if (flash > 0.0f)
    {
        g.setColour ((flashGood ? col::acc : col::blue).withAlpha (0.18f * flash));
        g.fillRoundedRectangle (r, 6.0f);
    }
    g.setColour (over ? col::acc : col::edge);
    g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, over ? 1.4f : 1.0f);
    const auto area = r.reduced (6.0f, 6.0f).withTrimmedBottom (12.0f);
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
    // DRAG OUT, with a small arrow out of the box
    {
        const auto f = LnF::inter (W::bold, 6.5f, 1.6f);
        const juce::String cap ("DRAG  OUT");
        const float tw = juce::GlyphArrangement::getStringWidth (f, cap);
        const float x0 = r.getCentreX() - (tw + 10.0f) * 0.5f, y = r.getBottom() - 9.5f;
        const auto c = over ? col::acc : col::label;
        juce::Path arrow;
        arrow.startNewSubPath (x0 + 3.0f, y + 3.0f);
        arrow.lineTo (x0 + 3.0f, y - 3.0f);
        arrow.startNewSubPath (x0 + 0.5f, y - 0.5f);
        arrow.lineTo (x0 + 3.0f, y - 3.0f);
        arrow.lineTo (x0 + 5.5f, y - 0.5f);
        g.setColour (c);
        g.strokePath (arrow, juce::PathStrokeType (1.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        text (g, x0 + 10.0f, r.getBottom() - 13.0f, cap, c, 6.5f, W::bold, -1, 1.6f);
    }
}

// ============================================================================ MasterPanel
MasterPanel::MasterPanel (GlisAudioProcessor& p)
    : proc (p), lowKeep (p.apvts, "low_keep", "LOW KEEP"), duck (p.apvts, "duck", "DUCK"), tone (p.apvts, "tone", "TONE"),
      mix (p.apvts, "mix", "MIX"), view (p)
{
    for (auto* k : { &lowKeep, &duck, &tone }) { bigKnob (*k); addAndMakeVisible (k); }
    mix.titleSize = 9.5f; mix.valueSize = 11.5f; mix.titleH = 17; mix.valueH = 19;
    addAndMakeVisible (mix);
    addAndMakeVisible (view);
}

void MasterPanel::resized()
{
    lowKeep.setBounds (14, 34, 92, 78);
    duck.setBounds (118, 34, 92, 78);
    tone.setBounds (222, 34, 92, 78);
    view.setBounds (328, 42, 104, 70);
    mix.setBounds (446, 20, 86, 104);
}

void MasterPanel::paint (juce::Graphics& g)
{
    drawPanel (g, getLocalBounds().toFloat(), true, false);
    panelTitle (g, 14.0f, 14.0f, "MASTER");
    text (g, 100.0f, 15.5f, "the low end stays solid while the rest bends", col::muted, 8.5f, W::regular);
    text (g, 60.0f, 115.0f, "bass below stays dry", col::faint, 7.0f, W::regular, 0);
    text (g, 164.0f, 115.0f, "dry ducks under moves", col::faint, 7.0f, W::regular, 0);
    text (g, 268.0f, 115.0f, "dark  /  bright", col::faint, 7.0f, W::regular, 0);
}

// ============================================================================ ControllerPanel
ControllerPanel::ControllerPanel (GlisAudioProcessor& p) : proc (p)
{
    const auto& defs = paramDefs();
    for (int i = 0; i < kNumControllerParams; ++i)
    {
        auto* k = knobs.add (new Knob (p.apvts, defs[(size_t) i].id));
        k->showTitle = false; k->showValue = false;
        addAndMakeVisible (k);
    }
    learn.getProperties().set ("outline", true);
    learn.getProperties().set ("radius", 11.0);
    learn.getProperties().set ("fontSize", 9.0f);
    learn.setClickingTogglesState (true);
    learn.setTooltip ("MIDI LEARN: press, click a control, then turn a knob on your keyboard. Press again when you're done.");
    learn.onClick = [this] { proc.setLearning (learn.getToggleState()); };
    addAndMakeVisible (learn);
}

void ControllerPanel::resized()
{
    learn.setBounds (300, 10, 100, 22);
    for (int i = 0; i < knobs.size(); ++i) knobs[i]->setBounds (8 + i * 50, 58, 48, 40);
}

void ControllerPanel::update()
{
    if (learn.getToggleState() != proc.isLearning()) learn.setToggleState (proc.isLearning(), juce::dontSendNotification);
    const int k = (int) std::lround (proc.getPlain ("move_key"));
    const juce::String f = "MOVES on " + juce::String (noteName (k)).removeCharacters ("-0123456789") + " to "
                         + juce::String (noteName (k + kNumMoves - 1)).removeCharacters ("-0123456789") + ", any octave";
    if (f != footer) { footer = f; repaint(); }
}

void ControllerPanel::paint (juce::Graphics& g)
{
    drawPanel (g, getLocalBounds().toFloat());
    panelTitle (g, 14.0f, 14.0f, "CONTROLLER", "8 key controls land on any keyboard's knobs");
    const auto& defs = paramDefs();
    for (int i = 0; i < knobs.size(); ++i)
    {
        const float cx = 32.0f + (float) i * 50.0f;
        numberBadge (g, { cx - 7.0f, 42.0f, 14.0f, 13.0f }, i + 1, false);
        text (g, cx, 100.0f, juce::String (defs[(size_t) i].name).toUpperCase(), col::label, 7.0f, W::bold, 0, 1.2f);
    }
    text (g, 14.0f, 115.0f, footer + dot + "right-click any control to learn it", col::muted, 8.0f, W::regular);
}
} // namespace glis::ui
