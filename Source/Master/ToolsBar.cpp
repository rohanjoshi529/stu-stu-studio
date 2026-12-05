#include "ToolsBar.h"
#include "Shared/Theme.h"

namespace stu
{
namespace
{
    const juce::String downArrow = juce::String::fromUTF8 (" \xe2\x96\xbe");   // " ▾"
}

ToolsBar::ToolsBar()
{
    for (auto* b : { &pauseButton, &holdButton, &monoButton })
    {
        b->setClickingTogglesState (false);
        b->setColour (juce::TextButton::buttonOnColourId, Colours::accent);
        b->setColour (juce::TextButton::textColourOnId, Colours::background);
    }

    pauseButton.setTooltip ("Pause (P): freeze the 3D view and all numbers on this moment while the music keeps playing. "
                            "Then drag the timeline below the 3D view, or replay in slow motion. LIVE (L) returns to real time. "
                            "Only the display pauses: the audio and your DAW are never touched.");
    holdButton.setTooltip ("Hold (H): average each track's level and pan over a window, so the picture is steady");
    holdWindowButton.setTooltip ("Choose how long Hold averages over");
    snapshotButton.setTooltip ("Snapshots (S saves one): save the layout with a name, show a saved one as ghost outlines");
    monoButton.setTooltip ("Mono fold (M): move each sphere back by what it loses when the mix is summed to mono");
    targetsButton.setTooltip ("Targets (T sets one): where you want tracks; tolerances");
    applyAllButton.setTooltip ("Send every target's change to its track's Stu-Stu-Studio Volume / Pan (never the DAW's faders)");

    pauseButton.onClick      = [this] { if (onPauseToggled) onPauseToggled(); };
    holdButton.onClick       = [this] { if (onHoldToggled) onHoldToggled(); };
    holdWindowButton.onClick = [this] { if (onHoldMenu) onHoldMenu(); };
    snapshotButton.onClick   = [this] { if (onSnapshotMenu) onSnapshotMenu(); };
    monoButton.onClick       = [this] { if (onMonoToggled) onMonoToggled(); };
    targetsButton.onClick    = [this] { if (onTargetsMenu) onTargetsMenu(); };
    applyAllButton.onClick   = [this] { if (onApplyAll) onApplyAll(); };

    for (auto* b : { &pauseButton, &holdButton, &holdWindowButton, &snapshotButton, &monoButton, &targetsButton, &applyAllButton })
    {
        b->setWantsKeyboardFocus (false);
        addAndMakeVisible (*b);
    }

    nameEditor.setInputRestrictions (40);
    nameEditor.setTooltip ("Type a name for this snapshot (for example \"Verse\"), then press Enter. Esc cancels.");
    saveButton.setTooltip ("Save the snapshot (Enter)");
    cancelButton.setTooltip ("Don't save (Esc)");
    nameEditor.setColour (juce::TextEditor::textColourId, Colours::text);
    nameEditor.setColour (juce::TextEditor::backgroundColourId, Colours::background);
    nameEditor.setColour (juce::TextEditor::outlineColourId, Colours::panelOutline);
    nameEditor.setColour (juce::TextEditor::focusedOutlineColourId, Colours::accent);
    nameEditor.setColour (juce::TextEditor::highlightColourId, Colours::accent.withAlpha (0.45f));
    nameEditor.setColour (juce::TextEditor::highlightedTextColourId, juce::Colours::white);
    nameEditor.setColour (juce::CaretComponent::caretColourId, Colours::accent);
    nameEditor.onReturnKey = [this] { finishName (true); };
    nameEditor.onEscapeKey = [this] { finishName (false); };
    saveButton.onClick = [this] { finishName (true); };
    cancelButton.onClick = [this] { finishName (false); };
    addChildComponent (nameEditor);
    addChildComponent (saveButton);
    addChildComponent (cancelButton);

    setState ({});
}

ToolsBar::~ToolsBar()
{
    stopTimer();
}

void ToolsBar::setState (const State& s)
{
    const bool layoutChanged = s.holdWindowText != state.holdWindowText || s.targets != state.targets
                            || s.overlay != state.overlay || holdWindowButton.getButtonText().isEmpty()
                            || s.paused != state.paused;
    state = s;

    pauseButton.setToggleState (s.paused, juce::dontSendNotification);
    holdButton.setToggleState (s.holdOn, juce::dontSendNotification);
    monoButton.setToggleState (s.monoOn, juce::dontSendNotification);
    applyAllButton.setEnabled (s.targets > 0);

    if (layoutChanged)
    {
        holdWindowButton.setButtonText ((s.holdWindowText.isEmpty() ? juce::String ("5 s") : s.holdWindowText) + downArrow);
        snapshotButton.setButtonText ((s.overlay.isEmpty() ? juce::String ("Snapshots") : "Ghosts: " + s.overlay) + downArrow);
        pauseButton.setButtonText (s.paused ? "Paused" : "Pause");
        targetsButton.setButtonText ("Targets" + (s.targets > 0 ? " (" + juce::String (s.targets) + ")" : juce::String()) + downArrow);
        resized();
    }
}

void ToolsBar::setUiScale (float s)
{
    uiScale = s;
    resized();
}

void ToolsBar::showStatus (const juce::String& text, bool warning)
{
    status = text;
    statusWarning = warning;
    statusUntilMs = juce::Time::getMillisecondCounterHiRes() + (warning ? 7000.0 : 4000.0);
    startTimer (250);
    repaint (statusArea);
}

void ToolsBar::timerCallback()
{
    if (juce::Time::getMillisecondCounterHiRes() > statusUntilMs)
    {
        stopTimer();
        status.clear();
        repaint (statusArea);
    }
}

void ToolsBar::askForName (const juce::String& prompt, const juce::String& initial, std::function<void (const juce::String&)> onDone)
{
    namePrompt = prompt;
    nameDone = std::move (onDone);
    naming = true;
    nameEditor.setText (initial, false);
    nameEditor.selectAll();
    resized();
    repaint();
    nameEditor.grabKeyboardFocus();
}

void ToolsBar::cancelName()
{
    if (naming)
        finishName (false);
}

void ToolsBar::finishName (bool save)
{
    if (! naming)
        return;

    naming = false;
    auto done = std::move (nameDone);
    nameDone = nullptr;
    const auto text = nameEditor.getText();
    resized();
    repaint();

    // Give the keyboard back to the plug-in window (not to the DAW), so shortcuts keep working.
    if (auto* parent = getParentComponent())
        parent->grabKeyboardFocus();

    if (save && done)
        done (text);
}

void ToolsBar::resized()
{
    auto area = getLocalBounds().reduced (juce::roundToInt (6.0f * uiScale), juce::roundToInt (3.0f * uiScale));
    const int gap = juce::roundToInt (5.0f * uiScale);
    const auto font = Theme::font ((float) area.getHeight() * 0.48f);

    const auto widthFor = [&] (juce::TextButton& b)
    {
        return juce::roundToInt (juce::GlyphArrangement::getStringWidth (font, b.getButtonText()) + 20.0f * uiScale);
    };

    for (auto* b : { &pauseButton, &holdButton, &holdWindowButton, &snapshotButton, &monoButton, &targetsButton, &applyAllButton })
        b->setVisible (! naming);

    nameEditor.setVisible (naming);
    saveButton.setVisible (naming);
    cancelButton.setVisible (naming);

    if (naming)
    {
        area.removeFromLeft (juce::roundToInt (juce::GlyphArrangement::getStringWidth (Theme::font ((float) area.getHeight() * 0.5f, true),
                                                                                      namePrompt) + 12.0f * uiScale));
        cancelButton.setBounds (area.removeFromRight (widthFor (cancelButton)));
        area.removeFromRight (gap);
        saveButton.setBounds (area.removeFromRight (widthFor (saveButton)));
        area.removeFromRight (gap);
        nameEditor.setFont (Theme::font ((float) area.getHeight() * 0.6f));
        nameEditor.applyFontToAllText (nameEditor.getFont());
        nameEditor.applyColourToAllText (Colours::text);
        nameEditor.setBounds (area.removeFromLeft (juce::jmin (area.getWidth(), juce::roundToInt (320.0f * uiScale))));
        statusArea = {};
        return;
    }

    pauseButton.setBounds (area.removeFromLeft (juce::roundToInt (juce::GlyphArrangement::getStringWidth (font, "Paused") + 20.0f * uiScale)));
    area.removeFromLeft (gap * 2);
    holdButton.setBounds (area.removeFromLeft (widthFor (holdButton)));
    area.removeFromLeft (juce::roundToInt (1.0f * uiScale));
    holdWindowButton.setBounds (area.removeFromLeft (widthFor (holdWindowButton)));
    area.removeFromLeft (gap * 2);

    for (auto* b : { &snapshotButton, &monoButton, &targetsButton, &applyAllButton })
    {
        b->setBounds (area.removeFromLeft (juce::jmin (area.getWidth(), widthFor (*b))));
        area.removeFromLeft (gap);
    }

    statusArea = area.withTrimmedLeft (gap);
}

void ToolsBar::paint (juce::Graphics& g)
{
    g.fillAll (Colours::header);
    g.setColour (Colours::panelOutline);
    g.fillRect (getLocalBounds().removeFromBottom (1));

    if (naming)
    {
        auto r = getLocalBounds().reduced (juce::roundToInt (8.0f * uiScale), 0);
        g.setColour (Colours::text);
        g.setFont (Theme::font ((float) getHeight() * 0.42f, true));
        g.drawText (namePrompt, r, juce::Justification::centredLeft, false);
        return;
    }

    if (status.isNotEmpty() && ! statusArea.isEmpty())
    {
        g.setColour (statusWarning ? Colours::accent2 : Colours::textDim);
        g.setFont (Theme::font ((float) getHeight() * 0.4f, statusWarning));
        g.drawFittedText (status, statusArea, juce::Justification::centredRight, 1, 0.7f);
    }
}
}
