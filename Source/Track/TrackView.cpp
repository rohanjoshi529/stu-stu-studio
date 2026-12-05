#include "TrackView.h"
#include "Shared/Theme.h"
#include "Shared/Format.h"

namespace stu
{
namespace
{
    constexpr int refreshHz = 30;
    const char* const namePlaceholder = "Click to name this track";

}

//==============================================================================
TrackView::TrackView (StuProcessor& p) : processor (p)
{
    setWantsKeyboardFocus (true);   // clicks on the background give the window the keyboard (shortcuts)
    swatch.onClick = [this] { showColourMenu(); };
    addAndMakeVisible (swatch);

    nameLabel.setJustificationType (juce::Justification::centredLeft);
    nameLabel.setMinimumHorizontalScale (0.7f);
    nameLabel.onEditorShow = [this]
    {
        if (auto* editor = nameLabel.getCurrentTextEditor())
        {
            editor->setText (hasName ? nameLabel.getText() : juce::String(), false);
            editor->setInputRestrictions (64);
        }
    };
    nameLabel.onTextChange = [this]
    {
        processor.setUserTrackName (nameLabel.getText() == namePlaceholder ? juce::String() : nameLabel.getText());
        refreshIdentity();
    };
    addAndMakeVisible (nameLabel);
    addAndMakeVisible (linkBadge);

    busButton.setClickingTogglesState (true);
    busButton.setColour (juce::TextButton::buttonOnColourId, Colours::accent2);
    busButton.setColour (juce::TextButton::textColourOnId, Colours::background);
    busButton.setTooltip ("Turn on if this is a bus (a submix or folder track that other tracks feed into). "
                          "The Master then leaves it out of the coverage check, so nothing is counted twice.");
    busButton.onClick = [this] { processor.setBus (busButton.getToggleState()); };
    addAndMakeVisible (busButton);

    setUpKnob (volume, "Volume", ParamIDs::volume, 0.0);
    setUpKnob (pan,    "Pan",    ParamIDs::pan,    0.0);

    volume.slider.setTooltip ("This track's volume, applied before measuring. Leave at 0 dB for no change. "
                              "In Waveform, use the track's own Volume & Pan instead. Double-click to reset.");
    pan.slider.setTooltip ("This track's pan, applied before measuring. Leave at C (centre) for no change. "
                           "Double-click to reset.");

    loudness.setTooltip ("Short-term loudness: the last 3 seconds, in LUFS (EBU R128).");
    peak.setTooltip ("Highest sample level (held 1.5 s). Turns red if the track clipped (0 dBFS or more). "
                     "Click to reset.");
    panReadout.setTooltip ("Where the track sits between left and right, measured from the sound itself.");
    width.setTooltip ("Stereo width: 0% = mono, 100% = fully wide.");
    peak.onClick = [this] { processor.resetPeaksAndClip(); };

    for (auto* r : { &loudness, &peak, &panReadout, &width })
        addAndMakeVisible (*r);

    refreshIdentity();
    refreshMeters (true);
    refreshLinkStatus();
    refreshBus();
    startTimerHz (refreshHz);
}

TrackView::~TrackView()
{
    stopTimer();
}

//==============================================================================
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

void TrackView::timerCallback()
{
    // Hosts that hide (rather than close) the window: do no drawing work at all.
    if (! isShowing())
        return;

    if (processor.getTrackIdentityVersion() != lastIdentityVersion)
        refreshIdentity();

    refreshMeters (false);
    refreshLinkStatus();
    refreshBus();
}

void TrackView::refreshBus()
{
    if (busButton.getToggleState() != processor.isBus())
        busButton.setToggleState (processor.isBus(), juce::dontSendNotification);
}

void TrackView::refreshLinkStatus()
{
    const auto status = processor.getLinkStatus();
    const auto ch = juce::String (processor.getChannel());
    const auto shm = status.sharedMemoryOk ? juce::String ("Shared memory: active.")
                                           : juce::String ("Shared memory: unavailable.");

    if (status.tableFull)
        linkBadge.setStatus ("Link full", Colours::clip,
                             "All 128 track slots on channel " + ch + " are in use. Use another channel.");
    else if (status.masterRoute == link::Route::sameProcess)
        linkBadge.setStatus ("Master (same DAW)", Colours::accent,
                             "Connected to a Master on channel " + ch + " in this DAW. " + shm);
    else if (status.masterRoute == link::Route::sharedMemory)
        linkBadge.setStatus ("Master (shared mem)", Colours::accent2,
                             "Connected to a Master on channel " + ch + " in another process, via shared memory.");
    else
        linkBadge.setStatus ("No Master on Ch " + ch, Colours::textDim.withAlpha (0.6f),
                             "No Master-mode instance found on channel " + ch + ". Add one to the master bus. " + shm);
}

void TrackView::refreshIdentity()
{
    lastIdentityVersion = processor.getTrackIdentityVersion();
    const auto id = processor.getTrackIdentity();

    hasName = id.name.isNotEmpty();
    nameLabel.setText (hasName ? id.name : juce::String (namePlaceholder), juce::dontSendNotification);
    nameLabel.setColour (juce::Label::textColourId, hasName ? Colours::text : Colours::textDim);
    nameLabel.setEditable (! id.nameFromHost, ! id.nameFromHost, false);
    nameLabel.setTooltip (id.nameFromHost ? "Track name (from your DAW)" : "Click to type a name for this track");
    nameLabel.setMouseCursor (id.nameFromHost ? juce::MouseCursor::NormalCursor : juce::MouseCursor::IBeamCursor);

    swatch.setColour (id.colour, id.colourFromHost);
}

void TrackView::refreshMeters (bool force)
{
    const auto& meters = processor.getMeters();

    if (! force && meters.getSequence() == lastMeterSequence)
        return;   // no new measurement: nothing to repaint

    const auto m = meters.read();
    lastMeterSequence = m.sequence;

    loudness.setValue (format::loudness (m.displayShortTermLufs), "LUFS", Colours::text);

    const float heldPeak = juce::jmax (m.peakHoldDb[0], m.peakHoldDb[1]);
    peak.setValue (format::decibels (heldPeak), "dBFS", m.clipped ? Colours::clip : Colours::text,
                   m.clipped ? "CLIP" : "");

    panReadout.setValue (format::pan (m.displayPan), {}, Colours::text);
    width.setValue (format::percent (m.displayWidth), "%", Colours::text);
}

void TrackView::showColourMenu()
{
    int count = 0;
    const auto* entries = TrackPalette::entries (count);
    const auto currentColour = processor.getTrackIdentity().colour;

    juce::PopupMenu menu;
    menu.setLookAndFeel (&getLookAndFeel());
    menu.addSectionHeader ("Track colour");

    for (int i = 0; i < count; ++i)
    {
        const juce::Colour c (entries[i].argb);
        juce::Path chip;
        chip.addRoundedRectangle (0.0f, 0.0f, 16.0f, 16.0f, 4.0f);
        auto drawable = std::make_unique<juce::DrawablePath>();
        drawable->setPath (chip);
        drawable->setFill (c);

        menu.addItem (juce::PopupMenu::Item (entries[i].name)
                          .setID (i + 1)
                          .setImage (std::move (drawable))
                          .setTicked (c == currentColour));
    }

    juce::Component::SafePointer<TrackView> safeThis (this);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&swatch),
                        [safeThis, entries, count] (int result)
                        {
                            if (safeThis == nullptr || result < 1 || result > count)
                                return;

                            safeThis->processor.setUserTrackColour (juce::Colour (entries[result - 1].argb));
                            safeThis->refreshIdentity();
                        });
}

