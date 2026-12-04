#include "PresetBar.h"
#include "../PluginProcessor.h"

namespace glis::ui
{
PresetBar::PresetBar (GlisAudioProcessor& p) : proc (p)
{
    for (auto* b : { &prev, &next, &saveButton, &dice, &midi, &undo, &redo })
    {
        styleChip (*b, 10.0f);
        addAndMakeVisible (b);
    }
    prev.onClick = [this] { proc.stepPreset (-1); refresh(); };
    next.onClick = [this] { proc.stepPreset (1); refresh(); };
    saveButton.onClick = [this] { save(); };
    dice.getProperties().set ("iconPad", 26);
    dice.setToggleState (true, juce::dontSendNotification);   // always drawn lit, like the design
    dice.onClick = [this] { proc.randomise(); dice.setToggleState (true, juce::dontSendNotification); refresh(); };
    midi.getProperties().set ("outline", true);
    midi.setClickingTogglesState (true);
    midi.onClick = [this] { proc.setLearning (midi.getToggleState()); };
    undo.onClick = [this] { proc.undo(); refresh(); };
    redo.onClick = [this] { proc.redo(); refresh(); };
    prev.setTooltip ("Previous preset.");
    next.setTooltip ("Next preset.");
    saveButton.setTooltip ("Save these settings as your own preset.");
    dice.setTooltip ("RANDOMISE: a fresh warp: new lane, chops, grains and colour. Locked parts stay put. UNDO goes back.");
    midi.setTooltip ("MIDI LEARN: press, click a control, then turn a knob on your keyboard. Press again when you're done. Right-click any control for more.");
    undo.setTooltip ("Undo the last change.");
    redo.setTooltip ("Redo what you undid.");
    name.setTooltip ("Click to pick a preset.");
    addAndMakeVisible (name);

    const char* letters[] = { "A", "B", "C", "D" };
    for (int i = 0; i < 4; ++i)
    {
        auto& b = snaps[(size_t) i];
        b.setButtonText (letters[i]);
        styleChip (b, 11.0f);
        b.setTooltip ("Snapshot " + juce::String (letters[i]) + ": four sets of settings to flip between. Right-click to copy this one to another letter.");
        b.onClick = [this, i] { proc.selectSnapshot (i); refresh(); };
        b.onRightClick = [this, i] { copyMenu (i); };
        addAndMakeVisible (b);
    }
    refresh();
}

void PresetBar::resized()
{
    prev.setBounds (0, 0, 24, 26);
    name.setBounds (30, 0, 256, 26);
    next.setBounds (292, 0, 24, 26);
    saveButton.setBounds (322, 0, 48, 26);
    dice.setBounds (376, 0, 104, 26);
    for (int i = 0; i < 4; ++i) snaps[(size_t) i].setBounds (686 + i * 30, 0, 26, 26);
    midi.setBounds (812, 0, 50, 26);
    undo.setBounds (868, 0, 47, 26);
    redo.setBounds (921, 0, 47, 26);
}

void PresetBar::refresh()
{
    const auto n = proc.getPresetName(), t = proc.getPresetTag();
    const int pi = proc.getPresetIndex();
    const auto cat = pi >= 0 ? proc.getPresets()[(size_t) pi].category : juce::String();
    if (n != shownName || t != shownTag || cat != shownCat) { shownName = n; shownTag = t; shownCat = cat; name.repaint(); }
    int data = 0;
    for (int i = 0; i < 4; ++i) if (proc.snapshotHasData (i)) data |= 1 << i;
    const int a = proc.getActiveSnapshot();
    if (a != shownSnap || data != shownData)
    {
        shownSnap = a; shownData = data;
        for (int i = 0; i < 4; ++i) snaps[(size_t) i].setToggleState (i == a, juce::dontSendNotification);
        repaint();
    }
    undo.setEnabled (proc.canUndo());
    redo.setEnabled (proc.canRedo());
    if (midi.getToggleState() != proc.isLearning()) midi.setToggleState (proc.isLearning(), juce::dontSendNotification);
}

void PresetBar::paint (juce::Graphics& g)
{
    drawLock (g, { 488.0f, 6.0f, 12.0f, 14.0f }, true, false);
    text (g, 505.0f, 7.5f, "locked parts stay put", col::muted, 8.5f, W::regular);
    smallLabel (g, 678.0f, 9.0f, "SNAPSHOTS", 1);
}

void PresetBar::paintOverChildren (juce::Graphics& g)
{
    // a dot on each snapshot letter that holds settings
    for (int i = 0; i < 4; ++i)
        if (i != shownSnap && ((shownData >> i) & 1))
        {
            const auto b = snaps[(size_t) i].getBounds().toFloat();
            g.setColour (col::acc);
            g.fillEllipse (b.getRight() - 7.0f, b.getY() + 4.0f, 3.5f, 3.5f);
        }
    for (int i = 0; i < 2; ++i)
    {
        const auto b = (i == 0 ? prev : next).getBounds().toFloat();
        const float cx = b.getCentreX(), cy = b.getCentreY(), k = i == 0 ? -1.0f : 1.0f;
        juce::Path chev;
        chev.startNewSubPath (cx - k * 2.0f, cy - 4.0f);
        chev.lineTo (cx + k * 2.0f, cy);
        chev.lineTo (cx - k * 2.0f, cy + 4.0f);
        g.setColour (col::ink);
        g.strokePath (chev, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    // a die on RANDOMISE
    const auto rb = dice.getBounds().toFloat();
    const juce::Rectangle<float> die (rb.getX() + 9.0f, rb.getCentreY() - 6.5f, 13.0f, 13.0f);
    g.setColour (juce::Colours::white);
    g.fillRoundedRectangle (die, 3.0f);
    g.setColour (col::onInk);
    for (auto d : { -3.2f, 0.0f, 3.2f }) g.fillEllipse (die.getCentreX() + d - 1.2f, die.getCentreY() + d - 1.2f, 2.4f, 2.4f);
    g.fillEllipse (die.getCentreX() + 3.2f - 1.2f, die.getCentreY() - 3.2f - 1.2f, 2.4f, 2.4f);
    g.fillEllipse (die.getCentreX() - 3.2f - 1.2f, die.getCentreY() + 3.2f - 1.2f, 2.4f, 2.4f);
}

void PresetBar::NameBox::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (col::panel2);
    g.fillRoundedRectangle (r, 6.0f);
    g.setColour (isMouseOver() ? col::edge.brighter (0.5f) : col::edge);
    g.drawRoundedRectangle (r, 6.0f, 1.0f);
    text (g, 10.0f, 5.5f, bar.shownName, col::ink, 11.5f, W::bold);
    const auto pill = bar.shownCat.isNotEmpty() ? bar.shownCat : bar.shownTag;
    if (pill.isNotEmpty())
    {
        const auto f = LnF::inter (W::bold, 7.5f, 1.8f);
        const float pw = juce::GlyphArrangement::getStringWidth (f, pill) + 24.0f;
        const juce::Rectangle<float> pr (r.getRight() - 24.0f - pw, 5.0f, pw, r.getHeight() - 10.0f);
        g.setColour (col::lo.withAlpha (0.25f));
        g.fillRoundedRectangle (pr, pr.getHeight() * 0.5f);
        text (g, pr.getCentreX(), pr.getY() + 3.0f, pill, col::acc, 7.5f, W::bold, 0, 1.8f);
    }
    juce::Path arrow; arrow.addTriangle (r.getRight() - 16.0f, 11.0f, r.getRight() - 9.0f, 11.0f, r.getRight() - 12.5f, 15.5f);
    g.setColour (col::muted); g.fillPath (arrow);
}

void PresetBar::showMenu()
{
    proc.refreshUserPresets();
    const auto& list = proc.getPresets();
    juce::PopupMenu m;
    const int current = proc.getPresetIndex();
    // one submenu per category, in the order the presets come
    juce::StringArray cats;
    std::vector<juce::PopupMenu> subs;
    std::vector<bool> hasCurrent;
    for (int i = 0; i < (int) list.size(); ++i)
    {
        const auto& pr = list[(size_t) i];
        const auto cat = pr.factoryIndex >= 0 ? pr.category : juce::String ("YOUR PRESETS");
        int c = cats.indexOf (cat);
        if (c < 0) { cats.add (cat); subs.emplace_back(); hasCurrent.push_back (false); c = cats.size() - 1; }
        subs[(size_t) c].addItem (i + 1, pr.name + (pr.tag.isNotEmpty() ? "   " + pr.tag : juce::String()), true, i == current);
        if (i == current) hasCurrent[(size_t) c] = true;
    }
    for (int c = 0; c < cats.size(); ++c)
    {
        if (cats[c] == "YOUR PRESETS") m.addSeparator();
        m.addSubMenu (cats[c] + "   (" + juce::String (subs[(size_t) c].getNumItems()) + ")", subs[(size_t) c], true, nullptr, hasCurrent[(size_t) c]);
    }
    m.addSeparator();
    m.addItem (10000, "Show preset folder");
    juce::Component::SafePointer<PresetBar> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&name), [safe] (int r)
    {
        if (safe == nullptr || r <= 0) return;
        if (r == 10000) { auto f = GlisAudioProcessor::presetFolder(); f.createDirectory(); f.revealToUser(); return; }
        safe->proc.loadPreset (r - 1);
        safe->refresh();
    });
}

