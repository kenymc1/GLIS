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

void numberBadge (juce::Graphics& g, juce::Rectangle<float> r, int n, juce::Colour c)
{
    g.setColour (c);
    g.fillRoundedRectangle (r, 3.5f);
    text (g, r.getCentreX(), r.getY() + r.getHeight() * 0.5f - 5.5f, juce::String (n), col::onInk, 9.0f, W::extraBold, 0);
}

namespace
{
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
        kn->titleSize = 7.5f; kn->valueSize = 9.0f; kn->titleH = 13; kn->valueH = 14; kn->showValue = false;
        addAndMakeVisible (kn);
    }
    update();
}

void ModesPanel::resized()
{
    mode.setBounds (14, 31, 520, 22);
    for (int k = 0; k < 4; ++k) macros[k]->setBounds (706 + k * 66, 4, 62, getHeight() - 8);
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
    text (g, 90.0f, 13.5f, "one click sets up a sound, the four macros play it on top (the middle is the mode's own sound)", col::label, 8.5f, W::regular);
    const auto& info = modeInfo (shownMode);
    g.setColour (shownMode > 0 ? col::label : col::muted);
    g.setFont (LnF::inter (W::regular, 8.0f));
    g.drawFittedText (juce::String (info.name) + ": " + info.line, 546, 28, 150, 28, juce::Justification::centredLeft, 2, 0.9f);
}

// ============================================================================ GrainsPanel
GrainsPanel::GrainsPanel (GlisAudioProcessor& p)
    : proc (p), size (p.apvts, "size", "SIZE"), smooth (p.apvts, "smooth", "SMOOTH"), scatter (p.apvts, "scatter", "SCATTER"),
      pitch (p.apvts, "pitch", "PITCH"), regrab (p.apvts, "regrab", "REGRAB"), width (p.apvts, "width", "WIDTH"),
      keepKey (p.apvts, "keep_key", { "TAPE", "KEEP KEY" }),
      lock ([&p] { return p.isLocked (2); }, [&p] (bool b) { p.setLocked (2, b); })
{
    for (auto* k : { &size, &smooth, &scatter, &pitch, &regrab, &width })
    {
        k->titleSize = 7.5f; k->valueSize = 9.0f; k->titleH = 13; k->valueH = 14;
        addAndMakeVisible (k);
    }
    keepKey.setFontSize (8.0f);
    keepKey.gap = 4;
    for (auto* b : keepKey.buttons) b->getProperties().set ("radius", 9.0);
    lock.setTooltip ("LOCK: RANDOMISE leaves GRAINS alone while it's locked.");
    addAndMakeVisible (keepKey);
    addAndMakeVisible (lock);
}

void GrainsPanel::resized()
{
    const int cw = (getWidth() - 16) / 3;
    Knob* top[] = { &size, &smooth, &scatter };
    Knob* bottom[] = { &pitch, &regrab, &width };
    for (int i = 0; i < 3; ++i)
    {
        top[i]->setBounds (8 + i * cw, 30, cw, 70);
        bottom[i]->setBounds (8 + i * cw, 98, cw, 70);
    }
    keepKey.setBounds (getWidth() - 150, getHeight() - 21, 122, 16);
    lock.setBounds (getWidth() - 22, getHeight() - 20, 12, 14);
}

void GrainsPanel::update()
{
    const int m = (int) std::lround (proc.getPlain ("mode"));
    if (m != shownMode) { shownMode = m; repaint(); }
}

void GrainsPanel::paint (juce::Graphics& g)
{
    drawPanel (g, getLocalBounds().toFloat(), true, false);
    panelTitle (g, 14.0f, 12.0f, "GRAINS", {}, 1);
    text (g, 96.0f, 13.5f, "how the audio is cut up", col::muted, 8.0f, W::regular);
    modeTag (g, (float) getWidth() - 12.0f, 10.0f, shownMode);
    smallLabel (g, 14.0f, (float) getHeight() - 17.0f, "SPEED BENDS PITCH");
}

