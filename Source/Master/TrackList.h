#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "Shared/Link/LinkReader.h"
#include "Master/Stage/StageModel.h"

namespace stu
{
    /** Master mode's list of connected tracks (the side panel): colour, name, LUFS, peak,
        pan, width and an eye icon to hide the track from the 3D view; Volume / Pan
        settings (drag up/down, double-click resets) when there is room.
        Click a column title to sort. Click a row to highlight that track's sphere.
        Rows of tracks that stopped updating, are bypassed or get no audio are greyed out. */
    class TrackList final : public juce::Component, public juce::TooltipClient
    {
    public:
        TrackList();
        ~TrackList() override;

        /** Called by the Master view ~30x per second with the latest tracks. */
        void setTracks (const std::vector<link::LinkedTrack>& tracks, std::uint64_t now);
        void setHidden (const std::set<stage::TrackId>&);
        void setHighlight (bool hasHighlight, const stage::TrackId&);
        void setUiScale (float s);

        std::function<void (const stage::TrackId&)> onToggleHidden;   // eye icon clicked
        std::function<void (const stage::TrackId&)> onRowClicked;     // row clicked
        std::function<void (const stage::TrackId&)> onRowMenu;        // row right-clicked (target menu)

        void paint (juce::Graphics&) override;
        void resized() override;
        void mouseMove (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        juce::String getTooltip() override;

    private:
        enum class Column { colour, name, loudness, peak, pan, width, eye, volume, panSetting, route };

        struct Rows;   // the scrolling part
        friend struct Rows;

        void layOutColumns();
        void sortTracks();
        void paintRows (juce::Graphics&);
        juce::Rectangle<int> cellBounds (Column, int rowY) const;
        bool columnAt (int x, Column&) const;
        static bool isSortable (Column c)   { return c == Column::name || c == Column::loudness || c == Column::peak
                                                     || c == Column::pan || c == Column::width; }
        static juce::String columnTooltip (Column, bool title);
        static void drawEye (juce::Graphics&, juce::Rectangle<float>, bool open, juce::Colour);

        std::vector<link::LinkedTrack> tracks;
        std::vector<std::pair<Column, juce::Range<int>>> visibleColumns;
        std::unique_ptr<Rows> rows;
        juce::Viewport viewport;
        float uiScale = 1.0f;
        int rowHeight = 26, headerHeight = 24;
        std::uint64_t lastNow = 0;

        bool sorted = false, ascending = true;
        Column sortColumn = Column::name;

        std::set<stage::TrackId> hidden;
        bool hasHighlight = false;
        stage::TrackId highlighted {};

        // While the user drags a value, show what they're setting rather than
        // waiting for the Track to echo it back.
        struct PendingEdit { std::uint8_t id[16] {}; Column column = Column::volume; float value = 0.0f; std::uint64_t untilMs = 0; };
        PendingEdit pending;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TrackList)
    };
}
