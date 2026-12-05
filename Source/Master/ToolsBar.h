#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace stu
{
    /** The row of mixing tools above the 3D stage: Pause (1.2), Hold (and its window), Snapshots,
        Mono fold, Targets, Apply all, and a status message on the right.
        When a snapshot is being named, the row turns into a name box (Enter = save,
        Esc = cancel). It sits next to the stage, never on top of it. */
    class ToolsBar final : public juce::Component, private juce::Timer
    {
    public:
        ToolsBar();
        ~ToolsBar() override;

        struct State
        {
            bool holdOn = false;
            juce::String holdWindowText;   // "5 s"
            bool monoOn = false;
            int targets = 0;               // how many tracks have a target
            int snapshots = 0;
            juce::String overlay;          // compared snapshot ("" = none)
            bool paused = false;           // the display is paused or replaying (not live)
        };

        void setState (const State&);
        void setUiScale (float s);

        /** A short message on the right (fades after a few seconds). */
        void showStatus (const juce::String& text, bool warning = false);

        /** Turns the row into a name box. */
        void askForName (const juce::String& prompt, const juce::String& initial,
                         std::function<void (const juce::String&)> onDone);
        bool isAskingForName() const noexcept   { return naming; }
        void cancelName();

        std::function<void()> onPauseToggled, onHoldToggled, onHoldMenu, onSnapshotMenu, onMonoToggled, onTargetsMenu, onApplyAll;

        juce::Component& getSnapshotButton() noexcept   { return snapshotButton; }
        juce::Component& getTargetsButton() noexcept    { return targetsButton; }
        juce::Component& getHoldMenuButton() noexcept   { return holdWindowButton; }
        juce::Button& getPauseButton() noexcept         { return pauseButton; }

        void paint (juce::Graphics&) override;
        void resized() override;

    private:
        void timerCallback() override;
        void finishName (bool save);

        juce::TextButton pauseButton { "Pause" }, holdButton { "Hold" }, holdWindowButton, snapshotButton { "Snapshots" },
                         monoButton { "Mono fold" }, targetsButton { "Targets" }, applyAllButton { "Apply all" };
        juce::TextEditor nameEditor;
        juce::TextButton saveButton { "Save" }, cancelButton { "Cancel" };
        juce::String namePrompt;
        std::function<void (const juce::String&)> nameDone;
        bool naming = false;

        State state;
        float uiScale = 1.0f;
        juce::String status;
        bool statusWarning = false;
        double statusUntilMs = 0;
        juce::Rectangle<int> statusArea;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ToolsBar)
    };
}
