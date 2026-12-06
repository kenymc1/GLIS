#include "PluginEditor.h"

using namespace glis;
using namespace glis::ui;

GlisAudioProcessorEditor::GlisAudioProcessorEditor (GlisAudioProcessor& p)
    : AudioProcessorEditor (&p), proc (p),
      length (p),
      input (p.apvts, "in_gain", "INPUT"), output (p.apvts, "out_gain", "OUTPUT"),
      presetBar (p), seq (p), pads (p), modes (p), sound (p), dragOut (p)
{
    setLookAndFeel (&lnf);
    board.setLookAndFeel (&lnf);
    tooltips.setLookAndFeel (&lnf);
    addAndMakeVisible (board);
    Learnable::host() = this;

    for (juce::Component* c : std::initializer_list<juce::Component*> { &length, &input, &output, &presetBar, &seq, &pads, &modes, &sound, &dragOut })
        board.addAndMakeVisible (c);

    for (auto* k : { &input, &output }) { k->titleSize = 7.5f; k->valueSize = 8.5f; k->titleH = 12; k->valueH = 13; }

    length.setBounds (528, 22, 134, 28);
    input.setBounds (834, 4, 58, 68);
    output.setBounds (910, 4, 58, 68);
    presetBar.setBounds (16, 82, 968, 26);
    seq.setBounds (16, 122, 968, 296);
    pads.setBounds (16, 426, 968, 180);
    modes.setBounds (16, 614, 968, 58);
    sound.setBounds (16, 680, 968, 186);
    dragOut.setBounds (790, 873, 194, 28);

    // the GLIS logo opens About: the version, and how to play GLIS from a MIDI controller
    logoHotspot.setTooltip ("About GLIS: the version, and how to play GLIS from a MIDI controller.");
    logoHotspot.onClick = [this] { openAbout(); };
    logoHotspot.setBounds (16, 6, 200, 70);
    board.addAndMakeVisible (logoHotspot);
    about = std::make_unique<AboutSplash> (makeAboutInfo());
    about->setBounds (0, 0, designW, designH);
    board.addChildComponent (*about);

    board.addAndMakeVisible (overlay);
    overlay.setBounds (0, 0, designW, designH);

    setResizable (true, true);
    setResizeLimits (designW * 5 / 10, designH * 5 / 10, designW * 2, designH * 2);
    getConstrainer()->setFixedAspectRatio ((double) designW / designH);
    // start smaller on a short screen, so the whole window fits
    int startW = designW;
    if (auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
        if (d->userArea.getHeight() > 0 && d->userArea.getHeight() < designH + 80)
            startW = juce::jmax (designW * 6 / 10, (int) ((double) (d->userArea.getHeight() - 80) * designW / designH));
    setSize (startW, startW * designH / designW);
    shownMap.assign (paramDefs().size(), -2);
    startTimerHz (30);
}

GlisAudioProcessorEditor::~GlisAudioProcessorEditor()
{
    stopTimer();
    if (Learnable::host() == this) Learnable::host() = nullptr;
    tooltips.setLookAndFeel (nullptr);
    board.setLookAndFeel (nullptr);
    setLookAndFeel (nullptr);
}

AboutInfo GlisAudioProcessorEditor::makeAboutInfo()
{
    AboutInfo i;
    i.name = "GLIS";
    i.tagline = "Time bend FX";
    i.version = JucePlugin_VersionString;
    i.drawLogo = [] (juce::Graphics& g, juce::Rectangle<float> box)
    {
        const juce::Rectangle<float> logo (22.0f, 12.0f, 172.0f, 58.0f);
        juce::Graphics::ScopedSaveState s (g);
        g.addTransform (juce::AffineTransform::translation (box.getCentreX() - logo.getCentreX(), box.getCentreY() - logo.getCentreY()));
        drawWordmark (g, 24.0f, 14.0f, 38.0f);
        text (g, 25.0f, 60.0f, "TIME BEND FX", col::label, 7.5f, W::bold, -1, 5.0f);
    };
    juce::StringArray eight;
    for (int k = 0; k < kNumControllerParams; ++k) eight.add (juce::String (paramDefs()[(size_t) k].name).toUpperCase());
    i.tips = {
        { "Paint it.", "Click or drag on a SEQUENCER row to paint a block. Its effect plays every time the pattern comes round. Right-click erases, a block's edge makes it longer." },
        { "Hold it.", "Hold a pad to play its effect live. It lands on the beat and your DAW records it as automation. The dots open its settings, and they shape its blocks too." },
        { "Eight knobs, ready to go.", "The SOUND knobs are what most keyboards' first eight knobs land on: " + eight.joinIntoString (", ") + ", in that order (Ableton Live's Configure, or your keyboard's plugin mode)." },
        { "Record your pushes.", "Arm REC above the SEQUENCER and play your song: what you hold on the pads paints into its row, snapped to the GRID. UNDO TAKE takes back the last pass." },
        { "MIDI learn anything.", "Press MIDI at the top, click a control or a pad, then turn a knob or press a button. Right-click a control to Forget it. REC and UNDO TAKE take buttons too." }
    };
    return i;
}

// ---------------------------------------------------------------------------- LENGTH
GlisAudioProcessorEditor::LengthChips::LengthChips (GlisAudioProcessor& p) : proc (p)
{
    static const int bars[] = { 1, 2, 4, 8, 16 };
    for (int i = 0; i < 5; ++i)
    {
        auto* b = buttons.add (new juce::TextButton (juce::String (bars[i])));
        styleChip (*b, 12.0f);
        b->getProperties().set ("radius", 8.0);
        b->setTooltip ("LENGTH: the pattern plays over " + juce::String (bars[i]) + (bars[i] == 1 ? " bar" : " bars") + ", in time with your song.");
        b->onClick = [this, i]
        {
            const int cur = (int) std::lround (proc.getPlain ("pattern"));
            if (i < 3) proc.setParamsAsOne ({ { "pattern", (float) i }, { "long_len", 0.0f } });
            else proc.setParamsAsOne ({ { "pattern", (float) cur }, { "long_len", (float) (i - 2) } });
            update();
        };
        addAndMakeVisible (b);
    }
}

void GlisAudioProcessorEditor::LengthChips::resized()
{
    const int w = (getWidth() - 4 * 4) / 5;
    for (int i = 0; i < 5; ++i) buttons[i]->setBounds (i * (w + 4), 0, w, getHeight());
}

void GlisAudioProcessorEditor::LengthChips::update()
{
    const int bars = lengthBars ((int) std::lround (proc.getPlain ("pattern")), (int) std::lround (proc.getPlain ("long_len")));
    const int idx = bars == 1 ? 0 : bars == 2 ? 1 : bars == 4 ? 2 : bars == 8 ? 3 : 4;
    if (idx == shown) return;
    shown = idx;
    for (int i = 0; i < 5; ++i) buttons[i]->setToggleState (i == idx, juce::dontSendNotification);
}

void GlisAudioProcessorEditor::resized()
{
    const float s = (float) getWidth() / designW;
    board.setBounds (0, 0, designW, designH);
    board.setTransform (juce::AffineTransform::scale (s));
}

void GlisAudioProcessorEditor::paint (juce::Graphics& g) { g.fillAll (col::bg); }

juce::String GlisAudioProcessorEditor::hoverText() const
{
    auto* c = juce::Desktop::getInstance().getMainMouseSource().getComponentUnderMouse();
    if (c == nullptr || ! board.isParentOf (c)) return {};
    for (; c != nullptr && c != &board && c != this; c = c->getParentComponent())
        if (auto* t = dynamic_cast<juce::TooltipClient*> (c))
        {
            auto s = t->getTooltip();
            if (s.isNotEmpty()) return s;
        }
    return {};
}

void GlisAudioProcessorEditor::learnMenu (const std::string& id, juce::Component& target)
{
    const auto* d = findDef (id);
    if (d == nullptr) return;
    juce::PopupMenu m;
    m.addSectionHeader (juce::String (d->name).toUpperCase());
    const int cc = proc.ccFor (id);
    m.addItem (1, "MIDI learn: turn a knob to move this");
    if (cc >= 0) m.addItem (2, "Forget CC " + juce::String (cc));
    m.addSeparator();
    m.addItem (3, "Clear all MIDI learn");
    juce::Component::SafePointer<GlisAudioProcessorEditor> safe (this);
    const juce::String pid (id);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&target), [safe, pid] (int r)
    {
        if (safe == nullptr) return;
        if (r == 1) safe->proc.learnFor (pid);
        if (r == 2) safe->proc.forget (pid);
        if (r == 3) safe->proc.clearMidiMap();
        safe->overlay.repaint();
    });
}

