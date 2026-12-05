// StuSim: pretends to be up to 24 Track-mode instances, so the Master view can be
// tried and developed without a DAW. Part of Stu-Stu-Studio, designed by R.J.
#include <juce_gui_basics/juce_gui_basics.h>
#include "Shared/Theme.h"
#include "Shared/Branding.h"
#include "SimTracks.h"

namespace stu::sim
{
class SimComponent final : public juce::Component, private juce::Timer
{
public:
    SimComponent() : simulator (link::LinkHub::get())
    {
        setLookAndFeel (&theme);

        for (int ch = 1; ch <= link::numChannels; ++ch)
            channelBox.addItem ("Channel " + juce::String (ch), ch);

        channelBox.setSelectedId (1, juce::dontSendNotification);
        channelBox.onChange = [this] { simulator.setChannel (channelBox.getSelectedId()); };
        addAndMakeVisible (channelBox);

        countSlider.setRange (1, 24, 1);
        countSlider.setValue (24, juce::dontSendNotification);
        countSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 50, 24);
        countSlider.onValueChange = [this] { simulator.setTrackCount ((int) countSlider.getValue()); };
        addAndMakeVisible (countSlider);

        countLabel.setText ("Tracks", juce::dontSendNotification);
        addAndMakeVisible (countLabel);

        runButton.onClick = [this]
        {
            simulator.setRunning (! simulator.isRunning());
            runButton.setButtonText (simulator.isRunning() ? "Stop" : "Start");
        };
        addAndMakeVisible (runButton);

        setSize (480, 300);
        startTimerHz (link::publishRateHz);
    }

    ~SimComponent() override
    {
        stopTimer();
        setLookAndFeel (nullptr);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (Colours::background);
        auto area = getLocalBounds().reduced (16);

        auto header = area.removeFromTop (48);
        Theme::drawLogo (g, header.removeFromLeft (48).toFloat());
        header.removeFromLeft (10);
        g.setColour (Colours::text);
        g.setFont (Theme::font (22.0f, true));
        g.drawText ("StuSim", header.removeFromTop (28), juce::Justification::bottomLeft);
        g.setColour (Colours::textDim);
        g.setFont (Theme::font (13.0f));
        g.drawText (juce::String ("Track simulator for ") + branding::pluginName + "  -  " + branding::designedBy,
                    header, juce::Justification::topLeft);

        g.setColour (Colours::text);
        g.setFont (Theme::font (14.0f));
        g.drawFittedText (statusText, getLocalBounds().reduced (16).removeFromBottom (90),
                          juce::Justification::topLeft, 5, 0.9f);
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced (16);
        area.removeFromTop (64);
        auto row = area.removeFromTop (30);
        channelBox.setBounds (row.removeFromLeft (150));
        row.removeFromLeft (12);
        runButton.setBounds (row.removeFromLeft (90));
        area.removeFromTop (12);
        row = area.removeFromTop (30);
        countLabel.setBounds (row.removeFromLeft (60));
        countSlider.setBounds (row);
    }

private:
    void timerCallback() override
    {
        simulator.tick();

        juce::String text;

        if (! simulator.isRunning())
            text = "Stopped. Click Start to publish the simulated tracks again.";
        else if (simulator.isSharedMemoryAvailable())
            text << "Publishing " << simulator.getTrackCount() << " tracks on channel " << simulator.getChannel()
                 << " via shared memory.\nOpen Stu-Stu-Studio in Master mode on channel "
                 << simulator.getChannel() << " (in a DAW or the Standalone app) to see them.";
        else
            text << "Shared memory is unavailable (" << simulator.getSharedMemoryProblem()
                 << "), so no Master can see these tracks.";

        if (text != statusText)
        {
            statusText = text;
            repaint();
        }
    }

    Theme theme;
    Simulator simulator;
    juce::ComboBox channelBox;
    juce::Slider countSlider { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight };
    juce::Label countLabel;
    juce::TextButton runButton { "Stop" };
    juce::String statusText;
};

class StuSimApplication final : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override       { return "StuSim"; }
    const juce::String getApplicationVersion() override    { return branding::versionString(); }
    bool moreThanOneInstanceAllowed() override             { return true; }

    void initialise (const juce::String&) override
    {
        window = std::make_unique<Window>();
    }

    void shutdown() override   { window.reset(); }
    void systemRequestedQuit() override   { quit(); }

private:
    struct Window final : public juce::DocumentWindow
    {
        Window() : DocumentWindow ("StuSim - Stu-Stu-Studio track simulator", Colours::background, allButtons)
        {
            setUsingNativeTitleBar (true);
            setContentOwned (new SimComponent(), true);
            setResizable (false, false);
            centreWithSize (getWidth(), getHeight());
            setVisible (true);
        }

        void closeButtonPressed() override   { juce::JUCEApplication::getInstance()->systemRequestedQuit(); }
    };

    std::unique_ptr<Window> window;
};
}

START_JUCE_APPLICATION (stu::sim::StuSimApplication)
