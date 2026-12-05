#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "Shared/Link/LinkReader.h"

namespace stu
{
    /** Master mode's live list of connected tracks: one row per track with its numbers.
        Volume and Pan can be dragged up/down (double-click resets); the change is sent
        to that Track, which applies it like a normal knob move.
        Rows of tracks that stopped updating, are bypassed or get no audio are greyed out. */
    class TrackList final : public juce::Component
    {
    public:
        TrackList();
        ~TrackList() override;

        /** Called by the Master view ~30x per second with the latest tracks. */
        void setTracks (const std::vector<link::LinkedTrack>& tracks, std::uint64_t now);
        void setUiScale (float s);

        void paint (juce::Graphics&) override;
        void resized() override;

    private:
        enum class Column { colour, name, route, loudness, peak, pan, width, volume, panSetting };

        struct ColumnInfo
        {
            Column column;
            const char* title;
            float baseWidth;   // at UI scale 1 (0 = takes the remaining space)
            int priority;      // lower = dropped first when there isn't room
        };

        struct Rows;   // the scrolling part
        friend struct Rows;

        void layOutColumns();
        void paintRows (juce::Graphics&);
        juce::Rectangle<int> cellBounds (Column, int rowY) const;
        bool isVisible (Column) const;

        std::vector<link::LinkedTrack> tracks;
        std::vector<std::pair<Column, juce::Range<int>>> visibleColumns;
        std::unique_ptr<Rows> rows;
        juce::Viewport viewport;
        float uiScale = 1.0f;
        int rowHeight = 26, headerHeight = 24;
        std::uint64_t lastNow = 0;

        // While the user drags a value, show what they're setting rather than
        // waiting for the Track to echo it back.
        struct PendingEdit { std::uint8_t id[16] {}; Column column = Column::volume; float value = 0.0f; std::uint64_t untilMs = 0; };
        PendingEdit pending;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TrackList)
    };
}
