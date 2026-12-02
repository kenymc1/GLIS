#include "AboutSplash.h"

namespace glis::ui
{
AboutSplash::AboutSplash (AboutInfo i) : info (std::move (i))
{
    setWantsKeyboardFocus (true);
    setVisible (false);
}

void AboutSplash::show()
{
    setAlpha (0.0f);
    setVisible (true);
    toFront (true);
    juce::Desktop::getInstance().getAnimator().fadeIn (this, 140);
    grabKeyboardFocus();
}

void AboutSplash::close()
{
    if (! isVisible()) return;
    setVisible (false);
}

bool AboutSplash::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::escapeKey || k == juce::KeyPress::returnKey || k == juce::KeyPress::spaceKey) { close(); return true; }
    return false;
}

void AboutSplash::paint (juce::Graphics& g)
{
    const auto all = getLocalBounds().toFloat();
    g.setColour (juce::Colours::black.withAlpha (0.62f));
    g.fillRect (all);

    const float w = 560.0f, h = 420.0f;
    const juce::Rectangle<float> card (all.getCentreX() - w * 0.5f, all.getCentreY() - h * 0.5f, w, h);
    drawPanel (g, card, true, false, 16.0f);

    // the plugin's own logo, then what it is and which version
    if (info.drawLogo) info.drawLogo (g, { card.getX(), card.getY() + 26.0f, card.getWidth(), 64.0f });
    float y = card.getY() + 100.0f;
    text (g, card.getCentreX(), y, info.tagline.toUpperCase(), col::ink, 10.0f, W::extraBold, 0, 1.8f);
    y += 20.0f;
    text (g, card.getCentreX(), y, "Version " + info.version, col::muted, 9.5f, W::medium, 0);
    y += 26.0f;
    g.setGradientFill (col::orange ({ card.getCentreX() - 60.0f, y, 120.0f, 2.0f }));
    g.fillRoundedRectangle (card.getCentreX() - 60.0f, y, 120.0f, 2.0f, 1.0f);

    // MIDI controllers
    y += 18.0f;
    const float x = card.getX() + 40.0f, tw = card.getWidth() - 80.0f;
    text (g, x, y, "MIDI CONTROLLERS", col::lo, 8.0f, W::extraBold, -1, 2.0f);
    y += 18.0f;
    for (const auto& t : info.tips)
    {
        juce::AttributedString s;
        s.append (t.first + "  ", LnF::inter (W::bold, 9.5f), col::ink);
        s.append (t.second, LnF::inter (W::regular, 9.5f), col::label);
        s.setWordWrap (juce::AttributedString::byWord);
        s.setLineSpacing (2.0f);
        juce::TextLayout tl;
        tl.createLayout (s, tw);
        tl.draw (g, { x, y, tw, tl.getHeight() });
        y += tl.getHeight() + 9.0f;
    }

    // the maker, and how to close
    drawCompanyLogo (g, card.getCentreX(), card.getBottom() - 44.0f, 15.0f);
    text (g, card.getCentreX(), card.getBottom() - 24.0f, "Click anywhere or press Esc to close", col::muted, 8.0f, W::regular, 0);
}
} // namespace glis::ui