void PresetBar::save()
{
    saveWindow = std::make_unique<juce::AlertWindow> ("Save preset", "Give your preset a name.", juce::MessageBoxIconType::NoIcon, this);
    saveWindow->addTextEditor ("name", proc.getPresetName() == "RANDOM" ? juce::String() : proc.getPresetName());
    saveWindow->addButton ("SAVE", 1, juce::KeyPress (juce::KeyPress::returnKey));
    saveWindow->addButton ("CANCEL", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    juce::Component::SafePointer<PresetBar> safe (this);
    saveWindow->enterModalState (true, juce::ModalCallbackFunction::create ([safe] (int r)
    {
        if (safe == nullptr) return;
        if (r == 1 && safe->saveWindow != nullptr)
        {
            const auto n = safe->saveWindow->getTextEditorContents ("name").trim();
            if (n.isNotEmpty())
            {
                const auto err = safe->proc.saveUserPreset (n);
                if (err.isNotEmpty())
                    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Could not save", err);
            }
        }
        safe->saveWindow.reset();
        safe->refresh();
    }), false);
}

void PresetBar::copyMenu (int from)
{
    const char* letters[] = { "A", "B", "C", "D" };
    juce::PopupMenu m;
    if (from != proc.getActiveSnapshot())
    {
        m.addItem (-1, "Switch to " + juce::String (letters[from]) + " first to copy it", false);
    }
    else
    {
        m.addSectionHeader ("Copy snapshot " + juce::String (letters[from]) + " to");
        for (int i = 0; i < 4; ++i) if (i != from) m.addItem (i + 1, letters[i]);
    }
    juce::Component::SafePointer<PresetBar> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&snaps[(size_t) from]), [safe] (int r)
    {
        if (safe != nullptr && r > 0) { safe->proc.copySnapshotTo (r - 1); safe->refresh(); }
    });
}
} // namespace glis::ui
