#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "History.h"

namespace stu
{
    /** The strip under the 3D stage while the display is paused or replaying (never on top of
        the stage): LIVE, play / pause, the speeds (1x, 0.5x, 0.25x, 0.1x) and the timeline of
        the recorded history - the mix's short-term loudness over time, bar numbers when the
        DAW sends them, and a cursor at the moment shown. Drag the timeline to go to a moment.
        Only the display goes back in time: the audio and the DAW are never touched. */
    class ReplayBar final : public juce::Component
    {
    public:
        ReplayBar();
        ~ReplayBar() override;

        /** Called ~30x per second by the Master view while the strip is shown. */
        void update (const history::HistoryRecorder&, const history::ReplayClock&, const juce::String& infoText);
        void setUiScale (float s);

        static int heightFor (float uiScale)   { return juce::roundToInt (62.0f * uiScale); }

        std::function<void()> onLive, onPlayPause;
        std::function<void (int speedIndex)> onSpeed;
        std::function<void (double timeMs)> onSeek;

        /** For tests: the moment at an x position of the timeline (component coordinates). */
        double timeAtX (int x) const;
        juce::Rectangle<int> getTimelineArea() const;

        void resized() override;
        void paint (juce::Graphics&) override;

    private:
        struct Timeline;

        juce::TextButton liveButton { "LIVE" }, playButton;
        std::array<juce::TextButton, history::ReplayClock::speeds.size()> speedButtons;
        std::unique_ptr<Timeline> timeline;
        juce::String info;
        float uiScale = 1.0f;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ReplayBar)
    };
}
