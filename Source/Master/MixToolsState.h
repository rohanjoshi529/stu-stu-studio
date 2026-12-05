#pragma once

// What the mixing tools save with the project: targets and tolerances, hold, mono fold,
// snapshots and which one is overlaid. Stored as one <MixTools> element in the state.
// juce_core only, so it is unit-tested.

#include <map>
#include <juce_core/juce_core.h>
#include "MixTools.h"

namespace stu::tools
{
    /** One track in a snapshot (absolute values, so it compares across sessions). */
    struct SnapshotTrack
    {
        TrackKey id {};
        juce::String name;
        std::uint32_t colourARGB = 0;
        float lufs = -100.0f, pan = 0.0f, width = 0.0f, levelDb = -100.0f;
        float peakDb = -100.0f;   // (added in 1.0; older snapshots use the level)
    };

    struct Snapshot
    {
        juce::String name;
        std::vector<SnapshotTrack> tracks;
    };

    inline bool operator== (const Target& a, const Target& b) noexcept       { return juce::exactlyEqual (a.lufs, b.lufs) && juce::exactlyEqual (a.pan, b.pan); }
    inline bool operator== (const Tolerance& a, const Tolerance& b) noexcept { return juce::exactlyEqual (a.db, b.db) && juce::exactlyEqual (a.panPoints, b.panPoints); }
    inline bool operator== (const SnapshotTrack& a, const SnapshotTrack& b) noexcept
    {
        return a.id == b.id && a.name == b.name && a.colourARGB == b.colourARGB && juce::exactlyEqual (a.lufs, b.lufs)
            && juce::exactlyEqual (a.pan, b.pan) && juce::exactlyEqual (a.width, b.width) && juce::exactlyEqual (a.levelDb, b.levelDb)
            && juce::exactlyEqual (a.peakDb, b.peakDb);
    }
    inline bool operator== (const Snapshot& a, const Snapshot& b) noexcept   { return a.name == b.name && a.tracks == b.tracks; }

    struct MixToolsState
    {
        std::map<TrackKey, Target> targets;
        Tolerance tolerance;
        bool holdOn = false;
        HoldWindow holdWindow = HoldWindow::seconds5;
        bool monoFold = false;
        std::vector<Snapshot> snapshots;
        juce::String overlay;        // name of the snapshot shown as ghosts ("" = none)

        const Snapshot* findSnapshot (const juce::String& name) const
        {
            for (const auto& s : snapshots)
                if (s.name == name)
                    return &s;
            return nullptr;
        }

        bool operator== (const MixToolsState& o) const
        {
            return targets == o.targets && tolerance == o.tolerance && holdOn == o.holdOn && holdWindow == o.holdWindow
                && monoFold == o.monoFold && snapshots == o.snapshots && overlay == o.overlay;
        }
    };

    inline juce::String keyToHex (const TrackKey& id)   { return juce::String::toHexString (id.data(), (int) id.size(), 0); }

    inline bool keyFromHex (const juce::String& hex, TrackKey& id)
    {
        if (hex.length() != 32 || ! hex.containsOnly ("0123456789abcdefABCDEF"))
            return false;

        for (int i = 0; i < 16; ++i)
            id[(size_t) i] = (std::uint8_t) hex.substring (i * 2, i * 2 + 2).getHexValue32();

        return true;
    }

    /** A name for a new snapshot: trimmed, at most 40 characters, made unique ("Verse 2"). */
    inline juce::String uniqueSnapshotName (const MixToolsState& st, juce::String wanted)
    {
        wanted = wanted.trim().substring (0, maxSnapshotNameLength).trim();

        if (wanted.isEmpty())
            wanted = "Snapshot " + juce::String ((int) st.snapshots.size() + 1);

        if (st.findSnapshot (wanted) == nullptr)
            return wanted;

        for (int n = 2;; ++n)
        {
            const auto candidate = wanted.substring (0, maxSnapshotNameLength - 4) + " " + juce::String (n);

            if (st.findSnapshot (candidate) == nullptr)
                return candidate;
        }
    }

    namespace xml
    {
        inline const juce::Identifier root        { "MixTools" };
        inline const juce::Identifier tolDb       { "targetToleranceDb" };
        inline const juce::Identifier tolPan      { "targetTolerancePan" };
        inline const juce::Identifier holdOn      { "holdOn" };
        inline const juce::Identifier holdWindow  { "holdWindow" };
        inline const juce::Identifier monoFold    { "monoFold" };
        inline const juce::Identifier overlay     { "snapshotOverlay" };
        inline const juce::Identifier target      { "Target" };
        inline const juce::Identifier snapshot    { "Snapshot" };
        inline const juce::Identifier track       { "Track" };
        inline const juce::Identifier id          { "id" };
        inline const juce::Identifier name        { "name" };
        inline const juce::Identifier lufs        { "lufs" };
        inline const juce::Identifier pan         { "pan" };
        inline const juce::Identifier width       { "width" };
        inline const juce::Identifier level       { "level" };
        inline const juce::Identifier peak        { "peak" };
        inline const juce::Identifier colour      { "colour" };
    }

