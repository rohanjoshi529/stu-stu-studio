#include "ScreenshotFeedback.h"
#include "Theme.h"

namespace stu
{
namespace
{
    constexpr double flashDurationMs = 220.0;
}

//==============================================================================
ScreenshotFlash::ScreenshotFlash()
{
    setInterceptsMouseClicks (false, false);
    setVisible (false);
}

void ScreenshotFlash::start (juce::Rectangle<int> areaToLeaveOut)
{
    leaveOut = areaToLeaveOut;
    startMs = juce::Time::getMillisecondCounterHiRes();
    setVisible (true);
    toFront (false);
    repaint();
    startTimerHz (60);
}

void ScreenshotFlash::timerCallback()
{
    if (juce::Time::getMillisecondCounterHiRes() - startMs >= flashDurationMs)
    {
        stopTimer();
        setVisible (false);
        return;
    }

    repaint();
}

void ScreenshotFlash::paint (juce::Graphics& g)
{
    const double t = (juce::Time::getMillisecondCounterHiRes() - startMs) / flashDurationMs;

    if (t >= 1.0)
        return;

    g.excludeClipRegion (leaveOut);
    g.fillAll (juce::Colours::white.withAlpha (0.55f * (float) (1.0 - t)));
}

//==============================================================================
ScreenshotToast::ScreenshotToast()
{
    setVisible (false);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void ScreenshotToast::show (const juce::String& newText, const juce::File& fileToShow, bool isProblem)
{
    text = newText;
    file = fileToShow;
    problem = isProblem;
    setTooltip (file.existsAsFile() ? "Click to open " + file.getParentDirectory().getFullPathName() : juce::String());
    setMouseCursor (file.existsAsFile() ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
    layOut();
    setVisible (true);
    toFront (false);
    repaint();
    startTimer (showForMs);
}

void ScreenshotToast::hide()
{
    stopTimer();
    setVisible (false);
}

void ScreenshotToast::timerCallback()
{
    if (isMouseOver())
        return;   // keep it while the mouse is on it

    hide();
}

void ScreenshotToast::layOut()
{
    if (area.isEmpty())
        return;

    const int h = juce::jmin (area.getHeight(), juce::roundToInt (30.0f * uiScale));
    const auto font = Theme::font ((float) h * 0.46f, true);
    const int w = juce::jmin (area.getWidth(), juce::GlyphArrangement::getStringWidthInt (font, text) + juce::roundToInt ((float) h * 1.4f));
    setBounds (juce::Rectangle<int> (w, h).withCentre (area.getCentre()));
}

void ScreenshotToast::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat().reduced (0.5f);
    const float radius = r.getHeight() * 0.3f;
    g.setColour (Colours::panel);
    g.fillRoundedRectangle (r, radius);
    g.setColour (problem ? Colours::clip : Colours::accent);
    g.drawRoundedRectangle (r, radius, juce::jmax (1.0f, 1.5f * uiScale));

    g.setColour (Colours::text);
    g.setFont (Theme::font (r.getHeight() * 0.46f, true));
    g.drawFittedText (text, getLocalBounds().reduced (juce::roundToInt (r.getHeight() * 0.5f), 0),
                      juce::Justification::centred, 1, 0.6f);
}

void ScreenshotToast::mouseUp (const juce::MouseEvent& e)
{
    if (! e.mouseWasClicked())
        return;

    if (file.existsAsFile())
        file.revealToUser();   // Windows: opens the folder in File Explorer with the picture selected

    hide();
}
}
