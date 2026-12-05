#include "HeaderBar.h"
#include "Branding.h"
#include "Theme.h"

namespace stu
{
namespace
{
    constexpr int trackModeId  = 1;
    constexpr int masterModeId = 2;
}

//==============================================================================
HeaderBar::Title::Title()
{
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
    setTooltip ("About Stu-Stu-Studio");
}

void HeaderBar::Title::paint (juce::Graphics& g)
{
    auto area = getLocalBounds().toFloat();
    const float h = area.getHeight();

    Theme::drawLogo (g, area.removeFromLeft (h).reduced (h * 0.08f));
    area.removeFromLeft (h * 0.18f);

    const bool hover = isMouseOver (true);
    auto titleArea = area.removeFromTop (h * 0.56f);

    // Never cut the name short: if the window is narrow, the text gets smaller instead.
    const auto fitted = [&area] (juce::String text, float wanted, bool bold)
    {
        const float w = juce::GlyphArrangement::getStringWidth (Theme::font (wanted, bold), text);
        return w > area.getWidth() - 2.0f ? wanted * juce::jmax (0.3f, (area.getWidth() - 2.0f) / w) : wanted;
    };

    g.setColour (hover ? Colours::accent : Colours::text);
    g.setFont (Theme::font (fitted (branding::pluginName, h * 0.40f, true), true));
    g.drawText (branding::pluginName, titleArea, juce::Justification::bottomLeft, false);

    g.setColour (Colours::textDim);
    g.setFont (Theme::font (fitted (branding::designedBy, h * 0.27f, false)));
    g.drawText (branding::designedBy, area, juce::Justification::topLeft, false);
}

void HeaderBar::Title::mouseUp (const juce::MouseEvent& e)
{
    if (e.mouseWasClicked() && onClick != nullptr)
        onClick();
}

//==============================================================================
HeaderBar::HeaderBar()
{
    title.onClick = [this] { if (onTitleClicked) onTitleClicked(); };
    addAndMakeVisible (title);

    modeBox.addItem ("Track",  trackModeId);
    modeBox.addItem ("Master", masterModeId);
    modeBox.setTooltip ("Track: put one on every track.  Master: put one on the master bus to see the 3D view.");
    modeBox.onChange = [this]
    {
        if (onModeChosen != nullptr)
            onModeChosen (modeBox.getSelectedId() == masterModeId ? PluginMode::master : PluginMode::track);
    };
    addAndMakeVisible (modeBox);

    for (int ch = 1; ch <= 8; ++ch)
        channelBox.addItem ("Ch " + juce::String (ch), ch);

    channelBox.setTooltip ("Link channel (1-8). The Master only shows tracks on its own channel, "
                           "so two open projects can use different channels.");
    channelBox.onChange = [this]
    {
        if (onChannelChosen != nullptr && channelBox.getSelectedId() > 0)
            onChannelChosen (channelBox.getSelectedId());
    };
    addAndMakeVisible (channelBox);

    sizeButton.setTooltip ("Window size: 50% to 300%, or fit to screen. You can also drag the bottom-right corner.");
    sizeButton.onClick = [this] { if (onSizeButtonClicked) onSizeButtonClicked(); };
    addAndMakeVisible (sizeButton);

    cameraButton.setTooltip ("Screenshot (shortcut: C): saves exactly what you see as a PNG in Pictures\\Stu-Stu-Studio "
                             "and copies it, so you can paste it straight into a message. Size, footer and folder: Settings tab.");
    cameraButton.onClick = [this] { if (onScreenshotClicked) onScreenshotClicked(); };
    cameraButton.setWantsKeyboardFocus (false);
    addChildComponent (cameraButton);

    helpButton.setTooltip ("Help: what everything means, in plain language (shortcut: ?)");
    helpButton.onClick = [this] { if (onHelpClicked) onHelpClicked(); };
    helpButton.setWantsKeyboardFocus (false);
    addAndMakeVisible (helpButton);
}

void HeaderBar::CameraButton::paintButton (juce::Graphics& g, bool isOver, bool isDown)
{
    auto& lf = getLookAndFeel();
    lf.drawButtonBackground (g, *this, findColour (juce::TextButton::buttonColourId), isOver, isDown);

    // A small camera: body, lens, viewfinder bump.
    const auto r = getLocalBounds().toFloat();
    const float size = juce::jmin (r.getWidth(), r.getHeight()) * 0.56f;
    const auto body = juce::Rectangle<float> (size, size * 0.68f).withCentre (r.getCentre().translated (0.0f, size * 0.06f));
    const float line = juce::jmax (1.0f, size * 0.09f);
    const auto colour = (isOver ? Colours::accent : Colours::text).withMultipliedAlpha (isEnabled() ? 1.0f : 0.4f);

    juce::Path p;
    p.addRoundedRectangle (body, size * 0.12f);
    p.addRoundedRectangle (juce::Rectangle<float> (size * 0.34f, size * 0.16f)
                               .withCentre ({ body.getCentreX(), body.getY() - size * 0.06f }), size * 0.04f);
    g.setColour (colour);
    g.strokePath (p, juce::PathStrokeType (line));
    g.drawEllipse (juce::Rectangle<float> (size * 0.36f, size * 0.36f).withCentre (body.getCentre()), line);
}

void HeaderBar::setMode (PluginMode m)
{
    mode = m;
    cameraButton.setVisible (m == PluginMode::master);
    resized();
    modeBox.setSelectedId (m == PluginMode::master ? masterModeId : trackModeId, juce::dontSendNotification);
}

void HeaderBar::setChannel (int channel)
{
    channelBox.setSelectedId (juce::jlimit (1, 8, channel), juce::dontSendNotification);
}

void HeaderBar::setUiScale (float s)
{
    uiScale = s;
    resized();
    repaint();
}

int HeaderBar::heightFor (PluginMode m, float s)
{
    return juce::roundToInt ((m == PluginMode::master ? 56.0f : 46.0f) * s);
}

void HeaderBar::paint (juce::Graphics& g)
{
    g.fillAll (Colours::header);
    g.setColour (Colours::panelOutline);
    g.fillRect (getLocalBounds().removeFromBottom (juce::jmax (1, juce::roundToInt (uiScale))));
}

void HeaderBar::resized()
{
    const float s = uiScale;
    auto area = getLocalBounds().reduced (juce::roundToInt (10.0f * s), juce::roundToInt (6.0f * s));
    const int controlH = juce::jmin (area.getHeight(), juce::roundToInt (28.0f * s));
    const int gap = juce::roundToInt (6.0f * s);

    const auto centreV = [&area, controlH] (juce::Rectangle<int> r)
    {
        return r.withSizeKeepingCentre (r.getWidth(), controlH).withY (area.getCentreY() - controlH / 2);
    };

    // The title comes first: in a narrow window the boxes get narrower (down to 70%) before
    // the title text has to shrink.
    const float titleH = (float) area.getHeight();
    const int textW = juce::jmax (juce::GlyphArrangement::getStringWidthInt (Theme::font (titleH * 0.40f, true), "Stu-Stu-Studio"),
                                  juce::GlyphArrangement::getStringWidthInt (Theme::font (titleH * 0.27f), "Designed by R.J."));
    const int titleNeed = juce::roundToInt (titleH * 1.18f) + textW + 4;
    const bool camera = mode == PluginMode::master;
    const float boxesW = (52.0f + 88.0f + 66.0f) * s, fixedW = (float) (controlH + 4 * gap + (camera ? controlH + gap : 0));
    const float squeeze = juce::jlimit (0.7f, 1.0f, ((float) area.getWidth() - fixedW - (float) titleNeed) / boxesW);

    sizeButton.setBounds (centreV (area.removeFromRight (juce::roundToInt (52.0f * s * squeeze))));
    area.removeFromRight (gap);
    helpButton.setBounds (centreV (area.removeFromRight (controlH)));
    area.removeFromRight (gap);

    if (camera)
    {
        cameraButton.setBounds (centreV (area.removeFromRight (controlH)));
        area.removeFromRight (gap);
    }

    modeBox.setBounds (centreV (area.removeFromRight (juce::roundToInt (88.0f * s * squeeze))));
    area.removeFromRight (gap);
    channelBox.setBounds (centreV (area.removeFromRight (juce::roundToInt (66.0f * s * squeeze))));

    area.removeFromRight (gap);

    // Title: as wide as its text needs (so clicks off to the right don't open About).
    title.setBounds (area.withWidth (juce::jmin (area.getWidth(), titleNeed)));
}
}
