#include "Readout.h"
#include "Theme.h"

namespace stu
{
Readout::Readout (juce::String titleText)
    : title (std::move (titleText)), valueColour (Colours::text)
{
    setInterceptsMouseClicks (true, false);
}

void Readout::setValue (const juce::String& valueText, const juce::String& unitText,
                        juce::Colour colour, const juce::String& badgeText, juce::Colour newBadgeColour)
{
    if (valueText == value && unitText == unit && colour == valueColour && badgeText == badge && newBadgeColour == badgeColour)
        return;   // nothing changed: no repaint

    badgeColour = newBadgeColour;
    value = valueText;
    unit = unitText;
    valueColour = colour;
    badge = badgeText;
    repaint();
}

void Readout::setUiScale (float s)
{
    uiScale = s;
    repaint();
}

void Readout::mouseUp (const juce::MouseEvent& e)
{
    if (e.mouseWasClicked() && onClick != nullptr)
        onClick();
}

void Readout::paint (juce::Graphics& g)
{
    auto area = getLocalBounds().toFloat();
    const float corner = juce::jmin (6.0f * uiScale, area.getHeight() * 0.2f);

    g.setColour (Colours::panel);
    g.fillRoundedRectangle (area, corner);
    g.setColour (Colours::panelOutline);
    g.drawRoundedRectangle (area.reduced (0.5f), corner, juce::jmax (1.0f, uiScale * 0.8f));

    area = area.reduced (juce::jmin (6.0f * uiScale, area.getWidth() * 0.08f), area.getHeight() * 0.08f);
    const float h = area.getHeight();

    // Title row (with an optional badge such as "CLIP" on the right).
    auto titleArea = area.removeFromTop (h * 0.36f);
    const auto titleFont = Theme::font (juce::jmin (titleArea.getHeight() * 0.9f, 12.0f * uiScale));

    if (badge.isNotEmpty())
    {
        const auto badgeFont = Theme::font (titleFont.getHeight(), true);
        const float badgeW = juce::GlyphArrangement::getStringWidth (badgeFont, badge) + titleFont.getHeight() * 0.8f;
        auto badgeArea = titleArea.removeFromRight (juce::jmin (badgeW, titleArea.getWidth() * 0.6f));
        g.setColour (badgeColour);
        g.fillRoundedRectangle (badgeArea.reduced (0.0f, titleArea.getHeight() * 0.08f), titleFont.getHeight() * 0.25f);
        g.setColour (Colours::background);
        g.setFont (badgeFont);
        g.drawFittedText (badge, badgeArea.toNearestInt(), juce::Justification::centred, 1, 0.7f);
    }

    g.setColour (Colours::textDim);
    g.setFont (titleFont);
    g.drawFittedText (title, titleArea.toNearestInt(), juce::Justification::centredLeft, 1, 0.8f);

    // Value (big) + unit (smaller). Shrink evenly to fit rather than squashing letters.
    float valueH = juce::jmin (area.getHeight() * 0.85f, 22.0f * uiScale);
    const float gap = valueH * 0.25f;
    const auto measure = [this, gap] (float vh)
    {
        return juce::GlyphArrangement::getStringWidth (Theme::font (vh, true), value)
             + (unit.isEmpty() ? 0.0f : gap + juce::GlyphArrangement::getStringWidth (Theme::font (vh * 0.55f), unit));
    };

    if (const float needed = measure (valueH); needed > area.getWidth() && needed > 0.0f)
        valueH *= area.getWidth() / needed;

    const auto valueFont = Theme::font (valueH, true);
    const auto unitFont  = Theme::font (valueH * 0.55f);
    const float valueW = juce::GlyphArrangement::getStringWidth (valueFont, value);
    const float baseline = area.getCentreY() + valueFont.getAscent() * 0.5f - valueFont.getDescent() * 0.2f;

    g.setColour (valueColour);
    g.setFont (valueFont);
    g.drawSingleLineText (value, juce::roundToInt (area.getX()), juce::roundToInt (baseline));

    if (unit.isNotEmpty())
    {
        g.setColour (valueColour.withMultipliedAlpha (0.75f));
        g.setFont (unitFont);
        g.drawSingleLineText (unit, juce::roundToInt (area.getX() + valueW + gap), juce::roundToInt (baseline));
    }
}

}
