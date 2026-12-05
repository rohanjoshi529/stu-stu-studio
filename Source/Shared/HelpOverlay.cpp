#include "HelpOverlay.h"
#include "Theme.h"

namespace stu
{
//==============================================================================
std::vector<std::pair<juce::String, juce::String>> HelpOverlay::sectionsFor (PluginMode m)
{
    if (m == PluginMode::track)
        return {
            { "What this window is",
              "Track mode: put one Stu-Stu-Studio on every track you want to see. It measures the track and sends "
              "the numbers to the Master (one Stu-Stu-Studio in Master mode on your master bus), which draws your "
              "whole mix in 3D. The audio is not changed at all while Volume is 0 dB and Pan is C." },
            { "Where to put it",
              "Last on the track. In Tracktion Waveform: after the track's Volume & Pan plug-in, so it sees your "
              "fader and pan. In DAWs where plug-ins come before the fader (Ableton Live, FL Studio, Reaper, "
              "Studio One, Bitwig), leave the DAW's fader alone and mix with this plug-in's own Volume and Pan. "
              "Cubase: use a post-fader insert slot. The user guide has the details for each DAW." },
            { "The numbers",
              "Short-term: how loud the track has been over the last 3 seconds, in LUFS (the unit streaming services "
              "use). Peak: the highest level in dBFS; a red CLIP badge means it reached 0 dBFS (click Peak to clear it). "
              "Pan: where it sits, L 100 (left) to R 100 (right). Width: 0 % = mono, 100 % = fully wide." },
            { "Volume and Pan",
              "This plug-in's own fader and pan knob. Drag up/down to change, double-click to reset. The Master can "
              "also set them for you (targets). They are automatable and saved with your project." },
            { "Name, colour, Bus, Channel",
              "The name and colour come from your DAW when it sends them (Waveform does); otherwise click the name to "
              "type one and click the colour chip. Turn on Bus for a submix / folder track that other tracks feed, so "
              "nothing is counted twice. Ch 1-8 must match the Master's channel; use a different channel per open project." },
            { "Window and keys",
              "Drag the bottom-right corner to resize, or use Size. Keys (after clicking in the window): F = fit to "
              "screen, ? = this help. All other keys go to your DAW." },
        };

    return {
        { "What this window is",
          "Master mode: one Stu-Stu-Studio on the master bus. It collects every track that has Stu-Stu-Studio in "
          "Track mode (same channel) and shows your mix as a stage seen from where you listen. The audio passes "
          "through unchanged." },
        { "The 3D stage",
          "Left / right = pan. Front / back = loudness: louder tracks come forward (by default relative to the loudest "
          "track: 0 dB at the front). Each track is a sphere in its colour: bigger = louder, wider = more stereo. It "
          "stands on a column showing its level, with a small mark for its recent peak. A red ring = the track clipped. "
          "Grey and see-through = not responding, bypassed or silent. Wireframe = a bus." },
        { "Moving around",
          "Drag to turn the view, scroll to zoom, double-click a sphere to fly to it, click a sphere (or a row in the "
          "list) to highlight it. Front / Top / Free 3D jump to a view; Top is a flat map with exact numbers, best for "
          "balancing. Keys: 1 Front, 2 Top, 3 Free 3D." },
        { "Targets (T)",
          "Right-click a sphere or a row and choose Set target (or point at a sphere and press T). Drag the see-through "
          "ghost to where you want the track: left/right = pan, front/back = level. The dotted line tells you the exact "
          "change, e.g. \"+2.5 dB, pan R15 -> R30\", and turns green when you are close enough. Apply sends that change to "
          "the track's own Stu-Stu-Studio Volume / Pan (never your DAW's faders); Apply all does every track. In "
          "Waveform you can also just move your track's fader until the line turns green." },
        { "Hold (H)",
          "Averages each track's level and pan over the last 5 s, the last 30 s, or since you reset it, so the picture "
          "stands still long enough to decide. Choose the time with the button next to Hold." },
        { "Pause and slow motion (P)",
          "Pause (P, or the Pause button above the 3D view) freezes the picture and every number on one moment while "
          "the music keeps playing - only the display stops, never the audio or your DAW. A strip appears under the 3D "
          "view with the last minute of your mix (bar numbers when the DAW is playing): drag it to any moment to look at "
          "a single hit or section. Play it back at 1x, 0.5x, 0.25x or 0.1x ([ slower, ] faster) - the spheres move "
          "smoothly even when slowed down. LIVE (L) goes back to real time at once." },
        { "Snapshots (S)",
          "Saves where every track is, with a name (\"Verse\", \"Chorus\"). Tick one in the Snapshots menu to see it as "
          "thin outlines over the live picture, joined to where each track is now." },
        { "Pan crowding and left / right weight",
          "An orange glow on the floor means three or more loud tracks sit at nearly the same pan position (often the "
          "centre): they will fight for space. Bottom left: how your tracks' loudness splits between left and right." },
        { "Mono fold (M)",
          "Shows what each track loses when the mix is played in mono (phones, club systems, some speakers). About 3 dB "
          "is normal for wide or hard-panned sounds; orange = more than 3.5 dB, red = more than 6 dB or a phase problem "
          "(left and right cancel each other)." },
        { "The Master panel (bottom)",
          "Integrated: the loudness of the whole song so far in LUFS (the unit streaming services use), with how far it is from your target (e.g. +3.7 LU = 3.7 dB "
          "too loud). Short-term: the last 3 seconds. True peak: the highest level including between samples; keep it "
          "under the ceiling (usually -1 dBTP). Correlation: +1 = mono, 0 = wide, below 0 = phase trouble. L/R balance: "
          "is one side louder? Coverage: how much of your mix comes from tracks that have Stu-Stu-Studio (it warns if "
          "you forgot some). Reset starts the measurements again." },
        { "Settings tab (side panel)",
          "What decides front / back (loudness, RMS or peak), relative or absolute, how far the stage reaches, the "
          "loudness target, how close counts as on target, Hold's time, trails, Low power (30 frames per second, "
          "no glow, no trails) for slower computers or laptops on battery, how far Pause can go back (up to 5 minutes), "
          "Motion (Fast to Calm: calmer sphere movement that is easier to follow; the numbers stay exact), freezing the "
          "display when the DAW stops, and the screenshot size, footer and folder. The 3D view stops drawing completely while "
          "its window is closed." },
        { "Screenshots (C)",
          "The camera button in the header (or C) saves exactly what you see - the 3D view and everything around it - "
          "as a PNG picture in Pictures\\Stu-Stu-Studio, and copies it so you can paste it straight into a message "
          "(Ctrl+V). The window flashes and \"Saved - click to open folder\" appears at the top; click it to see the "
          "file. In the Settings tab: the size (window resolution, or 2x for sharp sharing), a footer with the name, "
          "date, integrated loudness (LUFS) and true peak, and another folder." },
        { "Keys",
          "After clicking in the window: 1 / 2 / 3 views, T target, H hold, S snapshot, M mono fold, C screenshot, "
          "P pause, L live, [ / ] slower / faster replay, F fit to screen, ? help. Anything else (Space, Ctrl+S, ...) goes to your DAW as usual." },
    };
}

//==============================================================================
struct HelpOverlay::Content final : public juce::Component
{
    std::vector<std::pair<juce::String, juce::String>> sections;
    float uiScale = 1.0f;
    juce::TextLayout layout;