    inline std::unique_ptr<juce::XmlElement> toXml (const MixToolsState& st)
    {
        auto e = std::make_unique<juce::XmlElement> (xml::root);
        e->setAttribute (xml::tolDb, (double) st.tolerance.db);
        e->setAttribute (xml::tolPan, (double) st.tolerance.panPoints);
        e->setAttribute (xml::holdOn, st.holdOn);
        e->setAttribute (xml::holdWindow, holdWindowStateName (st.holdWindow));
        e->setAttribute (xml::monoFold, st.monoFold);
        e->setAttribute (xml::overlay, st.overlay);

        for (const auto& [id, t] : st.targets)
        {
            auto* c = e->createNewChildElement (xml::target);
            c->setAttribute (xml::id, keyToHex (id));
            c->setAttribute (xml::lufs, (double) t.lufs);
            c->setAttribute (xml::pan, (double) t.pan);
        }

        for (const auto& s : st.snapshots)
        {
            auto* c = e->createNewChildElement (xml::snapshot);
            c->setAttribute (xml::name, s.name);

            for (const auto& t : s.tracks)
            {
                auto* k = c->createNewChildElement (xml::track);
                k->setAttribute (xml::id, keyToHex (t.id));
                k->setAttribute (xml::name, t.name);
                k->setAttribute (xml::colour, juce::String::toHexString ((int) t.colourARGB));
                k->setAttribute (xml::lufs, (double) t.lufs);
                k->setAttribute (xml::pan, (double) t.pan);
                k->setAttribute (xml::width, (double) t.width);
                k->setAttribute (xml::level, (double) t.levelDb);
                k->setAttribute (xml::peak, (double) t.peakDb);
            }
        }

        return e;
    }

    /** Reads what toXml wrote; anything missing or out of range gets its default. */
    inline MixToolsState fromXml (const juce::XmlElement* e)
    {
        MixToolsState st;

        if (e == nullptr || ! e->hasTagName (xml::root))
            return st;

        const auto readFloat = [] (const juce::XmlElement& x, const juce::Identifier& id, float def, float lo, float hi)
        {
            const float v = (float) x.getDoubleAttribute (id, (double) def);
            return std::isfinite (v) ? juce::jlimit (lo, hi, v) : def;
        };

        st.tolerance.db = readFloat (*e, xml::tolDb, 0.5f, 0.1f, 6.0f);
        st.tolerance.panPoints = readFloat (*e, xml::tolPan, 3.0f, 0.5f, 25.0f);
        st.holdOn = e->getBoolAttribute (xml::holdOn, false);
        st.holdWindow = holdWindowFromStateName (e->getStringAttribute (xml::holdWindow).toStdString());
        st.monoFold = e->getBoolAttribute (xml::monoFold, false);

        for (auto* c : e->getChildWithTagNameIterator (xml::target))
        {
            TrackKey id {};

            if (! keyFromHex (c->getStringAttribute (xml::id), id))
                continue;

            Target t;
            t.lufs = readFloat (*c, xml::lufs, -20.0f, -70.0f, 10.0f);
            t.pan = readFloat (*c, xml::pan, 0.0f, -1.0f, 1.0f);
            st.targets[id] = t;
        }

        for (auto* c : e->getChildWithTagNameIterator (xml::snapshot))
        {
            if ((int) st.snapshots.size() >= maxSnapshots)
                break;

            Snapshot s;
            s.name = c->getStringAttribute (xml::name).substring (0, maxSnapshotNameLength);

            if (s.name.isEmpty() || st.findSnapshot (s.name) != nullptr)
                continue;

            for (auto* k : c->getChildWithTagNameIterator (xml::track))
            {
                SnapshotTrack t;

                if (! keyFromHex (k->getStringAttribute (xml::id), t.id))
                    continue;

                t.name = k->getStringAttribute (xml::name).substring (0, 64);
                t.colourARGB = (std::uint32_t) k->getStringAttribute (xml::colour).getHexValue32();
                t.lufs = readFloat (*k, xml::lufs, -100.0f, -100.0f, 10.0f);
                t.pan = readFloat (*k, xml::pan, 0.0f, -1.0f, 1.0f);
                t.width = readFloat (*k, xml::width, 0.0f, 0.0f, 1.0f);
                t.levelDb = readFloat (*k, xml::level, -100.0f, -100.0f, 10.0f);
                t.peakDb = readFloat (*k, xml::peak, t.levelDb, -100.0f, 10.0f);
                s.tracks.push_back (t);
            }

            st.snapshots.push_back (std::move (s));
        }

        const auto overlay = e->getStringAttribute (xml::overlay);
        st.overlay = st.findSnapshot (overlay) != nullptr ? overlay : juce::String();
        return st;
    }
}