// ============================================================================ PerformPad
void PerformPad::Dots::paintButton (juce::Graphics& g, bool over, bool)
{
    const auto r = getLocalBounds().toFloat().reduced (1.0f);
    if (isDice)
    {
        g.setColour (over ? colour.withAlpha (0.3f) : colour.withAlpha (0.12f));
        g.fillRoundedRectangle (r, 3.0f);
        g.setColour (colour);
        g.drawRoundedRectangle (r, 3.0f, 1.0f);
        const float d = r.getWidth() * 0.16f;
        for (auto [fx, fy] : { std::pair { 0.28f, 0.28f }, { 0.72f, 0.28f }, { 0.5f, 0.5f }, { 0.28f, 0.72f }, { 0.72f, 0.72f } })
            g.fillEllipse (r.getX() + r.getWidth() * fx - d * 0.5f, r.getY() + r.getHeight() * fy - d * 0.5f, d, d);
        return;
    }
    g.setColour (over ? colour.withAlpha (0.3f) : juce::Colours::transparentBlack);
    g.fillEllipse (r);
    g.setColour (colour);
    g.drawEllipse (r, 1.2f);
    const float d = 2.2f;
    for (int i = -1; i <= 1; ++i)
        g.fillEllipse (r.getCentreX() + (float) i * 3.6f - d * 0.5f, r.getCentreY() - d * 0.5f, d, d);
}

PerformPad::PerformPad (GlisAudioProcessor& p, int m)
    : Learnable (*this, moveId (m)), proc (p), move (m), hold (p.apvts, holdId (m)),
      dots (moveColour (m), false), dice (moveColour (m), true)
{
    setTooltip (def (moveId (m)).tip);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
    hold.fontSize = 8.5f;
    hold.big = true;
    hold.setTooltip (def (holdId (m)).tip);
    addAndMakeVisible (hold);
    dots.setTooltip (m == 5 ? "GLITCH's own settings: mode, chaos, range, rate, accel, spread and the frequency jump."
                            : "This pad's menu: its row in PADS, MIDI learn and the pad key.");
    dots.onClick = [this] { if (move == 5 && onSettings) onSettings(); else menu(); };
    addAndMakeVisible (dots);
    if (m == 5)
    {
        dice.setTooltip ("NEW GLITCH: rolls a new pattern of jumps. With LOCK on, every glitch then plays this one.");
        dice.onClick = [this] { proc.rollGlitch(); repaint(); };
        addAndMakeVisible (dice);
    }
}

void PerformPad::menu()
{
    juce::PopupMenu m;
    m.addSectionHeader (moveName (move));
    m.addItem (1, "Show its row in PADS (FULL)");
    m.addItem (2, "MIDI learn: turn a knob or press a button to play this pad");
    m.addItem (3, "Learn the pad key: play the key you want for SPINBACK");
    if (move == 5) m.addItem (4, "GLITCH settings...");
    juce::Component::SafePointer<PerformPad> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&dots), [safe] (int r)
    {
        if (safe == nullptr) return;
        if (r == 1 && safe->onShowRow) safe->onShowRow();
        if (r == 2) safe->proc.learnFor (moveId (safe->move));
        if (r == 3) safe->proc.learnPadKey (true);
        if (r == 4 && safe->onSettings) safe->onSettings();
    });
}

void PerformPad::resized()
{
    const int w = getWidth(), h = getHeight();
    dots.setBounds (w - 22, 6, 16, 16);
    dice.setBounds (move == 5 ? (simple ? 10 : w - 42) : 0, move == 5 ? (simple ? h - 52 : 6) : 0, 16, 16);
    hold.setBounds (w - 62, h - 26, 54, 19);
}

void PerformPad::mouseDown (const juce::MouseEvent& e)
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

void PerformPad::mouseUp (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu() || ! down) return;
    down = false;
    proc.padPress (move, false);
    repaint();
}

void PerformPad::update (int k, bool s)
{
    auto& e = proc.getEngine();
    const bool on = ((e.movesActive.load() >> move) & 1) != 0;
    const bool wait = ((e.movesWaiting.load() >> move) & 1) != 0;
    const bool h = proc.getPlain (moveId (move)) > 0.5f;
    pulse = wait ? std::fmod (pulse + 0.18f, juce::MathConstants<float>::twoPi) : 0.0f;
    if (s != simple) { simple = s; resized(); repaint(); }
    if (on != lit || wait != waiting || h != held || k != key || wait)
    {
        lit = on; waiting = wait; held = h; key = k;
        repaint();
    }
}