void GlisAudioProcessorEditor::timerCallback()
{
    presetBar.refresh();
    length.update();
    seq.update();
    pads.update();
    modes.update();
    sound.update();
    dragOut.update();

    auto& e = proc.getEngine();
    const juce::String t1 = juce::String (e.bpm.load(), 1);
    const juce::String sig = juce::String (e.sigNum.load()) + "/" + juce::String (e.sigDen.load());
    const bool sync = e.hostSync.load();
    auto i = hoverText();
    if (i.isEmpty())
        i = proc.isLearning() ? "MIDI LEARN is on: click a control, then turn a knob on your keyboard. Press MIDI again when you're done."
            : (proc.isRecArmed() ? juce::String ("REC is on: hold the pads while your song plays and they paint into the SEQUENCER. Press REC again to stop.")
                                 : juce::String ("Paint blocks, or hold a pad to play it live. Arm REC to record the pads into the SEQUENCER. Numbers 1 to 8 are your keyboard's knobs."));
    if (t1 != tempoText || sync != tempoSync || sig != sigText) { tempoText = t1; tempoSync = sync; sigText = sig; board.repaint (676, 18, 130, 44); }
    if (i != info) { info = i; board.repaint (16, 876, 768, 24); }

    // MIDI learn marks
    bool changed = proc.isLearning() != learning || proc.getLearnTarget() != learnTarget;
    learning = proc.isLearning(); learnTarget = proc.getLearnTarget();
    if (learning)
        for (size_t idx = 0; idx < paramDefs().size(); ++idx)
        {
            const int cc = proc.ccFor (paramDefs()[idx].id);
            if (shownMap[idx] != cc) { shownMap[idx] = cc; changed = true; }
        }
    if (changed) overlay.repaint();
}