    void build (int width)
    {
        juce::AttributedString text;
        text.setWordWrap (juce::AttributedString::byWord);

        for (size_t i = 0; i < sections.size(); ++i)
        {
            text.append (sections[i].first + "\n", Theme::font (15.0f * uiScale, true), Colours::accent);
            text.append (sections[i].second + (i + 1 < sections.size() ? "\n\n" : "\n"),
                         Theme::font (13.0f * uiScale), Colours::text);
        }

        layout.createLayout (text, (float) juce::jmax (50, width));
        setSize (width, (int) std::ceil (layout.getHeight()) + 8);
    }

    void paint (juce::Graphics& g) override   { layout.draw (g, getLocalBounds().toFloat()); }
};

//==============================================================================
HelpOverlay::HelpOverlay() : content (std::make_unique<Content>())
{
    setVisible (false);
    setWantsKeyboardFocus (true);
    viewport.setViewedComponent (content.get(), false);
    viewport.setScrollBarsShown (true, false);
    addAndMakeVisible (viewport);
    closeButton.onClick = [this] { hide(); };
    closeButton.setTooltip ("Close the help (Escape)");
    addAndMakeVisible (closeButton);
}

HelpOverlay::~HelpOverlay() = default;

void HelpOverlay::show (PluginMode m)
{
    mode = m;
    content->sections = sectionsFor (m);
    setVisible (true);
    toFront (true);
    resized();
    viewport.setViewPosition (0, 0);

    if (onVisibilityChanged)
        onVisibilityChanged (true);
}

void HelpOverlay::hide()
{
    const bool wasVisible = isVisible();
    setVisible (false);

    if (wasVisible && onVisibilityChanged)
        onVisibilityChanged (false);
}

void HelpOverlay::setUiScale (float s)
{
    uiScale = s;
    resized();
    repaint();
}

bool HelpOverlay::keyPressed (const juce::KeyPress& key)
{
    if (key == juce::KeyPress::escapeKey || key.getTextCharacter() == '?' || key == juce::KeyPress::F1Key)
    {
        hide();
        return true;
    }

    return false;
}

void HelpOverlay::resized()
{
    const float s = uiScale;
    const auto bounds = getLocalBounds();
    card = juce::Rectangle<int> (juce::jmin (bounds.getWidth() - juce::roundToInt (16.0f * s), juce::roundToInt (640.0f * s)),
                                 bounds.getHeight() - juce::roundToInt (16.0f * s))
               .withCentre (bounds.getCentre());

    auto inner = card.reduced (juce::roundToInt (16.0f * s), juce::roundToInt (12.0f * s));
    inner.removeFromTop (juce::roundToInt (30.0f * s));   // title
    auto bottom = inner.removeFromBottom (juce::roundToInt (30.0f * s));
    closeButton.setBounds (bottom.removeFromRight (juce::roundToInt (90.0f * s)).reduced (0, juce::roundToInt (2.0f * s)));
    inner.removeFromBottom (juce::roundToInt (6.0f * s));

    viewport.setBounds (inner);
    viewport.setScrollBarThickness (juce::jmax (8, juce::roundToInt (10.0f * s)));
    content->uiScale = s;
    content->build (inner.getWidth() - viewport.getScrollBarThickness() - juce::roundToInt (6.0f * s));
}

void HelpOverlay::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colours::black.withAlpha (0.65f));
    const float s = uiScale;

    g.setColour (Colours::panel);
    g.fillRoundedRectangle (card.toFloat(), 10.0f * s);
    g.setColour (Colours::accent.withAlpha (0.7f));
    g.drawRoundedRectangle (card.toFloat(), 10.0f * s, juce::jmax (1.0f, 1.5f * s));

    auto title = card.reduced (juce::roundToInt (16.0f * s), juce::roundToInt (12.0f * s)).removeFromTop (juce::roundToInt (28.0f * s));
    g.setColour (Colours::text);
    g.setFont (Theme::font (19.0f * s, true));
    g.drawFittedText (mode == PluginMode::master ? "Help: Master mode" : "Help: Track mode", title,
                      juce::Justification::centredLeft, 1);
    g.setColour (Colours::textDim);
    g.setFont (Theme::font (11.5f * s));
    g.drawFittedText ("Hover over anything for a short tip", title, juce::Justification::centredRight, 1);
}
}
