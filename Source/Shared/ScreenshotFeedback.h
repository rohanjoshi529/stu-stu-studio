#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace stu
{
    /** The short white flash after a screenshot. Covers the window but leaves out the
        3D view's area (the 3D view flashes itself: nothing may be drawn over OpenGL).
        Doesn't take mouse clicks. */
    class ScreenshotFlash final : public juce::Component, private juce::Timer
    {
    public:
        ScreenshotFlash();
        void start (juce::Rectangle<int> areaToLeaveOut);
        void paint (juce::Graphics&) override;

    private:
        void timerCallback() override;
        juce::Rectangle<int> leaveOut;
        double startMs = 0.0;
    };

    /** "Saved – click to open folder": a small message in the header (never over the 3D view)
        that disappears after a few seconds. Clicking it opens the folder with the file selected. */
    class ScreenshotToast final : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
    {
    public:
        ScreenshotToast();
        void show (const juce::String& text, const juce::File& fileToShow, bool isProblem);
        void hide();
        void setUiScale (float s)   { uiScale = s; }
        /** Where the message may go (the header) - it sizes itself to its text inside this. */
        void setArea (juce::Rectangle<int> a)   { area = a; layOut(); }

        juce::String getText() const   { return text; }
        juce::File getFile() const     { return file; }

        void paint (juce::Graphics&) override;
        void mouseUp (const juce::MouseEvent&) override;

        static constexpr int showForMs = 4500;

    private:
        void timerCallback() override;
        void layOut();

        juce::String text;
        juce::File file;
        bool problem = false;
        float uiScale = 1.0f;
        juce::Rectangle<int> area;
    };
}
