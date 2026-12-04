#include "TrackView.h"
#include "Shared/Theme.h"

namespace stu
{
TrackView::TrackView (StuProcessor& p) : processor (p)
{
    setUpKnob (volume, "Volume", ParamIDs::volume, 0.0);
    setUpKnob (pan,    "Pan",    ParamIDs::pan,    0.0);

    volume.slider.setTooltip ("This track's volume (for DAWs where plug-ins come before the fader). "
                              "Leave at 0 dB for no change. Double-click to reset.");
    pan.slider.setTooltip ("This track's pan (stereo balance). Leave at C (centre) for no change. "
                           "Double-click to reset.");
}

void TrackView::setUpKnob (Knob& knob, const juce::String& name, const juce::ParameterID& id, double defaultValue)
{
    knob.name.setText (name, juce::dontSendNotification);
    knob.name.setJustificationType (juce::Justification::centred);
    knob.name.setColour (juce::Label::textColourId, Colours::textDim);
    addAndMakeVisible (knob.name);

    knob.slider.setDoubleClickReturnValue (true, defaultValue);
    addAndMakeVisible (knob.slider);

    knob.attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        processor.getParameters(), id.getParamID(), knob.slider);
}

void TrackView::paint (juce::Graphics& g)
{
    auto area = infoArea.toFloat();
    const float s = uiScale;

    g.setColour (Colours::panel);
    g.fillRoundedRectangle (area, px (8.0f));
    g.setColour (Colours::panelOutline);
    g.drawRoundedRectangle (area, px (8.0f), juce::jmax (1.0f, s));

    area = area.reduced (px (10.0f), px (8.0f));

    g.setColour (Colours::accent);
    g.setFont (Theme::font (px (17.0f), true));
    g.drawFittedText ("Mode: Track", area.removeFromTop (px (24.0f)).toNearestInt(), juce::Justification::centredLeft, 1, 0.8f);

    g.setColour (Colours::text);
    g.setFont (Theme::font (px (12.0f)));
    g.drawFittedText ("Measures this track and shares it with the Master instance.",
                      area.removeFromTop (px (34.0f)).toNearestInt(), juce::Justification::topLeft, 2, 0.85f);

    g.setColour (Colours::textDim);
    g.setFont (Theme::font (px (11.0f)));
    g.drawFittedText ("Waveform: place it after the track's Volume & Pan plug-in.",
                      area.toNearestInt(), juce::Justification::topLeft, 3, 0.85f);
}

void TrackView::layOutKnob (Knob& knob, juce::Rectangle<int> area)
{
    knob.name.setFont (Theme::font (px (12.0f), true));
    knob.name.setBounds (area.removeFromTop (ipx (18.0f)));

    const int textH = ipx (18.0f);
    knob.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false,
                                 juce::jmin (area.getWidth(), ipx (72.0f)), textH);
    knob.slider.setBounds (area);
}

void TrackView::resized()
{
    auto area = getLocalBounds().reduced (ipx (10.0f));
    const int gap = ipx (10.0f);

    // Wide window: info on the left, knobs on the right. Tall window: info on top.
    const bool wide = area.getWidth() >= area.getHeight() * 1.5f;

    juce::Rectangle<int> knobArea;

    if (wide)
    {
        infoArea = area.removeFromLeft (juce::roundToInt ((float) area.getWidth() * 0.44f));
        area.removeFromLeft (gap);
        knobArea = area;
    }
    else
    {
        infoArea = area.removeFromTop (juce::jmin (ipx (110.0f), juce::roundToInt ((float) area.getHeight() * 0.45f)));
        area.removeFromTop (gap);
        knobArea = area;
    }

    // Keep the knobs a sensible size in very large windows.
    const int maxKnobW = ipx (130.0f);
    const int eachW = juce::jmin (maxKnobW, (knobArea.getWidth() - gap) / 2);
    const int eachH = juce::jmin (knobArea.getHeight(), ipx (150.0f));
    auto row = knobArea.withSizeKeepingCentre (eachW * 2 + gap, eachH);

    layOutKnob (volume, row.removeFromLeft (eachW));
    row.removeFromLeft (gap);
    layOutKnob (pan, row);
}
}
