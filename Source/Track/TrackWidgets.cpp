#include "TrackWidgets.h"
#include "Shared/Theme.h"

namespace stu
{
//==============================================================================
ColourSwatch::ColourSwatch()
{
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void ColourSwatch::setColour (juce::Colour c, bool fromHost)
{
    if (c == colour && fromHost == hostColour)
        return;

    colour = c;
    hostColour = fromHost;
    setMouseCursor (fromHost ? juce::MouseCursor::NormalCursor : juce::MouseCursor::PointingHandCursor);
    setTooltip (fromHost ? "Track colour (from your DAW)" : "Click to choose a track colour");
    repaint();
}

void ColourSwatch::mouseUp (const juce::MouseEvent& e)
{
    if (e.mouseWasClicked() && ! hostColour && onClick != nullptr)
        onClick();
}

void ColourSwatch::paint (juce::Graphics& g)
{
    auto area = getLocalBounds().toFloat().reduced (1.0f);
    const float corner = area.getHeight() * 0.25f;

    if (colour.isTransparent())
    {
        // No colour yet: dashed outline invites a click.
        juce::Path p;
        p.addRoundedRectangle (area, corner);
        juce::Path dashed;
        const float dashes[] = { 3.0f, 3.0f };
        juce::PathStrokeType (1.2f).createDashedStroke (dashed, p, dashes, 2);
        g.setColour (Colours::textDim);
        g.fillPath (dashed);
        return;
    }

    g.setColour (colour);
    g.fillRoundedRectangle (area, corner);
    g.setColour (juce::Colours::white.withAlpha (isMouseOver() && ! hostColour ? 0.7f : 0.2f));
    g.drawRoundedRectangle (area, corner, 1.0f);
}

//==============================================================================
void LinkBadge::setStatus (const juce::String& newText, juce::Colour newDot, const juce::String& tooltip)
{
    if (newText == text && newDot == dot)
        return;

    text = newText;
    dot = newDot;
    setTooltip (tooltip);
    repaint();
}

void LinkBadge::paint (juce::Graphics& g)
{
    auto area = getLocalBounds().toFloat();
    const float h = area.getHeight();
    const float d = h * 0.38f;

    // Text on the right, dot just before it; text is dropped when there's no room.
    const auto font = Theme::font (h * 0.48f);
    const float textW = juce::GlyphArrangement::getStringWidth (font, text);
    const bool showText = textW + d * 2.2f <= area.getWidth();

    auto textArea = showText ? area.removeFromRight (textW + 1.0f) : juce::Rectangle<float>();
    auto dotArea = area.removeFromRight (d * 1.8f).withSizeKeepingCentre (d, d);

    g.setColour (dot);
    g.fillEllipse (dotArea);

    if (showText)
    {
        g.setColour (Colours::textDim);
        g.setFont (font);
        g.drawText (text, textArea, juce::Justification::centredRight, false);
    }
}

//==============================================================================
const TrackPalette::Entry* TrackPalette::entries (int& count)
{
    static const Entry list[] = {
        { "Red",    0xffef4444 }, { "Orange", 0xfff97316 }, { "Amber",  0xfff59e0b },
        { "Yellow", 0xffeab308 }, { "Lime",   0xff84cc16 }, { "Green",  0xff22c55e },
        { "Teal",   0xff14b8a6 }, { "Cyan",   0xff06b6d4 }, { "Blue",   0xff3b82f6 },
        { "Indigo", 0xff6366f1 }, { "Purple", 0xffa855f7 }, { "Pink",   0xffec4899 },
    };

    count = (int) std::size (list);
    return list;
}
}
