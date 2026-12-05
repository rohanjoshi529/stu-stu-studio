#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "Theme.h"
#include "HeaderBar.h"
#include "AboutOverlay.h"
#include "HelpOverlay.h"
#include "ModeView.h"
#include "WindowSizing.h"

namespace stu
{
    /** The plug-in window for both modes. It owns the header, the About box and
        the mode's body (TrackView or MasterView), and handles all resizing. */
    class StuEditor final : public juce::AudioProcessorEditor,
                            private juce::ChangeListener,
                            private juce::Timer
    {
    public:
        explicit StuEditor (StuProcessor&);
        ~StuEditor() override;

        void paint (juce::Graphics&) override;
        void resized() override;
        bool keyPressed (const juce::KeyPress&) override;

    private:
        void changeListenerCallback (juce::ChangeBroadcaster*) override;
        void timerCallback() override;   // watches for monitor / display-scaling changes

        void chooseMode (PluginMode);
        void syncWithProcessor();
        void buildBodyForMode();
        void resizeWindow (juce::Point<int> requestedSize);
        void updateResizeLimits();
        juce::Point<int> initialSizeFor (PluginMode) const;

        void showSizeMenu();
        void applyScalePreset (float scale);
        void fitToScreen();

        /** Calls a function after a short pause (restarts if called again). */
        struct Debouncer final : juce::Timer
        {
            std::function<void()> action;
            void timerCallback() override   { stopTimer(); if (action) action(); }
        };

        StuProcessor& processor;
        Theme theme;
        juce::SharedResourcePointer<sizing::LastSizeStore> lastSizes;

        PluginMode shownMode;
        HeaderBar header;
        std::unique_ptr<ModeView> body;
        AboutOverlay about;
        HelpOverlay help;
        void toggleHelp();
        void overlayChanged();
        juce::TooltipWindow tooltips { this, 700 };

        juce::Rectangle<int> lastScreenArea;
        Debouncer rememberSize;
        bool settingSizeInternally = false;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StuEditor)
    };
}