void PerformPad::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (1.0f);
    const bool hot = lit || down;
    const auto mc = moveColour (move);
    g.setColour (col::panel2.interpolatedWith (mc, hot ? 0.32f : (waiting ? 0.12f + 0.1f * std::sin (pulse) : (held ? 0.18f : 0.09f))));
    g.fillRoundedRectangle (r, 8.0f);
    g.setColour (hot ? mc : (waiting || held ? mc.withAlpha (0.85f) : (isMouseOver() ? mc.withAlpha (0.65f) : mc.withAlpha (0.4f))));
    g.drawRoundedRectangle (r, 8.0f, hot ? 2.0f : 1.0f);
    const float x = 10.0f;
    text (g, x, 9.0f, moveName (move), col::ink, simple ? 13.0f : 12.0f, W::extraBold, -1, 0.8f);
    const juce::String sub = hot ? "playing" : (waiting ? "waiting for the beat" : (held ? "latched" : "hold to play"));
    text (g, x, simple ? 28.0f : 26.0f, sub, hot || held ? mc : col::muted, 8.0f, W::regular);
    text (g, r.getRight() - 10.0f, simple ? 32.0f : 28.0f, juce::String (noteName (key + move)).removeCharacters ("-0123456789"),
          col::faint, 7.5f, W::regular, 1);
    g.setColour (mc);
    g.fillRoundedRectangle (x, simple ? 42.0f : 39.0f, 22.0f, 2.0f, 1.0f);
    if (move == 5 && simple) text (g, 30.0f, r.getBottom() - 47.5f, "new glitch", col::label, 8.0f, W::regular);
    smallLabel (g, x, r.getBottom() - 19.0f, "HOLD", -1, col::label);
}

// ============================================================================ GlitchCard
GlitchCard::GlitchCard (GlisAudioProcessor& p)
    : proc (p), mode (p.apvts, "gl_mode", { "CLASSIC", "JUMP", "SWEEP UP", "SWEEP DOWN" }), lock (p.apvts, "gl_lock", "LOCK"),
      chaos (p.apvts, "gl_chaos", "CHAOS"), range (p.apvts, "gl_range", "RANGE"), rate (p.apvts, "gl_rate", "RATE"),
      accel (p.apvts, "gl_accel", "ACCEL"), spread (p.apvts, "gl_spread", "SPREAD")
{
    setSize (440, 208);
    mode.setFontSize (8.5f);
    for (auto* b : mode.buttons) b->getProperties().set ("radius", 9.0);
    for (int i = 0; i < 4; ++i) mode.buttons[i]->setTooltip (def ("gl_mode").tip);
    addAndMakeVisible (mode);
    styleChip (dice, 8.5f);
    dice.setTooltip ("NEW: rolls a new seed, a new pattern of jumps.");
    dice.onClick = [this] { proc.rollGlitch(); repaint(); };
    addAndMakeVisible (dice);
    lock.getProperties().set ("fontSize", 8.0f);
    addAndMakeVisible (lock);
    for (auto* k : { &chaos, &range, &rate, &accel, &spread })
    {
        setArc (k->slider, col::fxGlch);
        k->titleSize = 7.5f; k->valueSize = 9.0f; k->titleH = 13; k->valueH = 14;
        addAndMakeVisible (k);
    }
    range.format = [] (float v) { return juce::String (juce::CharPointer_UTF8 ("\xc2\xb1")) + juce::String (v, 1) + " oct"; };
    setMouseCursor (juce::MouseCursor::NormalCursor);
    ticker.f = [this]
    {
        const int s = (int) std::lround (proc.getPlain ("gl_seed"));
        const float lo = proc.getPlain ("gl_lo"), hi = proc.getPlain ("gl_hi");
        if (s != seedShown || lo != loShown || hi != hiShown) { seedShown = s; loShown = lo; hiShown = hi; repaint(); }
    };
    ticker.startTimerHz (20);
}

GlitchCard::~GlitchCard() { ticker.stopTimer(); }