void GlisAudioProcessorEditor::LearnOverlay::paint (juce::Graphics& g)
{
    if (! ed.learning) return;
    const auto& defs = paramDefs();
    const int target = ed.learnTarget;
    for (auto* l : Learnable::all())
    {
        if (! l->comp.isShowing() || ! ed.board.isParentOf (&l->comp)) continue;
        const auto r = getLocalArea (&l->comp, l->comp.getLocalBounds()).toFloat().expanded (1.5f);
        const bool isTarget = target >= 0 && target < (int) defs.size() && defs[(size_t) target].id == l->learnId;
        g.setColour (col::acc.withAlpha (isTarget ? 0.25f : 0.06f));
        g.fillRoundedRectangle (r, 5.0f);
        g.setColour (col::acc.withAlpha (isTarget ? 1.0f : 0.55f));
        g.drawRoundedRectangle (r, 5.0f, isTarget ? 1.6f : 1.0f);
        const int cc = ed.proc.ccFor (l->learnId);
        const juce::String tag = isTarget ? juce::String ("TURN A KNOB") : (cc >= 0 ? "CC " + juce::String (cc) : juce::String());
        if (tag.isNotEmpty())
        {
            const auto f = LnF::inter (W::bold, 6.5f, 0.6f);
            const float tw = juce::GlyphArrangement::getStringWidth (f, tag) + 8.0f;
            const juce::Rectangle<float> tr (r.getRight() - tw, r.getY() - 5.0f, tw, 11.0f);
            g.setColour (col::acc);
            g.fillRoundedRectangle (tr, 3.0f);
            text (g, tr.getCentreX(), tr.getY() + 1.5f, tag, col::onInk, 6.5f, W::bold, 0, 0.6f);
        }
    }
}

