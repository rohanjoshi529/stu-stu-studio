#include "TrackList.h"
#include "Shared/Theme.h"
#include "Shared/Format.h"

namespace stu
{
namespace
{
    struct ColumnInfo { int id; const char* title; float width; int priority; };

    // Widths at UI scale 1 (0 = takes the remaining space). Lower priority = dropped first when narrow.
    const std::array<ColumnInfo, 10> columnTable {{
        { 0, "",          12.0f, 100 },
        { 1, "Track",      0.0f, 100 },
        { 2, "LUFS",      50.0f,  90 },
        { 3, "Peak",      46.0f,  60 },
        { 4, "Pan",       44.0f,  80 },
        { 5, "Width",     44.0f,  50 },
        { 6, "",          22.0f,  95 },
        { 7, "Volume",    56.0f,  30 },
        { 8, "Pan set",   52.0f,  20 },
        { 9, "Link",      50.0f,  10 },
    }};

    constexpr float minNameWidth = 90.0f;

    bool sameId (const std::uint8_t* a, const std::uint8_t* b)   { return std::memcmp (a, b, 16) == 0; }
}

//==============================================================================
/** The rows (inside the scrolling viewport). */
struct TrackList::Rows final : public juce::Component, public juce::TooltipClient
{
    explicit Rows (TrackList& o) : owner (o) {}

    juce::String getTooltip() override
    {
        const auto p = getMouseXYRelative();
        Column c;

        if (rowAt (p.y) >= (int) owner.tracks.size() || ! owner.columnAt (p.x, c))
            return {};

        return columnTooltip (c, false);
    }

    void paint (juce::Graphics& g) override   { owner.paintRows (g); }

    int rowAt (int y) const   { return y / juce::jmax (1, owner.rowHeight); }

    void mouseMove (const juce::MouseEvent& e) override
    {
        Column c;
        const bool onRow = rowAt (e.y) < (int) owner.tracks.size() && owner.columnAt (e.x, c);
        const bool editable = onRow && (c == Column::volume || c == Column::panSetting);
        setMouseCursor (editable ? juce::MouseCursor::UpDownResizeCursor
                                 : (onRow ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor));
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        dragRow = -1;
        Column c;
        const int row = rowAt (e.y);

        if (e.mods.isPopupMenu())
        {
            if (row < (int) owner.tracks.size() && owner.onRowMenu)
                owner.onRowMenu (stage::toTrackId (owner.tracks[(size_t) row].data.id));
            return;
        }

        if (! owner.columnAt (e.x, c) || row >= (int) owner.tracks.size() || (c != Column::volume && c != Column::panSetting))
            return;

        dragRow = row;
        dragColumn = c;
        std::memcpy (dragId, owner.tracks[(size_t) row].data.id, 16);
        dragStart = c == Column::volume ? owner.tracks[(size_t) row].data.volumeDb
                                        : owner.tracks[(size_t) row].data.panSetting;
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (dragRow < 0 || e.getDistanceFromDragStart() < 2)
            return;

        const float dy = (float) -e.getDistanceFromDragStartY() / owner.uiScale;
        const float fine = e.mods.isShiftDown() ? 0.2f : 1.0f;
        const float value = dragColumn == Column::volume
                              ? juce::jlimit (-60.0f, 12.0f, dragStart + dy * 0.25f * fine)
                              : juce::jlimit (-1.0f, 1.0f, dragStart + dy * 0.01f * fine);
        send (value);
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        const bool wasDrag = dragRow >= 0;
        dragRow = -1;

        if (wasDrag || ! e.mouseWasClicked() || e.getNumberOfClicks() > 1 || e.mods.isPopupMenu())
            return;

        Column c;
        const int row = rowAt (e.y);

        if (! owner.columnAt (e.x, c) || row >= (int) owner.tracks.size())
            return;

        const auto id = stage::toTrackId (owner.tracks[(size_t) row].data.id);

        if (c == Column::eye)
        {
            if (owner.onToggleHidden) owner.onToggleHidden (id);
        }
        else if (owner.onRowClicked)
        {
            owner.onRowClicked (id);
        }
    }

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        mouseDown (e);

        if (dragRow >= 0)
            send (0.0f);   // 0 dB / centre

