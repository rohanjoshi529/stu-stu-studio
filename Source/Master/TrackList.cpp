#include "TrackList.h"
#include "Shared/Theme.h"
#include "Shared/Format.h"

namespace stu
{
namespace
{
    const std::array<std::tuple<int, const char*, float, int>, 9> columnTable {{
        { 0, "",           14.0f, 100 },
        { 1, "Track",       0.0f, 100 },
        { 2, "Link",       62.0f,  10 },
        { 3, "Short-term", 82.0f,  90 },
        { 4, "Peak",       70.0f,  60 },
        { 5, "Pan",        54.0f,  80 },
        { 6, "Width",      54.0f,  50 },
        { 7, "Volume",     64.0f,  70 },
        { 8, "Pan set",    58.0f,  40 },
    }};

    constexpr float minNameWidth = 110.0f;

    bool sameId (const std::uint8_t* a, const std::uint8_t* b)   { return std::memcmp (a, b, 16) == 0; }
}

//==============================================================================
/** The rows (inside the scrolling viewport). */
struct TrackList::Rows final : public juce::Component
{
    explicit Rows (TrackList& o) : owner (o) {}

    void paint (juce::Graphics& g) override   { owner.paintRows (g); }

    int rowAt (int y) const   { return y / juce::jmax (1, owner.rowHeight); }

    Column columnAt (int x, bool& found) const
    {
        for (const auto& [c, range] : owner.visibleColumns)
            if (range.contains (x)) { found = true; return c; }

        found = false;
        return Column::name;
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        bool found = false;
        const auto c = columnAt (e.x, found);
        const bool editable = found && rowAt (e.y) < (int) owner.tracks.size()
                              && (c == Column::volume || c == Column::panSetting);
        setMouseCursor (editable ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::NormalCursor);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        dragRow = -1;
        bool found = false;
        const auto c = columnAt (e.x, found);
        const int row = rowAt (e.y);

        if (! found || row >= (int) owner.tracks.size() || (c != Column::volume && c != Column::panSetting))
            return;

        dragRow = row;
        dragColumn = c;
        std::memcpy (dragId, owner.tracks[(size_t) row].data.id, 16);
        dragStart = c == Column::volume ? owner.tracks[(size_t) row].data.volumeDb
                                        : owner.tracks[(size_t) row].data.panSetting;
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (dragRow < 0)
            return;

        const float dy = (float) -e.getDistanceFromDragStartY() / owner.uiScale;
        const float fine = e.mods.isShiftDown() ? 0.2f : 1.0f;
        const float value = dragColumn == Column::volume
                              ? juce::jlimit (-60.0f, 12.0f, dragStart + dy * 0.25f * fine)
                              : juce::jlimit (-1.0f, 1.0f, dragStart + dy * 0.01f * fine);
        send (value);
    }

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        mouseDown (e);

        if (dragRow >= 0)
            send (0.0f);   // 0 dB / centre

        dragRow = -1;
    }

    void mouseUp (const juce::MouseEvent&) override   { dragRow = -1; }

    void send (float value)
    {
        for (const auto& t : owner.tracks)
        {
            if (! sameId (t.data.id, dragId))
                continue;

            const float nan = std::numeric_limits<float>::quiet_NaN();
            link::LinkReader::sendCommand (t, dragColumn == Column::volume ? value : nan,
                                              dragColumn == Column::panSetting ? value : nan);

            std::memcpy (owner.pending.id, dragId, 16);
            owner.pending.column = dragColumn;
            owner.pending.value = value;
            owner.pending.untilMs = owner.lastNow + 600;
            repaint();
            return;
        }
    }

    TrackList& owner;
    int dragRow = -1;
    Column dragColumn = Column::volume;
    std::uint8_t dragId[16] {};
    float dragStart = 0.0f;
};

//==============================================================================
TrackList::TrackList() : rows (std::make_unique<Rows> (*this))
{
    viewport.setViewedComponent (rows.get(), false);
    viewport.setScrollBarsShown (true, false);
    addAndMakeVisible (viewport);
}

