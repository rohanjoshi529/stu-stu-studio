#include "AboutOverlay.h"
#include "Branding.h"
#include "Theme.h"

namespace stu
{
AboutOverlay::AboutOverlay (juce::String formatName)
    : format (std::move (formatName))
{
    setVisible (false);
    setWantsKeyboardFocus (true);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void AboutOverlay::show()
{
    setVisible (true);
    toFront (true);

    if (onVisibilityChanged)
        onVisibilityChanged (true);
}

void AboutOverlay::hide()
{
    const bool wasVisible = isVisible();
    setVisible (false);

    if (wasVisible && onVisibilityChanged)
        onVisibilityChanged (false);
}

bool AboutOverlay::keyPressed (const juce::KeyPress& key)
{
    if (key == juce::KeyPress::escapeKey || key == juce::KeyPress::returnKey)
    {
        hide();
        return true;
    }

    return false;
}

void AboutOverlay::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colours::black.withAlpha (0.6f));

    const float s = uiScale;
    const auto bounds = getLocalBounds().toFloat();
    auto card = juce::Rectangle<float> (juce::jmin (bounds.getWidth() - 16.0f, 360.0f * s),
                                        juce::jmin (bounds.getHeight() - 16.0f, 290.0f * s))
                    .withCentre (bounds.getCentre());

    g.setColour (Colours::panel);
    g.fillRoundedRectangle (card, 10.0f * s);
    g.setColour (Colours::accent.withAlpha (0.7f));
    g.drawRoundedRectangle (card, 10.0f * s, juce::jmax (1.0f, 1.5f * s));

    // Fit the contents to the card whatever its size.
    const float unit = card.getHeight() / 290.0f;
    auto area = card.reduced (16.0f * unit);

    Theme::drawLogo (g, area.removeFromTop (62.0f * unit));
    area.removeFromTop (6.0f * unit);

    const auto line = [&g, &area, unit] (const juce::String& text, float height, juce::Colour colour, bool bold)
    {
        g.setColour (colour);
        g.setFont (Theme::font (height * unit, bold));
        g.drawFittedText (text, area.removeFromTop (height * 1.3f * unit).toNearestInt(),
                          juce::Justification::centred, 1, 0.7f);
    };

    line (branding::pluginName,                         24.0f, Colours::text,    true);
    line (branding::designedBy,                         15.0f, Colours::accent,  false);
    area.removeFromTop (6.0f * unit);
    line ("Version " + branding::versionString(),       14.0f, Colours::text,    false);
    line (format + " - 3D mix visualizer",              12.0f, Colours::textDim, false);
    line ("Built with JUCE " + branding::juceVersionString(), 11.0f, Colours::textDim, false);
    line ("Free software under the GNU AGPL v3 - no warranty", 11.0f, Colours::textDim, false);
    line (juce::String ("Source code: ") + branding::sourceUrl, 11.0f, Colours::textDim, false);
    line ("VST is a trademark of Steinberg Media Technologies GmbH", 10.0f, Colours::textDim.withAlpha (0.8f), false);
    line ("Click anywhere to close",                    11.0f, Colours::textDim.withAlpha (0.7f), false);
}
}
