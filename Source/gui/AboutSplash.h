#pragma once
// The About splash: opens when you click the plugin's own logo. It shows the name, the version, the maker and
// tips for MIDI controllers. Everything plugin-specific comes in through AboutInfo, so the same file works in
// every McEastlandAudio plugin: swap the include below for that plugin's look-and-feel header and fill AboutInfo.
#include "GlisLookAndFeel.h"

namespace glis::ui
{
struct AboutInfo
{
    juce::String name, tagline, version;
    /** Draws the plugin's own wordmark centred in the box it is given. */
    std::function<void (juce::Graphics&, juce::Rectangle<float>)> drawLogo;
    /** Short tips, a bold lead and one sentence each. */
    std::vector<std::pair<juce::String, juce::String>> tips;
};

/** Covers the whole window; click anywhere or press Esc to close it. */
class AboutSplash final : public juce::Component
{
public:
    explicit AboutSplash (AboutInfo i);
    void show();
    void close();
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override { close(); }
    bool keyPressed (const juce::KeyPress& k) override;
private:
    AboutInfo info;
};

/** An invisible button over the plugin's logo that opens the splash. */
class LogoHotspot final : public juce::Component, public juce::SettableTooltipClient
{
public:
    LogoHotspot() { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    std::function<void()> onClick;
    void mouseUp (const juce::MouseEvent& e) override { if (! e.mods.isPopupMenu() && contains (e.getPosition()) && onClick) onClick(); }
};
} // namespace glis::ui