void GlitchCard::resized()
{
    mode.setBounds (56, 34, 250, 20);
    dice.setBounds (316, 34, 40, 20);
    lock.setBounds (392, 34, 40, 20);
    Knob* ks[] = { &chaos, &range, &rate, &accel, &spread };
    for (int i = 0; i < 5; ++i) ks[i]->setBounds (12 + i * 84, 62, 80, 82);
}

float GlitchCard::freqToX (float hz) const
{
    const auto b = barArea();
    return b.getX() + b.getWidth() * (float) (std::log (juce::jlimit (20.0f, 20000.0f, hz) / 20.0f) / std::log (1000.0f));
}

float GlitchCard::xToFreq (float x) const
{
    const auto b = barArea();
    const float t = juce::jlimit (0.0f, 1.0f, (x - b.getX()) / b.getWidth());
    return 20.0f * std::pow (1000.0f, t);
}

void GlitchCard::mouseDown (const juce::MouseEvent& e)
{
    const auto b = barArea().expanded (8.0f, 10.0f);
    if (! b.contains (e.position)) return;
    const float xl = freqToX (proc.getPlain ("gl_lo")), xh = freqToX (proc.getPlain ("gl_hi"));
    dragThumb = std::abs (e.position.x - xl) <= std::abs (e.position.x - xh) ? 0 : 1;
    proc.beginEdit();
    mouseDrag (e);
}

void GlitchCard::mouseDrag (const juce::MouseEvent& e)
{
    if (dragThumb < 0) return;
    float f = xToFreq (e.position.x);
    if (dragThumb == 0) proc.setParamPlain ("gl_lo", std::min (f, proc.getPlain ("gl_hi")));
    else proc.setParamPlain ("gl_hi", std::max (f, proc.getPlain ("gl_lo")));
    repaint();
}

void GlitchCard::mouseUp (const juce::MouseEvent&)
{
    if (dragThumb >= 0) proc.endEdit();
    dragThumb = -1;
}

void GlitchCard::paint (juce::Graphics& g)
{
    g.setColour (col::fxGlch);
    g.fillEllipse (12.0f, 13.0f, 6.0f, 6.0f);
    text (g, 24.0f, 9.0f, "GLITCH", col::ink, 11.0f, W::extraBold, -1, 1.8f);
    text (g, 100.0f, 11.0f, "its own settings, saved with your set", col::label, 8.0f, W::regular);
    smallLabel (g, 12.0f, 39.0f, "MODE");
    text (g, 362.0f, 39.0f, juce::String (seedShown), col::ink, 8.5f, W::bold);
    const auto b = barArea();
    smallLabel (g, 12.0f, b.getY() - 6.0f, "FREQ");
    smallLabel (g, 12.0f, b.getY() + 4.0f, "JUMP");
    g.setColour (col::track);
    g.fillRoundedRectangle (b, 4.0f);
    const float lo = proc.getPlain ("gl_lo"), hi = proc.getPlain ("gl_hi");
    const float xl = freqToX (lo), xh = freqToX (hi);
    g.setColour (col::fxGlch.withAlpha (0.55f));
    g.fillRoundedRectangle (xl, b.getY(), std::max (1.0f, xh - xl), b.getHeight(), 4.0f);
    for (float hz : { 100.0f, 1000.0f, 10000.0f })
        text (g, freqToX (hz), b.getY() - 12.0f, hz >= 1000.0f ? juce::String ((int) (hz / 1000.0f)) + "k" : juce::String ((int) hz), col::faint, 6.5f, W::regular, 0);
    auto fmt = [] (float hz) { return hz >= 1000.0f ? juce::String (hz / 1000.0f, hz < 10000.0f ? 1 : 0) + " kHz" : juce::String ((int) std::lround (hz)) + " Hz"; };
    for (auto [x, v] : { std::pair { xl, lo }, { xh, hi } })
    {
        g.setColour (col::fxGlch);
        g.fillEllipse (x - 6.0f, b.getCentreY() - 6.0f, 12.0f, 12.0f);
        g.setColour (juce::Colours::white);
        g.drawEllipse (x - 6.0f, b.getCentreY() - 6.0f, 12.0f, 12.0f, 1.5f);
        text (g, x, b.getBottom() + 6.0f, fmt (v), col::ink, 8.0f, W::medium, 0);
    }
    const bool open = lo <= 21.0f && hi >= 19900.0f;
    text (g, 12.0f, 192.0f, open ? "all the way open on both ends: no frequency jump" : "each slice jumps to a new spot between your low and high",
          col::muted, 7.5f, W::regular);
}