        dragRow = -1;
    }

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

void TrackList::setHidden (const std::set<stage::TrackId>& h)
{
    if (h != hidden)
    {
        hidden = h;
        rows->repaint();
    }
}

void TrackList::setHighlight (bool has, const stage::TrackId& id)
{
    if (has != hasHighlight || (has && id != highlighted))
    {
        hasHighlight = has;
        highlighted = id;
        rows->repaint();
    }
}

void TrackList::setTracks (const std::vector<link::LinkedTrack>& newTracks, std::uint64_t now)
{
    tracks = newTracks;
    lastNow = now;
    sortTracks();

    const int contentH = juce::jmax (viewport.getHeight(), rowHeight * (int) tracks.size());

    if (rows->getHeight() != contentH || rows->getWidth() != viewport.getMaximumVisibleWidth())
        rows->setSize (viewport.getMaximumVisibleWidth(), contentH);

    rows->repaint();
}

void TrackList::sortTracks()
{
    // Default: a stable order (by route, then slot: a slot belongs to one track for its whole life).
    std::stable_sort (tracks.begin(), tracks.end(), [] (const auto& a, const auto& b)
    {
        return a.route != b.route ? (int) a.route < (int) b.route : a.slot < b.slot;
    });

    if (! sorted)
        return;

    const auto key = [this] (const link::LinkedTrack& t) -> float
    {
        if (sortColumn == Column::loudness) return t.data.displayShortTermLufs;
        if (sortColumn == Column::peak)     return juce::jmax (t.data.peakHoldDb[0], t.data.peakHoldDb[1]);
        if (sortColumn == Column::pan)      return t.data.displayPan;
        if (sortColumn == Column::width)    return t.data.displayWidth;
        return 0.0f;
    };

    std::stable_sort (tracks.begin(), tracks.end(), [&] (const auto& a, const auto& b)
    {
        if (sortColumn == Column::name)
        {
            const int c = juce::String::fromUTF8 (a.data.name).compareNatural (juce::String::fromUTF8 (b.data.name));
            return ascending ? c < 0 : c > 0;
        }

        return ascending ? key (a) < key (b) : key (a) > key (b);
    });
}

juce::String TrackList::columnTooltip (Column c, bool title)
{
    juce::String text;

    switch (c)
    {
        case Column::colour:     text = "The track's colour (from your DAW, or picked in the track's own window)."; break;
        case Column::name:       text = "The track's name. Click a row to highlight its sphere; right-click to set a target."; break;
        case Column::loudness:   text = "Short-term loudness (LUFS, last 3 seconds): how loud the track sounds."; break;
        case Column::peak:       text = "Highest sample level recently (dBFS). 0 or above = clipping."; break;
        case Column::pan:        text = "Where the track sits left/right, measured from its sound (L100 .. C .. R100)."; break;
        case Column::width:      text = "Stereo width: 0% = a single point (mono), 100% = fully spread."; break;
        case Column::eye:        text = "Click the eye to hide or show this track in the 3D view (saved with the project)."; break;
        case Column::volume:     text = "Volume of the Stu-Stu-Studio plug-in on that track. Drag up/down to change it "
                                        "(Shift = fine), double-click for 0 dB."; break;
        case Column::panSetting: text = "Pan of the Stu-Stu-Studio plug-in on that track. Drag up/down to change it "
                                        "(Shift = fine), double-click for centre."; break;
        case Column::route:      text = "How the track reaches this Master: 'same DAW' or 'shared memory' (another program)."; break;
    }

    if (title && isSortable (c))
        text << " Click the title to sort.";

    return text;
}

juce::String TrackList::getTooltip()
{
    Column c;
    const auto p = getMouseXYRelative();
    return p.y < headerHeight && columnAt (p.x, c) ? columnTooltip (c, true) : juce::String();
}

bool TrackList::columnAt (int x, Column& column) const
{
    for (const auto& [c, range] : visibleColumns)
        if (range.contains (x)) { column = c; return true; }

    return false;
}

void TrackList::layOutColumns()
{
    visibleColumns.clear();
    const int available = viewport.getMaximumVisibleWidth();
    const int pad = juce::roundToInt (6.0f * uiScale);

    // Drop the lowest-priority columns until everything fits.
    std::vector<int> included;
    for (int i = 0; i < (int) columnTable.size(); ++i)
        included.push_back (i);

    const auto totalFixed = [&]
    {
        float w = minNameWidth * uiScale;
        for (int i : included)
            w += columnTable[(size_t) i].width * uiScale + (float) pad;
        return w;
    };

    while (totalFixed() > (float) available && included.size() > 2)
    {
        auto lowest = std::min_element (included.begin(), included.end(), [] (int a, int b)
        {
            return columnTable[(size_t) a].priority < columnTable[(size_t) b].priority;
        });
        included.erase (lowest);
    }

    const int nameW = juce::jmax (juce::roundToInt (minNameWidth * uiScale),
                                  available - juce::roundToInt (totalFixed() - minNameWidth * uiScale));
    int x = pad;

    for (int i : included)
    {
        const auto& info = columnTable[(size_t) i];
        const int w = info.width > 0.0f ? juce::roundToInt (info.width * uiScale) : nameW;
        visibleColumns.push_back ({ (Column) info.id, { x, x + w } });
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
    rowHeight = juce::roundToInt (24.0f * uiScale);
    headerHeight = juce::roundToInt (22.0f * uiScale);
    viewport.setBounds (getLocalBounds().withTrimmedTop (headerHeight));
    viewport.setScrollBarThickness (juce::jmax (6, juce::roundToInt (8.0f * uiScale)));
    layOutColumns();
    rows->setSize (viewport.getMaximumVisibleWidth(), juce::jmax (viewport.getHeight(), rowHeight * (int) tracks.size()));
}

//==============================================================================
void TrackList::mouseMove (const juce::MouseEvent& e)
{
    Column c;
    setMouseCursor (e.y < headerHeight && columnAt (e.x, c) && isSortable (c) ? juce::MouseCursor::PointingHandCursor
                                                                             : juce::MouseCursor::NormalCursor);
}

void TrackList::mouseUp (const juce::MouseEvent& e)
{
    Column c;

    if (e.y >= headerHeight || ! e.mouseWasClicked() || ! columnAt (e.x, c) || ! isSortable (c))
        return;

    // Click: sort by this column; again: reverse; a third time: back to the normal order.
    if (! sorted || sortColumn != c)
    {
        sorted = true;
        sortColumn = c;
        ascending = c == Column::name || c == Column::pan;
    }
    else if (ascending == (c == Column::name || c == Column::pan))
    {
        ascending = ! ascending;
    }
    else
    {
        sorted = false;
    }

    sortTracks();
    repaint();
    rows->repaint();
}

void TrackList::drawEye (juce::Graphics& g, juce::Rectangle<float> r, bool open, juce::Colour colour)
{
    r = r.withSizeKeepingCentre (juce::jmin (r.getWidth(), r.getHeight() * 1.5f), r.getHeight() * 0.62f);
    juce::Path eye;
    eye.startNewSubPath (r.getX(), r.getCentreY());
    eye.quadraticTo (r.getCentreX(), r.getY() - r.getHeight() * 0.45f, r.getRight(), r.getCentreY());
    eye.quadraticTo (r.getCentreX(), r.getBottom() + r.getHeight() * 0.45f, r.getX(), r.getCentreY());
    eye.closeSubPath();

    const float stroke = juce::jmax (1.0f, r.getHeight() * 0.13f);
    g.setColour (colour);
    g.strokePath (eye, juce::PathStrokeType (stroke));

    if (open)
    {
        const float d = r.getHeight() * 0.55f;
        g.fillEllipse (juce::Rectangle<float> (d, d).withCentre (r.getCentre()));
    }
    else
    {
        g.drawLine (r.getX(), r.getBottom() + stroke, r.getRight(), r.getY() - stroke, stroke);
    }
}

void TrackList::paint (juce::Graphics& g)
{
    // Column titles (sortable ones show an arrow when active).
    g.setFont (Theme::font (11.0f * uiScale, true));

    for (const auto& [c, range] : visibleColumns)
    {
        juce::String title = juce::String (columnTable[(size_t) c].title).toUpperCase();

        if (sorted && sortColumn == c)
            title << (ascending ? juce::String (" ") + juce::String::charToString (0x25b2) : juce::String (" ") + juce::String::charToString (0x25bc));

        g.setColour (sorted && sortColumn == c ? Colours::accent : Colours::textDim);
        g.drawFittedText (title, range.getStart(), 0, range.getLength(), headerHeight, juce::Justification::centredLeft, 1, 0.7f);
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
                          getLocalBounds().withTrimmedTop (headerHeight).reduced (juce::roundToInt (12.0f * uiScale)),
                          juce::Justification::centredTop, 8, 0.9f);
    }
}

void TrackList::paintRows (juce::Graphics& g)
{
    const auto clip = g.getClipBounds();
    const auto font = Theme::font (12.5f * uiScale);
    const auto bold = Theme::font (12.5f * uiScale, true);

    for (int i = 0; i < (int) tracks.size(); ++i)
    {
        const int y = i * rowHeight;

        if (y > clip.getBottom() || y + rowHeight < clip.getY())
            continue;

        const auto& t = tracks[(size_t) i];
        const auto& d = t.data;
        const auto id = stage::toTrackId (d.id);
        const bool isHidden = hidden.count (id) > 0;
        const bool isHighlighted = hasHighlight && id == highlighted;
        const bool inactive = t.stale || (d.flags & (link::flagBypassed | link::flagNoAudio)) != 0;
        float alpha = inactive ? 0.38f : 1.0f;

        if (isHidden)                     alpha *= 0.45f;
        if (hasHighlight && ! isHighlighted) alpha *= 0.6f;

        if (isHighlighted)
        {
            g.setColour (Colours::accent.withAlpha (0.18f));
            g.fillRect (0, y, rows->getWidth(), rowHeight);
        }
        else if (i % 2 == 1)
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
        text (Column::loudness, format::loudness (d.displayShortTermLufs), Colours::text);

        const float peak = juce::jmax (d.peakHoldDb[0], d.peakHoldDb[1]);
        const bool clipped = (d.flags & link::flagClipped) != 0;
        text (Column::peak, format::decibels (peak), clipped ? Colours::clip : Colours::text);
        text (Column::pan, format::pan (d.displayPan), Colours::text);
        text (Column::width, format::percent (d.displayWidth) + "%", Colours::text);
        text (Column::volume, format::volume (pendingFor (Column::volume, d.volumeDb)) + " dB", Colours::accent);
        text (Column::panSetting, format::pan (pendingFor (Column::panSetting, d.panSetting)), Colours::accent);

        if (auto r = cellBounds (Column::eye, y); ! r.isEmpty())
            drawEye (g, r.toFloat().reduced (0.0f, (float) rowHeight * 0.22f), ! isHidden,
                     (isHidden ? Colours::textDim : Colours::text).withAlpha (isHidden ? 0.8f : 0.85f));
    }
}
}