//==============================================================================
void TrackView::paint (juce::Graphics&)
{
    // Everything is drawn by the child components.
}

void TrackView::layOutKnob (Knob& knob, juce::Rectangle<int> area)
{
    const int nameH = juce::jmin (ipx (16.0f), area.getHeight() / 5);
    knob.name.setFont (Theme::font ((float) nameH * 0.8f, true));
    knob.name.setBounds (area.removeFromTop (nameH));

    const int textH = juce::jlimit (10, ipx (18.0f), area.getHeight() / 4);
    knob.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false,
                                 juce::jmin (area.getWidth(), ipx (72.0f)), textH);
    knob.slider.setBounds (area);
}

void TrackView::layOutReadouts (juce::Rectangle<int> area, int columns)
{
    Readout* readouts[] = { &loudness, &peak, &panReadout, &width };
    const int rows = 4 / columns;
    const int gap = juce::jmax (3, ipx (6.0f));
    const int cellW = (area.getWidth()  - gap * (columns - 1)) / columns;
    const int cellH = juce::jmin ((area.getHeight() - gap * (rows - 1)) / rows, ipx (54.0f));
    const int totalH = cellH * rows + gap * (rows - 1);
    area = area.withSizeKeepingCentre (area.getWidth(), totalH);

    for (int i = 0; i < 4; ++i)
    {
        const int col = i % columns, row = i / columns;
        readouts[i]->setUiScale (uiScale);
        readouts[i]->setBounds (area.getX() + col * (cellW + gap), area.getY() + row * (cellH + gap), cellW, cellH);
    }
}

