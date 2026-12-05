#pragma once

#include <array>
#include <map>
#include <set>
#include <vector>
#include <juce_core/juce_core.h>
#include "StageMath.h"
#include "Shared/Link/LinkReader.h"

namespace stu::stage
{
    using TrackId = std::array<std::uint8_t, 16>;

    inline TrackId toTrackId (const std::uint8_t* raw) noexcept
    {
        TrackId id {};
        std::memcpy (id.data(), raw, id.size());
        return id;
    }

    /** User choices that change what the stage shows. */
    struct StageSettings
    {
        DepthMode depthMode = DepthMode::relative;
        bool trails = false;
        std::set<TrackId> hidden;          // tracks the user switched off (eye icon)
        bool hasHighlight = false;         // a row clicked in the side panel
        TrackId highlighted {};
    };

    struct TrailPoint
    {
        Vec3 position;
        float ageSeconds = 0.0f;
    };

    /** Everything the renderer needs to draw one track. Plain data. */
    struct StageTrack
    {
        TrackId id {};
        juce::String name;
        std::uint32_t colourARGB = 0;

        Vec3 position;                  // sphere centre
        float radius = 0.2f;
        float stretch = 1.0f;           // horizontal stretch (stereo width)
        float columnHeight = 0.0f;      // level column
        float peakHoldHeight = 0.0f;    // peak-hold mark on the column

        float lufs = -100.0f;           // short-term (smoothed)
        float depthValue = -100.0f;     // what decides front/back (relative dB or LUFS)
        float levelDb = -100.0f;        // column level (RMS, dBFS)
        float peakHoldDb = -100.0f;
        float pan = 0.0f, width = 0.0f;

        bool inactive = false;          // stale, bypassed or no audio: grey and translucent
        bool bus = false;               // drawn as wireframe
        bool highlighted = false;
        bool dimmed = false;            // another track is highlighted
        float clipRing = 0.0f;          // 0..1 opacity of the red clip ring

        std::vector<TrailPoint> trail;  // oldest first (empty when trails are off)
    };

    struct StageSnapshot
    {
        std::vector<StageTrack> tracks;
        StageGeometry geometry;
        DepthMode depthMode = DepthMode::relative;
        DepthRange range = depthRangeFor (DepthMode::relative);
        float referenceLufs = -100.0f;  // the loudest track (relative mode's 0 dB)
        bool trails = false;
        juce::String banner;            // e.g. the coverage warning, shown over the stage
        std::uint64_t serial = 0;       // goes up with every update
    };

    /** Turns the shared track table into stage positions. Message thread, ~30x per second.
        Keeps a little memory per track (clip timer, trail) between updates. */
    class StageModel
    {
    public:
        static constexpr std::uint64_t clipHoldMs = 2000;
        static constexpr float trailSeconds = 3.0f;

        void update (const std::vector<link::LinkedTrack>& tracks, std::uint64_t nowMs, const StageSettings&);
        void setBanner (const juce::String& text)    { snapshot.banner = text; }

        const StageSnapshot& getSnapshot() const noexcept   { return snapshot; }

    private:
        struct Memory
        {
            std::uint64_t lastClipMs = 0;
            bool wasClippedFlag = false;
            std::vector<TrailPoint> trail;
            std::uint64_t lastSeenMs = 0;
        };

        StageSnapshot snapshot;
        std::map<TrackId, Memory> memory;
        std::uint64_t lastUpdateMs = 0;
    };
}
