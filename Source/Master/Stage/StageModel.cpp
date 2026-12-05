#include "StageModel.h"

namespace stu::stage
{
void StageModel::update (const std::vector<link::LinkedTrack>& tracks, std::uint64_t nowMs, const StageSettings& settings)
{
    // (Replay can show the same moment again: time never runs backwards here.)
    const float dt = lastUpdateMs == 0 || nowMs < lastUpdateMs ? 0.0f : (float) (nowMs - lastUpdateMs) * 0.001f;
    lastUpdateMs = nowMs;

    auto& s = snapshot;
    s.depthMode = settings.depthMode;
    s.depthSource = settings.depthSource;
    s.range = depthRangeFor (settings.depthMode, settings.depthSpanDb);
    s.trails = settings.trails;
    s.monoFold = settings.monoFold;
    s.holdTag = settings.holdTag;
    s.replayBadge = settings.replayBadge;
    ++s.serial;
    const auto& g = s.geometry;

    const auto isInactive = [] (const link::LinkedTrack& t)
    {
        return t.stale || (t.data.flags & (link::flagBypassed | link::flagNoAudio)) != 0;
    };

    // The measure that decides front / back.
    const auto measure = [&settings] (const link::LinkedTrack& t)
    {
        switch (settings.depthSource)
        {
            case DepthSource::rms:  return std::max (t.data.displayRmsDb[0], t.data.displayRmsDb[1]);
            case DepthSource::peak: return std::max (t.data.peakHoldDb[0], t.data.peakHoldDb[1]);   // held peak (1.5 s): steadier than the 20 ms peak
            case DepthSource::shortTermLufs:
            default:                return t.data.displayShortTermLufs;
        }
    };

    // Relative mode: 0 dB = the loudest visible, active track. Buses are skipped (they
    // contain other tracks, so they'd always be loudest), unless there are only buses.
    float loudest = -100.0f, loudestBus = -100.0f;

    for (const auto& t : tracks)
    {
        if (isInactive (t) || settings.hidden.count (toTrackId (t.data.id)) > 0)
            continue;

        auto& target = (t.data.flags & link::flagBus) != 0 ? loudestBus : loudest;
        target = std::max (target, measure (t));
    }

    s.referenceLufs = loudest > -99.0f ? loudest : loudestBus;

    s.tracks.clear();

    for (const auto& t : tracks)
    {
        const auto id = toTrackId (t.data.id);
        auto& mem = memory[id];
        mem.lastSeenMs = nowMs;

        // Clip ring: starts when a sample reaches 0 dBFS (or the Track's clip flag turns on).
        const bool clippedNow = std::max (t.data.peakDb[0], t.data.peakDb[1]) >= -0.001f;
        const bool clipFlag = (t.data.flags & link::flagClipped) != 0;

        if (clippedNow || (clipFlag && ! mem.wasClippedFlag))
            mem.lastClipMs = nowMs;

        mem.wasClippedFlag = clipFlag;

        if (settings.hidden.count (id) > 0)
        {
            mem.trail.clear();
            continue;
        }

        StageTrack st;
        st.id = id;
        st.name = t.data.name[0] != 0 ? juce::String::fromUTF8 (t.data.name, (int) strnlen (t.data.name, sizeof (t.data.name)))
                                      : juce::String ("(unnamed)");
        st.colourARGB = t.data.colourARGB;
        st.inactive = isInactive (t);
        st.bus = (t.data.flags & link::flagBus) != 0;
        st.highlighted = settings.hasHighlight && settings.highlighted == id;
        st.dimmed = settings.hasHighlight && ! st.highlighted;

        st.lufs = t.data.displayShortTermLufs;
        const float m = measure (t);
        st.depthValue = settings.depthMode == DepthMode::relative
                          ? (m > -99.0f && s.referenceLufs > -99.0f ? m - s.referenceLufs : -100.0f)
                          : (m > -99.0f ? m : -100.0f);
        st.depthNoMono = st.depthValue;
        st.levelDb = std::max (t.data.displayRmsDb[0], t.data.displayRmsDb[1]);
        st.peakHoldDb = std::max (t.data.peakHoldDb[0], t.data.peakHoldDb[1]);
        st.pan = t.data.displayPan;
        st.width = t.data.displayWidth;

        // Mono fold: what this track loses when the mix is summed to mono.
        const auto mono = tools::monoFold (t.data.displayRmsDb[0], t.data.displayRmsDb[1], t.data.displayCorrelation);
        st.monoValid = mono.valid && ! st.inactive;
        st.monoLossDb = mono.lossDb;
        st.monoSeverity = mono.severity;
        st.phaseProblem = mono.phaseProblem;

        if (settings.monoFold && st.monoValid && st.depthValue > -99.0f)
            st.depthValue += mono.lossDb;   // the 0 dB reference stays the stereo one, so losses show

        st.radius = loudnessToRadius (st.depthValue, s.range, g);
        st.stretch = widthToStretch (st.width, g);
        st.columnHeight = levelToHeight (st.levelDb, g);
        st.peakHoldHeight = levelToHeight (st.peakHoldDb, g);
        st.position = { panToX (st.pan, g), st.columnHeight + st.radius, loudnessToZ (st.depthValue, s.range, g) };

        // Red ring: fully visible, then fades out over the last 0.3 s of its 2 s.
        if (mem.lastClipMs > 0 && nowMs >= mem.lastClipMs && nowMs - mem.lastClipMs < clipHoldMs)
        {
            const float left = (float) (clipHoldMs - (nowMs - mem.lastClipMs)) * 0.001f;
            st.clipRing = std::min (1.0f, left / 0.3f);
        }

        // Trail: where the sphere has been over the last 3 seconds.
        if (settings.trails)
        {
            for (auto& p : mem.trail)
                p.ageSeconds += dt;

            mem.trail.erase (std::remove_if (mem.trail.begin(), mem.trail.end(),
                                             [] (const TrailPoint& p) { return p.ageSeconds > trailSeconds; }),
                             mem.trail.end());
            if (dt > 0.0f || mem.trail.empty())   // paused: no new points (they would pile up)
                mem.trail.push_back ({ st.position, 0.0f });
            st.trail = mem.trail;
        }
        else
        {
            mem.trail.clear();
        }

        // Target: the ghost sphere and the change needed to get there.
        if (const auto target = settings.targets.find (id); target != settings.targets.end())
        {
            const auto check = tools::checkTarget (st.lufs, st.pan, target->second, settings.tolerance);
            // The ghost sits where the track would be after the change (level changes move
            // LUFS, RMS and peak alike). Without a signal: place it by its LUFS.
            const float depth = check.valid && st.depthNoMono > -99.0f
                                  ? st.depthNoMono + check.deltaDb
                                  : (settings.depthMode == DepthMode::relative
                                       ? (s.referenceLufs > -99.0f ? target->second.lufs - s.referenceLufs : -100.0f)
                                       : target->second.lufs);
            st.hasTarget = true;
            st.targetRadius = loudnessToRadius (depth, s.range, g);
            st.targetPosition = { panToX (target->second.pan, g), st.columnHeight + st.targetRadius, loudnessToZ (depth, s.range, g) };
            st.targetOk = check.ok;
            st.targetApplying = settings.applying.count (id) > 0 && ! check.ok;
            st.targetText = juce::String::fromUTF8 (st.targetApplying ? "applying\xe2\x80\xa6"
                                                                      : tools::describeChange (check).c_str());
        }

        s.tracks.push_back (std::move (st));
    }

    updateTools (settings);

    // Forget tracks that have gone away.
    for (auto it = memory.begin(); it != memory.end();)
        it = it->second.lastSeenMs != nowMs ? memory.erase (it) : std::next (it);
}
}

