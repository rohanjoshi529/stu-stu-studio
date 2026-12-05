#include "StageModel.h"

namespace stu::stage
{
void StageModel::update (const std::vector<link::LinkedTrack>& tracks, std::uint64_t nowMs, const StageSettings& settings)
{
    const float dt = lastUpdateMs == 0 ? 0.0f : (float) (nowMs - lastUpdateMs) * 0.001f;
    lastUpdateMs = nowMs;

    auto& s = snapshot;
    s.depthMode = settings.depthMode;
    s.range = depthRangeFor (settings.depthMode);
    s.trails = settings.trails;
    ++s.serial;
    const auto& g = s.geometry;

    const auto isInactive = [] (const link::LinkedTrack& t)
    {
        return t.stale || (t.data.flags & (link::flagBypassed | link::flagNoAudio)) != 0;
    };

    // Relative mode: 0 dB = the loudest visible, active track. Buses are skipped (they
    // contain other tracks, so they'd always be loudest), unless there are only buses.
    float loudest = -100.0f, loudestBus = -100.0f;

    for (const auto& t : tracks)
    {
        if (isInactive (t) || settings.hidden.count (toTrackId (t.data.id)) > 0)
            continue;

        auto& target = (t.data.flags & link::flagBus) != 0 ? loudestBus : loudest;
        target = std::max (target, t.data.displayShortTermLufs);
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
        st.depthValue = settings.depthMode == DepthMode::relative
                          ? (st.lufs > -99.0f && s.referenceLufs > -99.0f ? st.lufs - s.referenceLufs : -100.0f)
                          : st.lufs;
        st.levelDb = std::max (t.data.displayRmsDb[0], t.data.displayRmsDb[1]);
        st.peakHoldDb = std::max (t.data.peakHoldDb[0], t.data.peakHoldDb[1]);
        st.pan = t.data.displayPan;
        st.width = t.data.displayWidth;

        st.radius = loudnessToRadius (st.depthValue, s.range, g);
        st.stretch = widthToStretch (st.width, g);
        st.columnHeight = levelToHeight (st.levelDb, g);
        st.peakHoldHeight = levelToHeight (st.peakHoldDb, g);
        st.position = { panToX (st.pan, g), st.columnHeight + st.radius, loudnessToZ (st.depthValue, s.range, g) };

        // Red ring: fully visible, then fades out over the last 0.3 s of its 2 s.
        if (mem.lastClipMs > 0 && nowMs - mem.lastClipMs < clipHoldMs)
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
            mem.trail.push_back ({ st.position, 0.0f });
            st.trail = mem.trail;
        }
        else
        {
            mem.trail.clear();
        }

        s.tracks.push_back (std::move (st));
    }

    // Forget tracks that have gone away.
    for (auto it = memory.begin(); it != memory.end();)
        it = it->second.lastSeenMs != nowMs ? memory.erase (it) : std::next (it);
}
}
