#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "GlisLookAndFeel.h"

namespace glis::ui
{
using APVTS = juce::AudioProcessorValueTreeState;
const ParamDef& def (const std::string& id);

/** What the controls ask of the plugin for MIDI learn (the editor provides it). */
struct LearnHost
{
    virtual ~LearnHost() = default;
    virtual void learnMenu (const std::string& paramId, juce::Component& target) = 0;
};
/** Every control that MIDI learn can tie to a knob registers itself, so the screen can mark them. */
struct Learnable
{
    explicit Learnable (juce::Component& c, std::string paramId);
    virtual ~Learnable();
    juce::Component& comp;
    const std::string learnId;
    static std::vector<Learnable*>& all();
    static LearnHost*& host();
};
/** Opens the MIDI learn menu on a right-click anywhere inside a control. */
class LearnClick final : public juce::MouseListener
{
public:
    LearnClick (juce::Component& c, std::string paramId) : comp (c), id (std::move (paramId)) { comp.addMouseListener (this, true); }
    ~LearnClick() override { comp.removeMouseListener (this); }
    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu() && Learnable::host() != nullptr) Learnable::host()->learnMenu (id, comp);
    }
private:
    juce::Component& comp;
    std::string id;
};

/** A rotary knob bound to one parameter: title above, value below. */
class Knob : public juce::Component, public juce::SettableTooltipClient, public Learnable
{
public:
    Knob (APVTS& s, const std::string& paramId, juce::String title = {});
    void paint (juce::Graphics&) override;
    void resized() override;
    void setBlue() { makeBlue (slider); titleColour = col::label; }
    void setTitle (juce::String t) { if (t != title) { title = std::move (t); repaint(); } }

    /** Text under the knob; defaults to the parameter's own text. */
    std::function<juce::String (float plain)> format;
    float titleSize = 8.0f, valueSize = 9.5f;
    int titleH = 13, valueH = 14;
    bool showTitle = true, showValue = true, brightValue = true;
    juce::Colour titleColour = col::label;
    juce::Slider slider;
    const std::string id;
private:
    juce::String title;
    juce::RangedAudioParameter* param;
    std::unique_ptr<APVTS::SliderAttachment> attach;
    LearnClick learn { *this, id };
};

/** A horizontal level bar bound to one parameter. */
class LevelBar final : public juce::Component, public juce::SettableTooltipClient, public Learnable
{
public:
    LevelBar (APVTS& s, const std::string& paramId);
    void resized() override { slider.setBounds (getLocalBounds()); }
    void setBlue() { makeBlue (slider); }
    juce::Slider slider;
    const std::string id;
private:
    std::unique_ptr<APVTS::SliderAttachment> attach;
    LearnClick learn { *this, id };
};

/** A switch bound to an on/off parameter. */
class ParamToggle final : public juce::TextButton, public Learnable
{
public:
    ParamToggle (APVTS& s, const std::string& paramId, juce::String text);
    const std::string id;
private:
    std::unique_ptr<APVTS::ButtonAttachment> attach;
    LearnClick learn { *this, id };
};

/** A row of chips that picks one of a parameter's choices. */
class ChoiceChips final : public juce::Component, public Learnable
{
public:
    ChoiceChips (APVTS& s, const std::string& paramId, juce::StringArray labels = {}, bool vertical = false);
    void resized() override;
    int gap = 4;
    bool vertical = false;
    void setFontSize (float f) { for (auto* b : buttons) b->getProperties().set ("fontSize", f); }
    void setBlue() { for (auto* b : buttons) makeBlue (*b); }
    juce::OwnedArray<juce::TextButton> buttons;
    const std::string id;
private:
    void update (float v);
    std::unique_ptr<juce::ParameterAttachment> attach;
    LearnClick learn { *this, id };
};

/** A drop-down box: shows the current choice and opens a menu of all of them. */
class ChoiceBox final : public juce::Component, public juce::SettableTooltipClient, public Learnable
{
public:
    ChoiceBox (APVTS& s, const std::string& paramId);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    std::function<juce::String (int)> format;
    int value() const { return current; }
    void set (int v) { if (attach) attach->setValueAsCompleteGesture ((float) v); }
    float fontSize = 9.0f;
    bool big = false, plain = false;
    const std::string id;
private:
    int current = 0;
    std::unique_ptr<juce::ParameterAttachment> attach;
    LearnClick learn { *this, id };
};

/** The padlock that keeps one part of GLIS out of RANDOMISE. */
class LockButton final : public juce::Component, public juce::SettableTooltipClient
{
public:
    LockButton (std::function<bool()> get, std::function<void (bool)> set) : getter (std::move (get)), setter (std::move (set))
    {
        setTooltip ("LOCK: RANDOMISE leaves this part alone while it's locked.");
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }
    void paint (juce::Graphics& g) override { drawLock (g, getLocalBounds().toFloat().reduced (1.0f), getter(), isMouseOver()); }
    void mouseUp (const juce::MouseEvent& e) override { if (! e.mods.isPopupMenu()) { setter (! getter()); repaint(); } }
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
private:
    std::function<bool()> getter;
    std::function<void (bool)> setter;
};

/** Makes a TextButton look like a chip. */
void styleChip (juce::Button& b, float fontSize = 0.0f);
} // namespace glis::ui