TrackList::~TrackList() = default;

void TrackList::setUiScale (float s)
{
    uiScale = s;
    resized();
    repaint();
}

void TrackList::setTracks (const std::vector<link::LinkedTrack>& newTracks, std::uint64_t now)
{
    tracks = newTracks;
    lastNow = now;

    // Stable order: by route, then slot (a slot belongs to one track for its whole life).
    std::stable_sort (tracks.begin(), tracks.end(), [] (const auto& a, const auto& b)
    {
        return a.route != b.route ? (int) a.route < (int) b.route : a.slot < b.slot;
    });

    const int contentH = juce::jmax (viewport.getHeight(), rowHeight * (int) tracks.size());

    if (rows->getHeight() != contentH || rows->getWidth() != viewport.getMaximumVisibleWidth())
        rows->setSize (viewport.getMaximumVisibleWidth(), contentH);

    rows->repaint();
}

bool TrackList::isVisible (Column c) const
{
    return std::any_of (visibleColumns.begin(), visibleColumns.end(), [c] (const auto& p) { return p.first == c; });
}

void TrackList::layOutColumns()
{
    visibleColumns.clear();
    const int available = viewport.getMaximumVisibleWidth();
    const int pad = juce::roundToInt (8.0f * uiScale);

    // Drop the lowest-priority columns until everything fits.
    std::vector<int> included;
    for (int i = 0; i < (int) columnTable.size(); ++i)
        included.push_back (i);

    const auto totalFixed = [&]
    {
        float w = minNameWidth * uiScale;
        for (int i : included)
            w += std::get<2> (columnTable[(size_t) i]) * uiScale + (float) pad;
        return w;
    };

    while (totalFixed() > (float) available && included.size() > 2)
    {
        auto lowest = std::min_element (included.begin(), included.end(), [] (int a, int b)
        {
            return std::get<3> (columnTable[(size_t) a]) < std::get<3> (columnTable[(size_t) b]);
        });
        included.erase (lowest);
    }

    const int nameW = juce::jmax (juce::roundToInt (minNameWidth * uiScale),
                                  available - juce::roundToInt (totalFixed() - minNameWidth * uiScale));
    int x = pad;

    for (int i : included)
    {
        const auto& [id, title, baseW, priority] = columnTable[(size_t) i];
        juce::ignoreUnused (title, priority);
        const int w = baseW > 0.0f ? juce::roundToInt (baseW * uiScale) : nameW;
        visibleColumns.push_back ({ (Column) id, { x, x + w } });
        x += w + pad;
    }
}

juce::Rectangle<int> TrackList::cellBounds (Column c, int rowY) const
{
    for (const auto& [col, range] : visibleColumns)
        if (col == c)
            return { range.getStart(), rowY, range.getLength(), rowHeight };

    return {};
}

void TrackList::resized()
{
    rowHeight = juce::roundToInt (26.0f * uiScale);
    headerHeight = juce::roundToInt (24.0f * uiScale);
    viewport.setBounds (getLocalBounds().withTrimmedTop (headerHeight));
    layOutColumns();
    rows->setSize (viewport.getMaximumVisibleWidth(), juce::jmax (viewport.getHeight(), rowHeight * (int) tracks.size()));
}

void TrackList::paint (juce::Graphics& g)
{
    // Column titles.
    g.setColour (Colours::textDim);
    g.setFont (Theme::font (11.0f * uiScale, true));

    for (const auto& [c, range] : visibleColumns)
    {
        const char* title = std::get<1> (columnTable[(size_t) c]);
        g.drawText (juce::String (title).toUpperCase(), range.getStart(), 0, range.getLength(), headerHeight,
                    juce::Justification::centredLeft, true);
    }

    g.setColour (Colours::panelOutline);
    g.fillRect (0, headerHeight - 1, getWidth(), juce::jmax (1, juce::roundToInt (uiScale)));

    if (tracks.empty())
    {
        g.setColour (Colours::textDim);
        g.setFont (Theme::font (13.0f * uiScale));
        g.drawFittedText ("No tracks connected on this channel yet.\n\n"
                          "Add Stu-Stu-Studio to each track (Track mode, same channel), "
                          "or run StuSim to try it without a DAW.",
                          getLocalBounds().withTrimmedTop (headerHeight).reduced (juce::roundToInt (16.0f * uiScale)),
                          juce::Justification::centredTop, 6, 0.9f);
    }
}

