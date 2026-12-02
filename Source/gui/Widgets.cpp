#include "Widgets.h"

namespace glis::ui
{
const ParamDef& def (const std::string& id)
{
    if (auto* d = findDef (id)) return *d;
    static ParamDef none;
    return none;
}

void styleChip (juce::Button& b, float fontSize)
{
    if (fontSize > 0.0f) b.getProperties().set ("fontSize", fontSize);
}

// ============================================================================ Learnable
Learnable::Learnable (juce::Component& c, std::string paramId) : comp (c), learnId (std::move (paramId)) { all().push_back (this); }
Learnable::~Learnable() { auto& v = all(); v.erase (std::remove (v.begin(), v.end(), this), v.end()); }
std::vector<Learnable*>& Learnable::all() { static std::vector<Learnable*> v; return v; }
LearnHost*& Learnable::host() { static LearnHost* h = nullptr; return h; }

// ============================================================================ Knob
Knob::Knob (APVTS& s, const std::string& paramId, juce::String t)
    : Learnable (*this, paramId), id (paramId),
      title (t.isNotEmpty() ? t : juce::String (def (paramId).name).toUpperCase()), param (s.getParameter (paramId))
{
    slider.setSliderStyle (juce::Slider::RotaryVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.setRotaryParameters (juce::degreesToRadians (225.0f), juce::degreesToRadians (495.0f), true);
    slider.setMouseDragSensitivity (220);
    slider.setPopupMenuEnabled (false);
    slider.onValueChange = [this] { repaint(); };
    addAndMakeVisible (slider);
    attach = std::make_unique<APVTS::SliderAttachment> (s, paramId, slider);
    slider.setDoubleClickReturnValue (true, def (paramId).def);
    setTooltip (def (paramId).tip);
    slider.setTooltip (def (paramId).tip);
}

void Knob::resized()
{
    auto r = getLocalBounds();
    if (showTitle) r.removeFromTop (titleH);
    if (showValue) r.removeFromBottom (valueH);
    const int s = std::min (r.getWidth(), r.getHeight());
    slider.setBounds (r.withSizeKeepingCentre (s, s));
}

void Knob::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    if (showTitle)
    {
        g.setColour (titleColour);
        g.setFont (LnF::inter (W::bold, titleSize, 1.6f));
        g.drawText (title, r.removeFromTop ((float) titleH), juce::Justification::centred, false);
    }
    if (showValue)
    {
        const float v = param->convertFrom0to1 (param->getValue());
        g.setColour (brightValue ? col::ink : col::label);
        g.setFont (LnF::inter (W::medium, valueSize));
        g.drawText (format ? format (v) : param->getCurrentValueAsText(), r.removeFromBottom ((float) valueH), juce::Justification::centred, false);
    }
}

// ============================================================================ LevelBar
LevelBar::LevelBar (APVTS& s, const std::string& paramId) : Learnable (*this, paramId), id (paramId)
{
    slider.setSliderStyle (juce::Slider::LinearHorizontal);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.setPopupMenuEnabled (false);
    addAndMakeVisible (slider);
    attach = std::make_unique<APVTS::SliderAttachment> (s, paramId, slider);
    slider.setDoubleClickReturnValue (true, def (paramId).def);
    setTooltip (def (paramId).tip);
    slider.setTooltip (def (paramId).tip);
}

// ============================================================================ ParamToggle
ParamToggle::ParamToggle (APVTS& s, const std::string& paramId, juce::String t)
    : juce::TextButton (t), Learnable (*this, paramId), id (paramId)
{
    setClickingTogglesState (true);
    attach = std::make_unique<APVTS::ButtonAttachment> (s, paramId, *this);
    setTooltip (def (paramId).tip);
}

// ============================================================================ ChoiceChips
ChoiceChips::ChoiceChips (APVTS& s, const std::string& paramId, juce::StringArray labels, bool vert)
    : Learnable (*this, paramId), vertical (vert), id (paramId)
{
    const auto& d = def (paramId);
    for (int i = 0; i < (int) d.choices.size(); ++i)
    {
        auto* b = buttons.add (new juce::TextButton (i < labels.size() ? labels[i] : juce::String (d.choices[(size_t) i]).toUpperCase()));
        b->setTooltip (d.tip);
        b->onClick = [this, i] { if (attach) attach->setValueAsCompleteGesture ((float) i); };
        addAndMakeVisible (b);
    }
    attach = std::make_unique<juce::ParameterAttachment> (*s.getParameter (paramId), [this] (float v) { update (v); });
    attach->sendInitialUpdate();
}

void ChoiceChips::update (float v)
{
    for (int i = 0; i < buttons.size(); ++i) buttons[i]->setToggleState (i == (int) std::lround (v), juce::dontSendNotification);
}

void ChoiceChips::resized()
{
    const int n = buttons.size();
    if (n == 0) return;
    if (vertical)
    {
        const float h = (getHeight() - gap * (n - 1)) / (float) n;
        for (int i = 0; i < n; ++i) buttons[i]->setBounds (0, juce::roundToInt (i * (h + gap)), getWidth(), juce::roundToInt (h));
        return;
    }
    const float w = (getWidth() - gap * (n - 1)) / (float) n;
    for (int i = 0; i < n; ++i) buttons[i]->setBounds (juce::roundToInt (i * (w + gap)), 0, juce::roundToInt (w), getHeight());
}

// ============================================================================ ChoiceBox
ChoiceBox::ChoiceBox (APVTS& s, const std::string& paramId) : Learnable (*this, paramId), id (paramId)
{
    attach = std::make_unique<juce::ParameterAttachment> (*s.getParameter (paramId), [this] (float v) { current = (int) std::lround (v); repaint(); });
    attach->sendInitialUpdate();
    setTooltip (def (paramId).tip);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void ChoiceBox::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu()) return;
    const auto& d = def (id);
    juce::PopupMenu m;
    for (int i = 0; i < (int) d.choices.size(); ++i)
        m.addItem (i + 1, format ? format (i) : juce::String (d.choices[(size_t) i]), true, i == current);
    juce::Component::SafePointer<ChoiceBox> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [safe] (int r)
    {
        if (safe != nullptr && r > 0 && safe->attach) safe->attach->setValueAsCompleteGesture ((float) (r - 1));
    });
}

void ChoiceBox::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    if (! plain)
    {
        g.setColour (isMouseOver() ? col::panel2.brighter (0.1f) : col::panel2);
        g.fillRoundedRectangle (r, 5.0f);
        g.setColour (isMouseOver() ? col::edge.brighter (0.5f) : col::edge);
        g.drawRoundedRectangle (r, 5.0f, 1.0f);
    }
    const auto& d = def (id);
    const auto t = format ? format (current) : juce::String (d.choices[(size_t) juce::jlimit (0, (int) d.choices.size() - 1, current)]);
    auto tr = r.reduced (plain ? 0.0f : 7.0f, 0.0f);
    auto a = tr.removeFromRight (8.0f);
    juce::Path p; p.addTriangle (a.getX(), a.getCentreY() - 2.0f, a.getRight(), a.getCentreY() - 2.0f, a.getCentreX(), a.getCentreY() + 2.5f);
    g.setColour (isMouseOver() ? col::ink : col::muted); g.fillPath (p);
    g.setColour (col::ink);
    g.setFont (LnF::inter (big ? W::bold : W::medium, fontSize));
    g.drawFittedText (t, tr.withTrimmedRight (4.0f).toNearestInt(), juce::Justification::centredLeft, 1, 0.8f);
}
} // namespace glis::ui
