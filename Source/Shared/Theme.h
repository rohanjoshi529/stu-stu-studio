#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace stu
{
    /** Colours used everywhere. */
    namespace Colours
    {
        inline const juce::Colour background   { 0xff10131a };
        inline const juce::Colour header       { 0xff171c26 };
        inline const juce::Colour panel        { 0xff1b2130 };
        inline const juce::Colour panelOutline { 0xff2b3447 };
        inline const juce::Colour text         { 0xffe8ecf4 };
        inline const juce::Colour textDim      { 0xff8b95a8 };
        inline const juce::Colour accent       { 0xff4fd1c5 };   // teal
        inline const juce::Colour accent2      { 0xffff8a5c };   // warm orange
        inline const juce::Colour clip         { 0xffff4d5e };   // red: clipping
    }

    /** Look-and-feel for the whole editor. Everything is drawn as vectors and every
        font size is derived from the component size, so it stays sharp and in
        proportion at any window size or Windows display scaling. */
    class Theme final : public juce::LookAndFeel_V4
    {
    public:
        Theme();

        /** Scale used for pop-up menus (they are separate windows). */
        void setUiScale (float s) noexcept   { uiScale = s; }
        float getUiScale() const noexcept    { return uiScale; }

        juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override;
        juce::Font getComboBoxFont (juce::ComboBox&) override;
        juce::Font getLabelFont (juce::Label&) override;
        juce::Font getPopupMenuFont() override;
        void getIdealPopupMenuItemSize (const juce::String& text, bool isSeparator, int standardMenuItemHeight,
                                        int& idealWidth, int& idealHeight) override;

        void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour& backgroundColour,
                                   bool isMouseOverButton, bool isButtonDown) override;
        /** Tick boxes whose text grows with the window (JUCE's own stops at 15 px). */
        void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool isMouseOverButton, bool isButtonDown) override;
        void drawComboBox (juce::Graphics&, int width, int height, bool isButtonDown,
                           int buttonX, int buttonY, int buttonW, int buttonH, juce::ComboBox&) override;
        void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
        void drawRotarySlider (juce::Graphics&, int x, int y, int width, int height, float sliderPos,
                               float rotaryStartAngle, float rotaryEndAngle, juce::Slider&) override;
        void drawCornerResizer (juce::Graphics&, int w, int h, bool isMouseOver, bool isMouseDragging) override;

        /** Standard font helper: height in pixels, optionally bold. */
        static juce::Font font (float height, bool bold = false);

        /** Draws the Stu-Stu-Studio logo (a small sphere over a stereo field). */
        static void drawLogo (juce::Graphics&, juce::Rectangle<float> area);

    private:
        float uiScale = 1.0f;
    };
}