void TrackList::paintRows (juce::Graphics& g)
{
    const auto clip = g.getClipBounds();
    const auto font = Theme::font (13.0f * uiScale);
    const auto bold = Theme::font (13.0f * uiScale, true);

    for (int i = 0; i < (int) tracks.size(); ++i)
    {
        const int y = i * rowHeight;

        if (y > clip.getBottom() || y + rowHeight < clip.getY())
            continue;

        const auto& t = tracks[(size_t) i];
        const auto& d = t.data;
        const bool inactive = t.stale || (d.flags & (link::flagBypassed | link::flagNoAudio)) != 0;
        const float alpha = inactive ? 0.38f : 1.0f;

        if (i % 2 == 1)
        {
            g.setColour (Colours::background.withAlpha (0.35f));
            g.fillRect (0, y, rows->getWidth(), rowHeight);
        }

        const auto text = [&] (Column c, const juce::String& s, juce::Colour colour, bool isBold = false)
        {
            if (auto r = cellBounds (c, y); ! r.isEmpty())
            {
                g.setColour (colour.withMultipliedAlpha (alpha));
                g.setFont (isBold ? bold : font);
                g.drawFittedText (s, r, juce::Justification::centredLeft, 1, 0.8f);
            }
        };

        const auto pendingFor = [&] (Column c, float actual)
        {
            return sameId (pending.id, d.id) && pending.column == c && lastNow < pending.untilMs ? pending.value : actual;
        };

        // Colour chip
        if (auto r = cellBounds (Column::colour, y); ! r.isEmpty())
        {
            const auto chip = r.toFloat().withSizeKeepingCentre ((float) r.getWidth(), (float) rowHeight * 0.55f);
            g.setColour ((d.colourARGB != 0 ? juce::Colour (d.colourARGB) : Colours::textDim).withMultipliedAlpha (alpha));
            g.fillRoundedRectangle (chip, chip.getWidth() * 0.25f);
        }

        // Name (+ why it's greyed out)
        juce::String name = d.name[0] != 0 ? juce::String::fromUTF8 (d.name) : juce::String ("(unnamed track)");

        if ((d.flags & link::flagBus) != 0)
            name = "[Bus] " + name;

        if (t.stale)                                 name << "  - not responding";
        else if ((d.flags & link::flagBypassed) != 0) name << "  - bypassed";
        else if ((d.flags & link::flagNoAudio) != 0)  name << "  - no audio";

        text (Column::name, name, Colours::text, true);
        text (Column::route, t.route == link::Route::sameProcess ? "DAW" : "Shared", Colours::textDim);
        text (Column::loudness, format::loudness (d.displayShortTermLufs) + " LUFS", Colours::text);

        const float peak = juce::jmax (d.peakHoldDb[0], d.peakHoldDb[1]);
        const bool clipped = (d.flags & link::flagClipped) != 0;
        text (Column::peak, format::decibels (peak) + (clipped ? " CLIP" : ""), clipped ? Colours::clip : Colours::text);
        text (Column::pan, format::pan (d.displayPan), Colours::text);
        text (Column::width, format::percent (d.displayWidth) + " %", Colours::text);
        text (Column::volume, format::volume (pendingFor (Column::volume, d.volumeDb)) + " dB", Colours::accent);
        text (Column::panSetting, format::pan (pendingFor (Column::panSetting, d.panSetting)), Colours::accent);
    }
}
}