// ============================================================================ PerformPanel
PerformPanel::PerformPanel (GlisAudioProcessor& p)
    : proc (p), latch (p.apvts, "latch", "LATCH"), quant (p.apvts, "quantise")
{
    for (int m = 0; m < kNumMoves; ++m)
    {
        auto* pad = pads.add (new PerformPad (p, m));
        pad->onShowRow = [this, m] { if (onShowRow) onShowRow (m); };
        if (m == 5) pad->onSettings = [this] { openGlitchCard(); };
        addAndMakeVisible (pad);
    }
    latch.getProperties().set ("fontSize", 8.5f);
    latch.setTooltip (def ("latch").tip);
    quant.big = true;
    quant.setTooltip (def ("quantise").tip);
    styleChip (keys, 8.0f);
    keys.setTooltip ("The pads play from these keys, in every octave. Click, then play the key you want for SPINBACK.");
    keys.onClick = [this] { proc.learnPadKey (true); };
    addAndMakeVisible (latch);
    addAndMakeVisible (quant);
    addChildComponent (keys);
}

void PerformPanel::openGlitchCard()
{
    auto* parent = getParentComponent();
    if (parent == nullptr) return;
    auto* pad = pads[5];
    const auto area = pad->getBounds().translated (getX(), getY());
    auto& box = juce::CallOutBox::launchAsynchronously (std::make_unique<GlitchCard> (proc), area, parent);
    box.getProperties().set ("edge", (juce::int64) col::fxGlch.getARGB());
}

void PerformPanel::resized()
{
    const int top = simple ? 10 : 8, h = getHeight() - (simple ? 20 : 16);
    for (int m = 0; m < kNumMoves; ++m) pads[m]->setBounds (148 + m * 119, top, 111, h);
    latch.setBounds (868, simple ? 22 : 18, 98, 20);
    quant.setBounds (868, simple ? 62 : 60, 98, 20);
    keys.setBounds (868, 100, 98, 20);
    keys.setVisible (simple);
}

void PerformPanel::update()
{
    const int k = (int) std::lround (proc.getPlain ("move_key"));
    for (auto* p : pads) p->update (k, simple);
    juce::String ks = juce::String (noteName (k)).removeCharacters ("-0123456789") + " TO "
                    + juce::String (noteName (k + kNumMoves - 1)).removeCharacters ("-0123456789");
    const bool l = proc.isLearningKey();
    if (l) ks = "PLAY A KEY...";
    if (ks != shownKeys || l != keyLearn) { shownKeys = ks; keyLearn = l; keys.setButtonText (ks); repaint(); }

    const int hits = proc.getNoteHits();
    if (hits != hitsSeen)
    {
        hitsSeen = hits;
        midiGlow = 1.0f;
        const int n = proc.getLastNote();
        lastNoteText = n >= 0 ? juce::String (noteName (n)) : juce::String();
        repaint (0, getHeight() - 22, 144, 20);
    }
    else if (midiGlow > 0.0f)
    {
        midiGlow = std::max (0.0f, midiGlow - 0.06f);
        repaint (0, getHeight() - 22, 144, 20);
    }
}