namespace stu::stage
{
void StageModel::updateTools (const StageSettings& settings)
{
    auto& s = snapshot;
    const auto& g = s.geometry;

    // Snapshot overlay: ghost outlines where the tracks were.
    s.ghosts.clear();
    s.overlayName = settings.overlay != nullptr ? settings.overlay->name : juce::String();

    if (settings.overlay != nullptr)
    {
        // Relative mode: the snapshot's own loudest track is its 0 dB (compares the layout).
        float snapReference = -100.0f;

        const auto valueOf = [&s] (const tools::SnapshotTrack& t)
        {
            return s.depthSource == DepthSource::rms ? t.levelDb : (s.depthSource == DepthSource::peak ? t.peakDb : t.lufs);
        };

        for (const auto& t : settings.overlay->tracks)
            if (settings.hidden.count (t.id) == 0)
                snapReference = std::max (snapReference, valueOf (t));

        for (const auto& t : settings.overlay->tracks)
        {
            if (settings.hidden.count (t.id) > 0 || valueOf (t) <= -99.0f)
                continue;

            GhostTrack gh;
            gh.id = t.id;
            gh.colourARGB = t.colourARGB;
            const float depth = s.depthMode == DepthMode::relative ? valueOf (t) - snapReference : valueOf (t);
            gh.radius = loudnessToRadius (depth, s.range, g);
            gh.stretch = widthToStretch (t.width, g);
            gh.position = { panToX (t.pan, g), levelToHeight (t.levelDb, g) + gh.radius, loudnessToZ (depth, s.range, g) };

            for (const auto& cur : s.tracks)
                if (cur.id == t.id)
                {
                    gh.hasCurrent = true;
                    gh.currentPosition = cur.position;
                }

            s.ghosts.push_back (gh);
        }
    }

    // Pan crowding and the left / right weight (buses and greyed-out tracks don't count).
    std::vector<tools::CrowdInput> inputs;
    inputs.reserve (s.tracks.size());

    for (const auto& t : s.tracks)
        inputs.push_back ({ t.pan, t.lufs, ! t.inactive && ! t.bus });

    s.leftWeight = tools::leftWeight (inputs);
    s.crowds.clear();

    for (const auto& c : tools::findCrowds (inputs))
    {
        CrowdMark m;
        float zMin = 1.0e9f, zMax = -1.0e9f;

        for (const int i : c.members)
        {
            zMin = std::min (zMin, s.tracks[(size_t) i].position.z);
            zMax = std::max (zMax, s.tracks[(size_t) i].position.z);
        }

        m.x = panToX (c.centrePan, g);
        m.z = (zMin + zMax) * 0.5f;
        m.halfWidth = (panToX (c.maxPan, g) - panToX (c.minPan, g)) * 0.5f + 0.55f;
        m.halfDepth = (zMax - zMin) * 0.5f + 0.55f;
        m.text = juce::String::fromUTF8 (tools::describeCrowd (c).c_str());
        s.crowds.push_back (m);
    }
}
}
