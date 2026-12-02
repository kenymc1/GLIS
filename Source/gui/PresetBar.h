#pragma once
#include "Widgets.h"

class GlisAudioProcessor;

namespace glis::ui
{
/** The preset bar: step through presets, pick one from the list, SAVE, RANDOMISE, snapshots A to D, MIDI learn, UNDO and REDO. */
class PresetBar final : public juce::Component
{
public:
    explicit PresetBar (GlisAudioProcessor& p);
    void paint (juce::Graphics&) override;
    void resized() override;
    void paintOverChildren (juce::Graphics&) override;
    void refresh();
    juce::TextButton midi { "MIDI" };
private:
    class NameBox final : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        explicit NameBox (PresetBar& b) : bar (b) { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
        void paint (juce::Graphics&) override;
        void mouseUp (const juce::MouseEvent&) override { bar.showMenu(); }
        void mouseEnter (const juce::MouseEvent&) override { repaint(); }
        void mouseExit (const juce::MouseEvent&) override { repaint(); }
        PresetBar& bar;
    };
    struct SnapButton final : public juce::TextButton
    {
        std::function<void()> onRightClick;
        void mouseUp (const juce::MouseEvent& e) override
        {
            if (e.mods.isPopupMenu()) { if (onRightClick) onRightClick(); return; }
            juce::TextButton::mouseUp (e);
        }
    };
    void showMenu();
    void save();
    void copyMenu (int from);

    GlisAudioProcessor& proc;
    juce::TextButton prev, next, saveButton { "SAVE" }, dice { "RANDOMISE" }, undo { "UNDO" }, redo { "REDO" };
    std::array<SnapButton, 4> snaps;
    NameBox name { *this };
    juce::String shownName, shownTag, shownCat;
    int shownSnap = -1, shownData = -1;
    std::unique_ptr<juce::AlertWindow> saveWindow;
};
} // namespace glis::ui