void PerformPanel::paint (juce::Graphics& g)
{
    drawPanel (g, getLocalBounds().toFloat(), true, true);
    text (g, 14.0f, 12.0f, "PERFORM", col::ink, 10.5f, W::extraBold, -1, 2.4f);
    const juce::String help = simple ? "Hold a pad to play it over the pattern. Let go and it drops back on the beat. Every press records as automation."
                                     : "Hold a pad, it lands on the beat. Every press records.";
    g.setColour (col::label);
    g.setFont (LnF::inter (W::regular, 8.0f));
    g.drawFittedText (help, 14, 28, 124, simple ? 64 : 40, juce::Justification::topLeft, simple ? 5 : 3, 1.0f);
    // MIDI in light
    const float y = (float) getHeight() - 16.0f;
    g.setColour (col::track);
    g.fillEllipse (14.0f, y, 6.0f, 6.0f);
    if (midiGlow > 0.0f || hitsSeen > 0)
    {
        g.setColour (col::blueHi.withAlpha (std::max (midiGlow, hitsSeen > 0 ? 0.25f : 0.0f)));
        g.fillEllipse (14.0f, y, 6.0f, 6.0f);
    }
    text (g, 25.0f, y - 1.0f, hitsSeen > 0 ? "MIDI IN  " + lastNoteText : juce::String ("NO MIDI YET"), hitsSeen > 0 ? col::label : col::faint, 6.5f, W::bold, -1, 1.0f);
    smallLabel (g, 917.0f, simple ? 10.0f : 6.0f, "PADS", 0);
    smallLabel (g, 917.0f, simple ? 50.0f : 48.0f, "QUANT", 0);
    if (simple) smallLabel (g, 917.0f, 88.0f, "KEYS", 0);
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
        const int y = 32 + i * 37;
        rows[(size_t) i]->sw.setBounds (22, y + 8, 30, 17);
        rows[(size_t) i]->knob.setBounds (getWidth() - 46, y + 2, 30, 29);
    }
    lock.setBounds (getWidth() - 24, 12, 12, 14);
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
    panelTitle (g, 14.0f, 12.0f, "COLOUR", {}, 1);
    text (g, 100.0f, 13.5f, "on the warped sound only", col::muted, 8.0f, W::regular);
    modeTag (g, (float) getWidth() - 30.0f, 10.0f, shownMode);
    for (int i = 0; i < 4; ++i)
    {
        const auto& row = *rows[(size_t) i];
        const bool on = shownOn[(size_t) i];
        const juce::Rectangle<float> box (12.0f, 32.0f + (float) i * 37.0f, (float) getWidth() - 24.0f, 33.0f);
        g.setColour (on ? col::lo.withAlpha (0.10f) : col::panel2.withAlpha (0.6f));
        g.fillRoundedRectangle (box, 7.0f);
        g.setColour (on ? col::acc.withAlpha (0.75f) : col::edge);
        g.drawRoundedRectangle (box.reduced (0.5f), 7.0f, 1.0f);
        text (g, 62.0f, box.getY() + 5.0f, row.title, on ? col::ink : col::label, 9.0f, W::bold, -1, 0.8f);
        text (g, 62.0f, box.getY() + 18.0f, row.sub, col::muted, 7.5f, W::regular);
        auto* param = proc.apvts.getParameter (row.knob.id);
        text (g, box.getRight() - 40.0f, box.getY() + 11.0f, param->getCurrentValueAsText(), on ? col::label : col::faint, 8.0f, W::medium, 1);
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
    for (auto* k : { &lowKeep, &duck, &tone })
    {
        k->titleSize = 7.5f; k->valueSize = 9.0f; k->titleH = 13; k->valueH = 14;
        addAndMakeVisible (k);
    }
    mix.titleSize = 9.5f; mix.valueSize = 11.5f; mix.titleH = 17; mix.valueH = 19;
    addAndMakeVisible (mix);
    addAndMakeVisible (view);
}

void MasterPanel::resized()
{
    lowKeep.setBounds (10, 28, 74, 72);
    duck.setBounds (86, 28, 74, 72);
    tone.setBounds (162, 28, 74, 72);
    view.setBounds (14, 110, 222, 64);
    mix.setBounds (240, 40, 86, 112);
}

void MasterPanel::paint (juce::Graphics& g)
{
    drawPanel (g, getLocalBounds().toFloat(), true, false);
    panelTitle (g, 14.0f, 12.0f, "MASTER");
    text (g, 100.0f, 13.5f, "the low end stays solid while the rest bends", col::muted, 8.0f, W::regular);
}

// ============================================================================ FxPanel
juce::Colour FxPanel::colourFor (int i)
{
    switch (i) { case 4: return col::fxFast; case 5: return col::fxSlow; case 6: return col::fxStop; case 7: return col::fxRev; default: return col::acc; }
}

