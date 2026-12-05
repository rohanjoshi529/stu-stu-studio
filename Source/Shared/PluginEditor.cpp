#include "PluginEditor.h"
#include "Track/TrackView.h"
#include "Master/MasterView.h"

namespace stu
{
namespace
{
    juce::String formatName (juce::AudioProcessor::WrapperType type)
    {
        if (type == juce::AudioProcessor::wrapperType_Undefined)
            return "Plug-in";

        return juce::AudioProcessor::getWrapperTypeDescription (type);
    }

    constexpr int screenCheckIntervalMs = 500;
    constexpr int rememberSizeDelayMs   = 600;
}

//==============================================================================
bool StuEditor::keyPressed (const juce::KeyPress& key)
{
    if (about.isVisible())
        return false;

    if (key == juce::KeyPress::F1Key)
    {
        toggleHelp();
        return true;
    }

    int character = (int) key.getTextCharacter();
    const int code = key.getKeyCode();

    if (character == 0 && code >= 32 && code < 127)
        character = code;

    const auto mods = key.getModifiers();
    const auto shortcut = tools::shortcutFor (character, mods.isCtrlDown(), mods.isAltDown(),
                                              mods.isCommandDown() && ! mods.isCtrlDown(), mods.isShiftDown());

    if (shortcut == tools::Shortcut::none)
        return false;   // not ours: JUCE passes it on to the DAW

    if (shortcut == tools::Shortcut::fitToScreen)
    {
        fitToScreen();
        return true;
    }

    if (shortcut == tools::Shortcut::help)
    {
        toggleHelp();
        return true;
    }

    if (help.isVisible())
        return false;

    return body != nullptr && body->handleShortcut (shortcut);
}

void StuEditor::toggleHelp()
{
    if (help.isVisible())
    {
        help.hide();
        grabKeyboardFocus();
    }
    else
    {
        about.hide();
        help.show (shownMode);
        help.grabKeyboardFocus();
    }
}

void StuEditor::overlayChanged()
{
    if (body != nullptr)
        body->setCoveredByOverlay (about.isVisible() || help.isVisible());
}

//==============================================================================
StuEditor::StuEditor (StuProcessor& p)
    : AudioProcessorEditor (p),
      processor (p),
      shownMode (p.getMode()),
      about (formatName (p.wrapperType))
{
    setLookAndFeel (&theme);

    // Keyboard shortcuts: the window takes the keyboard only when clicked (never by itself),
    // and every key it doesn't use goes straight back to the DAW (see keyPressed).
    setWantsKeyboardFocus (true);

    header.onTitleClicked      = [this] { about.show(); };
    header.onSizeButtonClicked = [this] { showSizeMenu(); };
    header.onModeChosen        = [this] (PluginMode m) { chooseMode (m); };
    header.onChannelChosen     = [this] (int ch) { processor.setChannel (ch); };
    header.setMode (shownMode);
    header.setChannel (processor.getChannel());
    addAndMakeVisible (header);

    buildBodyForMode();
    addChildComponent (about);
    about.onVisibilityChanged = [this] (bool) { overlayChanged(); };
    addChildComponent (help);
    help.onVisibilityChanged = [this] (bool) { overlayChanged(); };
    header.onHelpClicked = [this] { toggleHelp(); };

    rememberSize.action = [this]
    {
        lastSizes->set (shownMode, { getWidth(), getHeight() });
    };

    // Resizable by the host (VST3 resize support) AND by our own corner handle.
    setResizable (true, true);

    const juce::ScopedValueSetter<bool> internal (settingSizeInternally, true);
    const auto size = initialSizeFor (shownMode);
    setSize (size.x, size.y);
    updateResizeLimits();

    processor.addChangeListener (this);
    startTimer (screenCheckIntervalMs);
}

StuEditor::~StuEditor()
{
    juce::PopupMenu::dismissAllActiveMenus();
    processor.removeChangeListener (this);
    stopTimer();

    if (rememberSize.isTimerRunning())
        rememberSize.timerCallback();   // save a pending "last size" now

    body.reset();
    setLookAndFeel (nullptr);
}

//==============================================================================
void StuEditor::paint (juce::Graphics& g)
{
    g.fillAll (Colours::background);
}

void StuEditor::resized()
{
    const juce::Point<int> size { getWidth(), getHeight() };

    if (size.x <= 0 || size.y <= 0)
        return;

    const float s = sizing::uiScaleFor (shownMode, size);
    theme.setUiScale (s);

    auto area = getLocalBounds();
    header.setUiScale (s);
    header.setBounds (area.removeFromTop (HeaderBar::heightFor (shownMode, s)));

    if (body != nullptr)
    {
        body->setUiScale (s);
        body->setBounds (area);
    }

    about.setUiScale (s);
    about.setBounds (getLocalBounds());
    help.setUiScale (s);
    help.setBounds (getLocalBounds());

    // Remember this instance's size in its saved state...
    processor.setSavedEditorSize (shownMode, size);

    // ...and, if the user changed it, as the default for new instances.
    if (! settingSizeInternally)
        rememberSize.startTimer (rememberSizeDelayMs);
}

//==============================================================================
juce::Point<int> StuEditor::initialSizeFor (PluginMode m) const
{
    auto size = processor.getSavedEditorSize (m);

    if (size.x <= 0 || size.y <= 0)
        size = lastSizes->get (m);   // a new instance: use the last size the user chose

    return sizing::clampSize (size, m, sizing::usableScreenArea (*this));
}

void StuEditor::resizeWindow (juce::Point<int> requested)
{
    const auto size = sizing::clampSize (requested, shownMode, sizing::usableScreenArea (*this));
    setSize (size.x, size.y);   // the JUCE VST3 wrapper asks the host to resize its window
}

void StuEditor::updateResizeLimits()
{
    lastScreenArea = sizing::usableScreenArea (*this);
    const auto minSize = sizing::minimumSize (shownMode);

    // Never larger than the screen the window is on.
    setResizeLimits (minSize.x, minSize.y,
                     juce::jmax (minSize.x, lastScreenArea.getWidth()),
                     juce::jmax (minSize.y, lastScreenArea.getHeight()));
}

void StuEditor::timerCallback()
{
    // The window may have moved to another monitor, or the display scaling
    // changed: update the maximum size (and shrink the window if needed).
    if (sizing::usableScreenArea (*this) != lastScreenArea)
        updateResizeLimits();
}

//==============================================================================
void StuEditor::chooseMode (PluginMode m)
{
    processor.setMode (m);
    syncWithProcessor();
}

void StuEditor::changeListenerCallback (juce::ChangeBroadcaster*)
{
    syncWithProcessor();
}

void StuEditor::syncWithProcessor()
{
    const auto mode = processor.getMode();
    header.setMode (mode);
    header.setChannel (processor.getChannel());

    if (mode != shownMode)
    {
        // Each mode has its own window size; switch to the new mode's size.
        shownMode = mode;
        about.hide();
        help.hide();
        buildBodyForMode();

        const juce::ScopedValueSetter<bool> internal (settingSizeInternally, true);
        resizeWindow (initialSizeFor (mode));
        updateResizeLimits();
        resized();
    }
    else
    {
        // A project/preset was loaded while the window is open: use its size.
        const auto saved = processor.getSavedEditorSize (mode);

        if (saved.x > 0 && saved.y > 0 && saved != juce::Point<int> { getWidth(), getHeight() })
        {
            const juce::ScopedValueSetter<bool> internal (settingSizeInternally, true);
            resizeWindow (saved);
        }
    }
}

void StuEditor::buildBodyForMode()
{
    // Delete the old body while it is still inside the window: its OpenGL view must
    // shut down while it can still reach the window (otherwise, on Linux, the window
    // keeps a pointer to the deleted view). Deleting a child also removes it.
    body.reset();

    if (shownMode == PluginMode::master)
        body = std::make_unique<MasterView> (processor);
    else
        body = std::make_unique<TrackView> (processor);

    addAndMakeVisible (*body, 0);   // behind the header's pop-ups and the About box
}

//==============================================================================
void StuEditor::showSizeMenu()
{
    constexpr int fitId = 100;
    const auto def = sizing::defaultSize (shownMode);
    const auto screen = sizing::usableScreenArea (*this);
    const juce::Point<int> current { getWidth(), getHeight() };

    juce::PopupMenu menu;
    menu.setLookAndFeel (&theme);
    menu.addSectionHeader ("Window size");

    int id = 1;
    for (const float scale : sizing::scalePresets)
    {
        const auto target = sizing::clampSize ({ juce::roundToInt ((float) def.x * scale),
                                                 juce::roundToInt ((float) def.y * scale) },
                                               shownMode, screen);
        const bool limited = target.x != juce::roundToInt ((float) def.x * scale)
                          || target.y != juce::roundToInt ((float) def.y * scale);

        juce::String text = juce::String (juce::roundToInt (scale * 100.0f)) + "%";
        if (limited)
            text << "  (limited to " << target.x << " x " << target.y << ")";

        menu.addItem (juce::PopupMenu::Item (text).setID (id++).setTicked (target == current));
    }

    menu.addSeparator();
    menu.addItem (fitId, "Fit to screen");

    juce::Component::SafePointer<StuEditor> safeThis (this);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&header.getSizeButton()),
                        [safeThis] (int result)
                        {
                            if (safeThis == nullptr || result == 0)
                                return;

                            if (result == fitId)
                                safeThis->fitToScreen();
                            else if (result >= 1 && result <= (int) std::size (sizing::scalePresets))
                                safeThis->applyScalePreset (sizing::scalePresets[result - 1]);
                        });
}

void StuEditor::applyScalePreset (float scale)
{
    const auto def = sizing::defaultSize (shownMode);
    resizeWindow ({ juce::roundToInt ((float) def.x * scale), juce::roundToInt ((float) def.y * scale) });
}

void StuEditor::fitToScreen()
{
    updateResizeLimits();
    const auto screen = sizing::usableScreenArea (*this);
    resizeWindow ({ juce::roundToInt ((float) screen.getWidth()  * sizing::fitWidthFraction),
                    juce::roundToInt ((float) screen.getHeight() * sizing::fitHeightFraction) });
}
}
