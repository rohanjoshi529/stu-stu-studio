#include "Theme.h"

namespace stu
{
Theme::Theme()
{
    setColourScheme ({ Colours::background,   // windowBackground
                       Colours::panel,        // widgetBackground
                       Colours::header,       // menuBackground
                       Colours::panelOutline, // outline
                       Colours::text,         // defaultText
                       Colours::accent.withAlpha (0.25f), // defaultFill
                       Colours::background,   // highlightedText
                       Colours::accent,       // highlightedFill
                       Colours::text });      // menuText

    setColour (juce::Slider::rotarySliderFillColourId,    Colours::accent);
    setColour (juce::Slider::rotarySliderOutlineColourId, Colours::panelOutline);
    setColour (juce::Slider::thumbColourId,               Colours::text);
    setColour (juce::Slider::textBoxOutlineColourId,      juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxTextColourId,         Colours::text);
    setColour (juce::Label::textColourId,                 Colours::text);
    setColour (juce::ComboBox::backgroundColourId,        Colours::panel);
    setColour (juce::ComboBox::outlineColourId,           Colours::panelOutline);
    setColour (juce::ComboBox::arrowColourId,             Colours::accent);
    setColour (juce::TextButton::buttonColourId,          Colours::panel);
    setColour (juce::TextButton::textColourOffId,         Colours::text);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, Colours::accent.withAlpha (0.85f));
    setColour (juce::PopupMenu::highlightedTextColourId,  Colours::background);
    setColour (juce::TooltipWindow::backgroundColourId,   Colours::header);
    setColour (juce::TooltipWindow::textColourId,         Colours::text);
}

juce::Font Theme::font (float height, bool bold)
{
    return juce::Font (juce::FontOptions (juce::jmax (1.0f, height),
                                          bold ? juce::Font::bold : juce::Font::plain));
}

juce::Font Theme::getTextButtonFont (juce::TextButton&, int buttonHeight)
{
    return font ((float) buttonHeight * 0.48f);
}

juce::Font Theme::getComboBoxFont (juce::ComboBox& box)
{
    return font ((float) box.getHeight() * 0.48f);
}

juce::Font Theme::getLabelFont (juce::Label& label)
{
    // Slider value boxes: size the text to the box.
    if (auto* slider = dynamic_cast<juce::Slider*> (label.getParentComponent()))
    {
        // Bar sliders show their text across the whole bar: keep it at normal text size.
        if (slider->getSliderStyle() == juce::Slider::LinearBar)
            return font ((float) label.getHeight() * 0.5f);

        return font ((float) label.getHeight() * 0.72f);
    }

    return label.getFont();
}

juce::Font Theme::getPopupMenuFont()
{
    return font (15.0f * uiScale);
}

void Theme::getIdealPopupMenuItemSize (const juce::String& text, bool isSeparator, int standardMenuItemHeight,
                                       int& idealWidth, int& idealHeight)
{
    LookAndFeel_V4::getIdealPopupMenuItemSize (text, isSeparator, standardMenuItemHeight, idealWidth, idealHeight);

    if (! isSeparator && standardMenuItemHeight <= 0)
        idealHeight = juce::roundToInt (26.0f * uiScale);
}

void Theme::drawButtonBackground (juce::Graphics& g, juce::Button& button, const juce::Colour& backgroundColour,
                                  bool isMouseOverButton, bool isButtonDown)
{
    auto bounds = button.getLocalBounds().toFloat().reduced (0.5f);
    const float corner = bounds.getHeight() * 0.25f;

    auto fill = backgroundColour;
    if (isButtonDown)            fill = fill.brighter (0.25f);
    else if (isMouseOverButton)  fill = fill.brighter (0.12f);

    g.setColour (fill);
    g.fillRoundedRectangle (bounds, corner);
    g.setColour (isMouseOverButton ? Colours::accent : Colours::panelOutline);
    g.drawRoundedRectangle (bounds, corner, 1.0f);
}

void Theme::drawComboBox (juce::Graphics& g, int width, int height, bool,
                          int, int, int, int, juce::ComboBox& box)
{
    auto bounds = juce::Rectangle<float> (0.0f, 0.0f, (float) width, (float) height).reduced (0.5f);
    const float corner = bounds.getHeight() * 0.25f;

    g.setColour (box.findColour (juce::ComboBox::backgroundColourId).brighter (box.isMouseOver (true) ? 0.1f : 0.0f));
    g.fillRoundedRectangle (bounds, corner);
    g.setColour (box.isMouseOver (true) ? Colours::accent : box.findColour (juce::ComboBox::outlineColourId));
    g.drawRoundedRectangle (bounds, corner, 1.0f);

    // Down arrow, drawn as a vector path.
    const float h = (float) height;
    const float arrowW = h * 0.28f;
    const float cx = (float) width - h * 0.45f;
    const float cy = h * 0.5f;

    juce::Path arrow;
    arrow.startNewSubPath (cx - arrowW * 0.5f, cy - arrowW * 0.25f);
    arrow.lineTo (cx, cy + arrowW * 0.25f);
    arrow.lineTo (cx + arrowW * 0.5f, cy - arrowW * 0.25f);

    g.setColour (box.findColour (juce::ComboBox::arrowColourId).withAlpha (box.isEnabled() ? 1.0f : 0.3f));
    g.strokePath (arrow, juce::PathStrokeType (juce::jmax (1.0f, h * 0.07f), juce::PathStrokeType::curved,
                                               juce::PathStrokeType::rounded));
}