FxPanel::FxPanel (GlisAudioProcessor& p) : proc (p)
{
    const auto& defs = paramDefs();
    for (int i = 0; i < kNumControllerParams; ++i)
    {
        auto* k = knobs.add (new Knob (p.apvts, defs[(size_t) i].id));
        k->showTitle = false; k->showValue = false;
        setArc (k->slider, colourFor (i));
        // TAPE, FILTER, CRUSH and ECHO: turning one switches its effect on
        const juce::String id (defs[(size_t) i].id);
        if (id.endsWith ("_amt"))
        {
            const juce::String sw = id.upToFirstOccurrenceOf ("_", false, false) + "_on";
            k->slider.onDragStart = [this, sw] { if (proc.getPlain (sw.toStdString()) < 0.5f) proc.setParamPlain (sw, 1.0f); };
        }
        addAndMakeVisible (k);
    }
    learn.getProperties().set ("outline", true);
    learn.getProperties().set ("radius", 11.0);
    learn.getProperties().set ("fontSize", 9.0f);
    learn.setClickingTogglesState (true);
    learn.setTooltip ("MIDI LEARN: press, click a control, then turn a knob on your keyboard. Press again when you're done.");
    learn.onClick = [this] { proc.setLearning (learn.getToggleState()); };
    addAndMakeVisible (learn);
    for (int i = 0; i < kNumControllerParams; ++i) shown.add ({});
}

void FxPanel::resized()
{
    learn.setBounds (14, 64, 116, 22);
    for (int i = 0; i < knobs.size(); ++i) knobs[i]->setBounds (184 + i * 100, 22, 40, 40);
}

void FxPanel::update()
{
    if (learn.getToggleState() != proc.isLearning()) learn.setToggleState (proc.isLearning(), juce::dontSendNotification);
    bool changed = false;
    for (int i = 0; i < knobs.size(); ++i)
    {
        const auto t = proc.apvts.getParameter (knobs[i]->id)->getCurrentValueAsText();
        if (t != shown[i]) { shown.set (i, t); changed = true; }
    }
    if (changed) repaint (150, 60, getWidth() - 150, 30);
}

void FxPanel::paint (juce::Graphics& g)
{
    drawPanel (g, getLocalBounds().toFloat());
    text (g, 14.0f, 12.0f, "FX", col::ink, 10.5f, W::extraBold, -1, 2.4f);
    g.setColour (col::label);
    g.setFont (LnF::inter (W::regular, 8.0f));
    g.drawFittedText ("the 8 knobs on your keyboard land here", 14, 28, 120, 30, juce::Justification::topLeft, 2, 1.0f);
    const auto& defs = paramDefs();
    for (int i = 0; i < knobs.size(); ++i)
    {
        const float cx = 204.0f + (float) i * 100.0f;
        text (g, cx, 9.0f, juce::String (defs[(size_t) i].name).toUpperCase(), col::label, 7.5f, W::bold, 0, 1.6f);
        const auto f = LnF::inter (W::medium, 9.5f);
        const float tw = juce::GlyphArrangement::getStringWidth (f, shown[i]);
        const float x0 = cx - (tw + 18.0f) * 0.5f;
        numberBadge (g, { x0, 67.0f, 13.0f, 13.0f }, i + 1, colourFor (i));
        text (g, x0 + 18.0f, 67.5f, shown[i], col::ink, 9.5f, W::medium);
    }
}

// ============================================================================ BigKnobsPanel
namespace
{
struct BigInfo { const char* id; const char* title; const char* line; std::vector<const char*> drives; };
const BigInfo& bigInfo (int i)
{
    static const BigInfo b[] = {
        { "s_bend", "BEND", "how hard the pattern bends", { "SPEED", "REGRAB" } },
        { "s_chop", "CHOP", "grain size and glitch chaos", { "SIZE", "SCATTER", "CHAOS", "SPREAD" } },
        { "s_tape", "TAPE", "wow and a closing filter", { "TAPE", "FILTER" } },
        { "s_dirt", "DIRT", "crush and a darker tone", { "CRUSH", "TONE" } },
        { "s_space", "SPACE", "synced echo and width", { "ECHO", "WIDTH" } } };
    return b[juce::jlimit (0, 4, i)];
}
}

juce::Colour BigKnobsPanel::colourFor (int i)
{
    switch (i) { case 0: return col::acc; case 1: return col::fxGlch; case 2: return col::fxFast; case 3: return col::fxStop; default: return col::fxRev; }
}