void GlisAudioProcessorEditor::paintBoard (juce::Graphics& g)
{
    // a teal glow behind the wordmark
    {
        juce::ColourGradient glow (col::lo.withAlpha (0.18f), 90.0f, 30.0f, col::bg.withAlpha (0.0f), 420.0f, 120.0f, true);
        g.setGradientFill (glow);
        g.fillRect (0, 0, designW, 110);
    }
    drawWordmark (g, 24.0f, 14.0f, 38.0f);
    text (g, 25.0f, 60.0f, "TIME BEND FX", col::label, 7.5f, W::bold, -1, 5.0f);

    text (g, 262.0f, 18.0f, "BEND TIME. CHOP IT. SPIN IT BACK.", col::ink, 9.5f, W::extraBold, -1, 1.7f);
    g.setGradientFill (col::orange ({ 262.0f, 35.0f, 98.0f, 2.0f }));
    g.fillRoundedRectangle (262.0f, 35.0f, 98.0f, 2.0f, 1.0f);
    text (g, 262.0f, 44.0f, "paint it, hold it, bend it", col::muted, 9.0f, W::regular);

    smallLabel (g, 528.0f, 9.0f, "LENGTH");
    text (g, 528.0f, 56.0f, "bars, follows your song", col::muted, 7.5f, W::regular);

    smallLabel (g, 676.0f, 9.0f, "TEMPO");
    {
        const juce::Rectangle<float> tb (676.0f, 20.0f, 128.0f, 36.0f);
        g.setColour (col::panel2);
        g.fillRoundedRectangle (tb, 8.0f);
        g.setColour (col::edge);
        g.drawRoundedRectangle (tb.reduced (0.5f), 8.0f, 1.0f);
        g.setColour (tempoSync ? col::acc : col::muted);
        g.fillEllipse (686.0f, 28.0f, 6.0f, 6.0f);
        const float bx = text (g, 697.0f, 22.5f, tempoText, col::ink, 12.0f, W::bold);
        text (g, bx + 4.0f, 25.0f, "BPM", col::ink, 9.0f, W::bold);
        text (g, 686.0f, 42.0f, (tempoSync ? "HOST  " : "INTERNAL  ") + sigText, col::muted, 6.5f, W::bold, -1, 1.8f);
    }

    // info bar
    {
        const juce::Rectangle<float> r (16.0f, 876.0f, 766.0f, 22.0f);
        g.setColour (col::panel);
        g.fillRoundedRectangle (r, 7.0f);
        g.setColour (col::edge);
        g.drawRoundedRectangle (r.reduced (0.5f), 7.0f, 1.0f);
        g.setColour (col::acc);
        g.fillEllipse (28.0f, 884.0f, 6.0f, 6.0f);
        g.setColour (col::ink);
        g.setFont (LnF::inter (W::regular, 9.0f));
        g.drawFittedText (info, r.withTrimmedLeft (26.0f).withTrimmedRight (12.0f).toNearestInt(), juce::Justification::centredLeft, 1, 0.8f);
    }

    drawCompanyLogo (g, 500.0f, 920.0f, 8.5f);
    text (g, 984.0f, 916.0f, "v" JucePlugin_VersionString, col::muted, 7.0f, W::bold, 1, 1.6f);
}