void Theme::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    const int h = box.getHeight();
    label.setBounds (juce::roundToInt (h * 0.15f), 0, box.getWidth() - juce::roundToInt (h * 0.85f), h);
    label.setFont (getComboBoxFont (box));
}

void Theme::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height, float sliderPos,
                              float rotaryStartAngle, float rotaryEndAngle, juce::Slider& slider)
{
    auto bounds = juce::Rectangle<int> (x, y, width, height).toFloat();
    const float radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const float lineW = juce::jmax (1.5f, radius * 0.14f);
    const float arcRadius = radius - lineW * 0.5f;
    const auto centre = bounds.getCentre();

    juce::Path background;
    background.addCentredArc (centre.x, centre.y, arcRadius, arcRadius, 0.0f,
                              rotaryStartAngle, rotaryEndAngle, true);
    g.setColour (slider.findColour (juce::Slider::rotarySliderOutlineColourId));
    g.strokePath (background, juce::PathStrokeType (lineW, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // Bipolar sliders (like Pan) fill from the middle; others from the start.
    const bool bipolar = slider.getMinimum() < 0.0 && slider.getMaximum() > 0.0
                         && std::abs (slider.getMinimum() + slider.getMaximum()) < 1.0e-6;
    const float fromAngle = bipolar ? (rotaryStartAngle + rotaryEndAngle) * 0.5f : rotaryStartAngle;
    const float toAngle = rotaryStartAngle + sliderPos * (rotaryEndAngle - rotaryStartAngle);

    if (std::abs (toAngle - fromAngle) > 0.001f)
    {
        juce::Path value;
        value.addCentredArc (centre.x, centre.y, arcRadius, arcRadius, 0.0f,
                             juce::jmin (fromAngle, toAngle), juce::jmax (fromAngle, toAngle), true);
        g.setColour (slider.findColour (juce::Slider::rotarySliderFillColourId));
        g.strokePath (value, juce::PathStrokeType (lineW, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // Pointer.
    const float pointerLength = arcRadius * 0.62f;
    const juce::Point<float> tip (centre.x + pointerLength * std::sin (toAngle),
                                  centre.y - pointerLength * std::cos (toAngle));
    g.setColour (slider.findColour (juce::Slider::thumbColourId));
    g.drawLine ({ centre, tip }, juce::jmax (1.5f, lineW * 0.7f));
    g.fillEllipse (juce::Rectangle<float> (lineW * 1.2f, lineW * 1.2f).withCentre (centre));
}

void Theme::drawCornerResizer (juce::Graphics& g, int w, int h, bool isMouseOver, bool isMouseDragging)
{
    const float size = (float) juce::jmin (w, h);
    g.setColour ((isMouseOver || isMouseDragging) ? Colours::accent : Colours::textDim.withAlpha (0.6f));

    for (float i = 0.3f; i < 1.0f; i += 0.3f)
        g.drawLine ((float) w - size * i, (float) h, (float) w, (float) h - size * i, juce::jmax (1.0f, size * 0.08f));
}

void Theme::drawLogo (juce::Graphics& g, juce::Rectangle<float> area)
{
    area = area.withSizeKeepingCentre (juce::jmin (area.getWidth(), area.getHeight()),
                                       juce::jmin (area.getWidth(), area.getHeight()));
    const float s = area.getWidth();

    // Stereo "floor" (an ellipse seen in perspective).
    auto floor = juce::Rectangle<float> (s * 0.92f, s * 0.34f).withCentre ({ area.getCentreX(), area.getY() + s * 0.74f });
    g.setColour (Colours::accent.withAlpha (0.35f));
    g.drawEllipse (floor, juce::jmax (1.0f, s * 0.05f));

    // Sphere with a soft highlight.
    auto sphere = juce::Rectangle<float> (s * 0.56f, s * 0.56f).withCentre ({ area.getCentreX(), area.getY() + s * 0.40f });
    juce::ColourGradient grad (Colours::accent2.brighter (0.5f), sphere.getX() + sphere.getWidth() * 0.3f, sphere.getY() + sphere.getHeight() * 0.25f,
                               Colours::accent2.darker (0.6f), sphere.getRight(), sphere.getBottom(), true);
    g.setGradientFill (grad);
    g.fillEllipse (sphere);

    // Level column.
    g.setColour (Colours::accent);
    g.fillRoundedRectangle (juce::Rectangle<float> (s * 0.06f, s * 0.36f)
                                .withCentre ({ area.getCentreX(), area.getY() + s * 0.74f - s * 0.18f })
                                .withY (sphere.getBottom() - s * 0.02f)
                                .withHeight (floor.getCentreY() - sphere.getBottom() + s * 0.02f),
                            s * 0.03f);
}

void Theme::drawToggleButton (juce::Graphics& g, juce::ToggleButton& button, bool isMouseOverButton, bool isButtonDown)
{
    const float h = (float) button.getHeight();
    const float fontSize = h * 0.52f;
    const float tick = fontSize * 1.15f;

    drawTickBox (g, button, h * 0.12f, (h - tick) * 0.5f, tick, tick,
                 button.getToggleState(), button.isEnabled(), isMouseOverButton, isButtonDown);

    g.setColour (button.findColour (juce::ToggleButton::textColourId).withMultipliedAlpha (button.isEnabled() ? 1.0f : 0.5f));
    g.setFont (font (fontSize));
    g.drawFittedText (button.getButtonText(),
                      button.getLocalBounds().withTrimmedLeft (juce::roundToInt (tick + h * 0.35f)).withTrimmedRight (2),
                      juce::Justification::centredLeft, 2, 0.8f);
}
}