BigKnobsPanel::BigKnobsPanel (GlisAudioProcessor& p) : proc (p)
{
    for (int i = 0; i < 5; ++i)
    {
        auto* k = knobs.add (new Knob (p.apvts, bigInfo (i).id));
        k->showTitle = false;
        k->valueSize = 12.5f; k->valueH = 20;
        setArc (k->slider, colourFor (i));
        k->slider.setDoubleClickReturnValue (true, 50.0);
        addAndMakeVisible (k);
    }
}

void BigKnobsPanel::resized()
{
    const float w = (float) getWidth() / 5.0f;
    for (int i = 0; i < 5; ++i) knobs[i]->setBounds ((int) (w * (float) i + w * 0.5f) - 55, 52, 110, 124);
}

void BigKnobsPanel::update()
{
    for (auto* k : knobs) k->repaint();
}

void BigKnobsPanel::paint (juce::Graphics& g)
{
    drawPanel (g, getLocalBounds().toFloat(), false);
    const float w = (float) getWidth() / 5.0f;
    for (int i = 0; i < 5; ++i)
    {
        const auto& b = bigInfo (i);
        const float cx = w * (float) i + w * 0.5f;
        if (i > 0) { g.setColour (col::edge); g.drawVerticalLine ((int) (w * (float) i), 18.0f, (float) getHeight() - 18.0f); }
        text (g, cx, 12.0f, b.title, colourFor (i), 16.0f, W::extraBold, 0, 1.6f);
        text (g, cx, 34.0f, b.line, col::label, 8.0f, W::regular, 0);
        smallLabel (g, cx, 181.0f, "DRIVES", 0);
        // the pills: what this knob moves, two to a row
        const auto f = LnF::inter (W::medium, 7.0f, 0.4f);
        for (size_t r = 0; r < (b.drives.size() + 1) / 2; ++r)
        {
            const size_t a = r * 2, e = std::min (b.drives.size(), a + 2);
            float tot = 0.0f;
            for (size_t k = a; k < e; ++k) tot += juce::GlyphArrangement::getStringWidth (f, b.drives[k]) + 20.0f + (k > a ? 4.0f : 0.0f);
            float x = cx - tot * 0.5f;
            const float y = 194.0f + (float) r * 18.0f;
            for (size_t k = a; k < e; ++k)
            {
                const float pw = juce::GlyphArrangement::getStringWidth (f, b.drives[k]) + 20.0f;
                const juce::Rectangle<float> pr (x, y, pw, 14.0f);
                g.setColour (colourFor (i).withAlpha (0.12f));
                g.fillRoundedRectangle (pr, 7.0f);
                g.setColour (colourFor (i).withAlpha (0.8f));
                g.drawRoundedRectangle (pr.reduced (0.5f), 7.0f, 1.0f);
                g.fillEllipse (x + 6.0f, y + 5.0f, 4.0f, 4.0f);
                text (g, x + 13.0f, y + 2.5f, b.drives[k], col::ink, 7.0f, W::medium, -1, 0.4f);
                x += pw + 4.0f;
            }
        }
    }
}

// ============================================================================ SimpleMasterPanel
SimpleMasterPanel::SimpleMasterPanel (GlisAudioProcessor& p) : mix (p.apvts, "mix", "MIX"), lowKeep (p.apvts, "low_keep", "LOW KEEP")
{
    mix.titleSize = 8.5f; mix.valueSize = 12.0f; mix.titleH = 15; mix.valueH = 20;
    lowKeep.titleSize = 7.5f; lowKeep.valueSize = 9.5f; lowKeep.titleH = 13; lowKeep.valueH = 15;
    addAndMakeVisible (mix);
    addAndMakeVisible (lowKeep);
}

void SimpleMasterPanel::resized()
{
    mix.setBounds (getWidth() / 2 - 50, 30, 100, 116);
    lowKeep.setBounds (getWidth() / 2 - 36, 158, 72, 72);
}

void SimpleMasterPanel::paint (juce::Graphics& g)
{
    drawPanel (g, getLocalBounds().toFloat());
    panelTitle (g, 14.0f, 12.0f, "MASTER");
    g.setColour (col::edge);
    g.drawHorizontalLine (152, 14.0f, (float) getWidth() - 14.0f);
}
} // namespace glis::ui
