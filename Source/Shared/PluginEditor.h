#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "Theme.h"
#include "HeaderBar.h"
#include "AboutOverlay.h"
#include "HelpOverlay.h"
#include "ModeView.h"
#include "WindowSizing.h"
#include "Screenshot.h"
#include "ScreenshotFeedback.h"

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

        //== Screenshots (Master mode: camera button or C) ==========================
        /** Starts a screenshot; returns false if there is none to take (Track mode, or one is
            being taken). The picture is put together on the message thread, then saved and
            prepared for the clipboard on a background thread. */
        bool takeScreenshot();

        /** Tests: called after each screenshot is saved (or failed), on the message thread. */
        std::function<void (const shot::SaveResult&, bool copiedToClipboard)> onScreenshotSaved;
        /** Tests: save here instead of the folder from the settings ("" = use the settings). */
        juce::String screenshotFolderForTests;
        bool lastScreenshotHadOpenGLForTests = false;   // tests: the 3D view came from OpenGL
        const ScreenshotToast& getScreenshotToast() const noexcept   { return toast; }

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

        /** One background thread for saving screenshots, shared by all open windows. */
        struct ScreenshotWorker
        {
            juce::ThreadPool pool { juce::ThreadPoolOptions{}.withThreadName ("Stu-Stu-Studio screenshots").withNumberOfThreads (1) };
        };

        void finishScreenshot (shot::GLPixels stagePixels, int generation);
        void screenshotSaved (const shot::SaveResult&);
        juce::SharedResourcePointer<ScreenshotWorker> screenshotWorker;
        ScreenshotFlash flash;
        ScreenshotToast toast;
        Debouncer screenshotTimeout;
        int screenshotGeneration = 0;
        bool screenshotPending = false;

        juce::Rectangle<int> lastScreenArea;
        Debouncer rememberSize;
        bool settingSizeInternally = false;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StuEditor)
    };
}