void TrackView::resized()
{
    auto area = getLocalBounds().reduced (ipx (10.0f), ipx (8.0f));
    const int gap = ipx (8.0f);

    // Top: colour chip and name.
    auto nameRow = area.removeFromTop (juce::jmax (18, ipx (26.0f)));
    swatch.setBounds (nameRow.removeFromLeft (nameRow.getHeight()).reduced (nameRow.getHeight() / 8));
    nameRow.removeFromLeft (gap / 2);
    linkBadge.setBounds (nameRow.removeFromRight (juce::jmin (ipx (150.0f), nameRow.getWidth() / 2)));
    nameRow.removeFromRight (gap / 2);
    busButton.setBounds (nameRow.removeFromRight (juce::jmax (30, ipx (40.0f))).reduced (0, nameRow.getHeight() / 10));
    nameRow.removeFromRight (gap / 2);
    nameLabel.setFont (Theme::font ((float) nameRow.getHeight() * 0.68f, true));
    nameLabel.setBounds (nameRow);
    area.removeFromTop (gap);

    const float aspect = (float) area.getWidth() / (float) juce::jmax (1, area.getHeight());

    juce::Rectangle<int> knobArea, readoutArea;
    int columns = 2;

    if (aspect >= 1.3f)
    {
        // Wide: knobs on the left, readouts on the right (one row of four if very wide).
        knobArea = area.removeFromLeft (juce::jmin (ipx (240.0f), (area.getWidth() - gap) / 2));
        area.removeFromLeft (gap);
        readoutArea = area;
        columns = aspect >= 3.6f ? 4 : 2;
    }
    else
    {
        // Tall: knobs on top, readouts right underneath (2 x 2, or 1 column if very
        // narrow), the whole group centred vertically.
        columns = area.getWidth() < ipx (180.0f) ? 1 : 2;
        const int rows = 4 / columns;
        const int knobH = juce::jmin (ipx (150.0f), area.getHeight() / 2);
        const int readoutH = juce::jmin (area.getHeight() - knobH - gap, rows * ipx (54.0f) + (rows - 1) * ipx (6.0f));
        area = area.withSizeKeepingCentre (area.getWidth(), knobH + gap + readoutH);
        knobArea = area.removeFromTop (knobH);
        area.removeFromTop (gap);
        readoutArea = area;
    }

    // Knobs: side by side, kept a sensible size in very large windows.
    const int eachW = juce::jmin (ipx (120.0f), (knobArea.getWidth() - gap) / 2);
    const int eachH = juce::jmin (knobArea.getHeight(), ipx (150.0f));
    auto row = knobArea.withSizeKeepingCentre (eachW * 2 + gap, eachH);
    layOutKnob (volume, row.removeFromLeft (eachW));
    row.removeFromLeft (gap);
    layOutKnob (pan, row);

    layOutReadouts (readoutArea, columns);
}
}
