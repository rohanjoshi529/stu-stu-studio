#include "MasterView.h"
#include "Shared/Theme.h"

namespace stu
{
MasterView::MasterView (StuProcessor& p) : processor (p)
{
    juce::ignoreUnused (processor);   // the 3D view will read the collected track data from here
}

void MasterView::resized()
{
    auto area = getLocalBounds().reduced (ipx (12.0f));
    const int gap = ipx (12.0f);

    if (area.getWidth() >= area.getHeight() * 1.25f)
    {
        // Wide: 3D view on the left with the mix meter under it, track list on the right.
        tracksArea = area.removeFromRight (juce::jlimit (ipx (200.0f), ipx (420.0f),
                                                         juce::roundToInt ((float) area.getWidth() * 0.27f)));
        area.removeFromRight (gap);
        mixArea = area.removeFromBottom (juce::jlimit (ipx (70.0f), ipx (160.0f),
                                                       juce::roundToInt ((float) area.getHeight() * 0.18f)));
        area.removeFromBottom (gap);
        stageArea = area;
    }
    else
    {
        // Tall: 3D view on top, track list and mix meter side by side underneath.
        auto bottom = area.removeFromBottom (juce::roundToInt ((float) area.getHeight() * 0.34f));
        area.removeFromBottom (gap);
        stageArea = area;
        mixArea = bottom.removeFromRight (juce::roundToInt ((float) bottom.getWidth() * 0.4f));
        bottom.removeFromRight (gap);
        tracksArea = bottom;
    }
}

void MasterView::drawPanel (juce::Graphics& g, juce::Rectangle<int> r, const juce::String& title) const
{
    auto area = r.toFloat();
    g.setColour (Colours::panel);
    g.fillRoundedRectangle (area, px (10.0f));
    g.setColour (Colours::panelOutline);
    g.drawRoundedRectangle (area, px (10.0f), juce::jmax (1.0f, uiScale));

    g.setColour (Colours::textDim);
    g.setFont (Theme::font (px (12.0f), true));
    g.drawText (title.toUpperCase(), area.reduced (px (12.0f), px (8.0f)).removeFromTop (px (16.0f)),
                juce::Justification::centredLeft);
}

void MasterView::drawStagePlaceholder (juce::Graphics& g, juce::Rectangle<float> area) const
{
    // A perspective "floor" grid: left/right = pan, front/back = loudness.
    const float horizon = area.getY() + area.getHeight() * 0.30f;
    const float bottom  = area.getBottom();
    const float cx      = area.getCentreX();
    const float nearHalf = area.getWidth() * 0.48f;
    const float farHalf  = area.getWidth() * 0.16f;

    g.setColour (Colours::accent.withAlpha (0.18f));
    const float lineW = juce::jmax (1.0f, uiScale);

    for (int i = -4; i <= 4; ++i)
    {
        const float t = (float) i / 4.0f;
        g.drawLine (cx + t * farHalf, horizon, cx + t * nearHalf, bottom, lineW);
    }

    for (int i = 0; i <= 6; ++i)
    {
        const float t = std::pow ((float) i / 6.0f, 1.6f);
        const float y = horizon + t * (bottom - horizon);
        const float half = farHalf + t * (nearHalf - farHalf);
        g.drawLine (cx - half, y, cx + half, y, lineW);
    }

    auto text = area.withTrimmedTop (area.getHeight() * 0.36f);

    // A soft backdrop so the text reads clearly over the grid.
    g.setColour (Colours::panel.withAlpha (0.88f));
    g.fillRoundedRectangle (text.withHeight (px (100.0f)).reduced (area.getWidth() * 0.12f, 0.0f)
                                .translated (0.0f, -px (4.0f)), px (10.0f));

    g.setColour (Colours::accent);
    g.setFont (Theme::font (px (22.0f), true));
    g.drawFittedText ("Mode: Master", text.removeFromTop (px (32.0f)).toNearestInt(), juce::Justification::centred, 1);

    g.setColour (Colours::text);
    g.setFont (Theme::font (px (14.0f)));
    g.drawFittedText ("The 3D mix view will appear here.", text.removeFromTop (px (24.0f)).toNearestInt(),
                      juce::Justification::centred, 1);

    g.setColour (Colours::textDim);
    g.setFont (Theme::font (px (12.0f)));
    g.drawFittedText ("Left/right = pan   |   closer = louder   |   sphere size = loudness   |   "
                      "column = dB   |   sphere width = stereo width",
                      text.removeFromTop (px (40.0f)).reduced (px (10.0f), 0).toNearestInt(),
                      juce::Justification::centredTop, 2, 0.8f);
}

void MasterView::paint (juce::Graphics& g)
{
    drawPanel (g, stageArea, "3D mix view");
    drawStagePlaceholder (g, stageArea.toFloat().reduced (px (14.0f), px (30.0f)));

    drawPanel (g, tracksArea, "Tracks");
    g.setColour (Colours::textDim);
    g.setFont (Theme::font (px (12.0f)));
    g.drawFittedText ("No tracks yet.\n\nAdd Stu-Stu-Studio to each track and set it to Track mode.",
                      tracksArea.reduced (ipx (12.0f)).withTrimmedTop (ipx (28.0f)),
                      juce::Justification::topLeft, 6, 0.85f);

    drawPanel (g, mixArea, "Full mix");
    g.setColour (Colours::textDim);
    g.setFont (Theme::font (px (12.0f)));
    g.drawFittedText ("dB and LUFS of the whole mix will show here.",
                      mixArea.reduced (ipx (12.0f)).withTrimmedTop (ipx (24.0f)),
                      juce::Justification::topLeft, 3, 0.85f);
}
}
