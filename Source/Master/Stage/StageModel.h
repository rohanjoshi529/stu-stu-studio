#pragma once

#include <array>
#include <map>
#include <set>
#include <vector>
#include <juce_core/juce_core.h>
#include "StageMath.h"
#include "Shared/Link/LinkReader.h"
#include "Master/MixToolsState.h"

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
        DepthSource depthSource = DepthSource::shortTermLufs;
        float depthSpanDb = defaultDepthSpanDb;
        bool trails = false;
        std::set<TrackId> hidden;          // tracks the user switched off (eye icon)
        bool hasHighlight = false;         // a row clicked in the side panel
        TrackId highlighted {};

        // Mixing tools
        bool monoFold = false;                       // spheres move back by what they lose in mono
        std::map<TrackId, tools::Target> targets;    // where the user wants tracks
        tools::Tolerance tolerance;
        std::set<TrackId> applying;                  // targets just applied (loudness still catching up)
        const tools::Snapshot* overlay = nullptr;    // snapshot shown as ghost outlines (only used during update)
        juce::String holdTag;                        // e.g. "HOLD 5 s" ("" = live values)
        juce::String replayBadge;                    // e.g. "PAUSED · Bar 17 · 12.4 s ago" ("" = live, added in 1.2)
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
        float depthValue = -100.0f;     // what decides front/back (relative dB, or absolute LUFS / dBFS)
        float depthNoMono = -100.0f;    // the same before Mono fold moved it
        float levelDb = -100.0f;        // column level (RMS, dBFS)
        float peakHoldDb = -100.0f;
        float pan = 0.0f, width = 0.0f;

        bool inactive = false;          // stale, bypassed or no audio: grey and translucent
        bool bus = false;               // drawn as wireframe
        bool highlighted = false;
        bool dimmed = false;            // another track is highlighted
        float clipRing = 0.0f;          // 0..1 opacity of the red clip ring

        std::vector<TrailPoint> trail;  // oldest first (empty when trails are off)

        // Mono fold (computed always; moves the sphere only when Mono fold is on)
        bool monoValid = false;
        float monoLossDb = 0.0f;
        int monoSeverity = 0;           // 0 fine, 1 orange, 2 red
        bool phaseProblem = false;

        // Target
        bool hasTarget = false;
        Vec3 targetPosition;            // the ghost sphere
        float targetRadius = 0.2f;
        bool targetOk = false;
        bool targetApplying = false;
        juce::String targetText;        // e.g. "+2.5 dB, pan R15 → R30"
    };

    /** A track in the overlaid snapshot, drawn as a ghost outline. */
    struct GhostTrack
    {
        TrackId id {};
        std::uint32_t colourARGB = 0;
        Vec3 position;
        float radius = 0.2f, stretch = 1.0f;
        bool hasCurrent = false;        // the track is on the stage now
        Vec3 currentPosition;
    };

    /** Several loud tracks at nearly the same pan position. */
    struct CrowdMark
    {
        float x = 0, z = 0, halfWidth = 0.5f, halfDepth = 0.5f;
        juce::String text;              // e.g. "4 loud tracks around C"
    };

    struct StageSnapshot
    {
        std::vector<StageTrack> tracks;
        StageGeometry geometry;
        DepthMode depthMode = DepthMode::relative;
        DepthSource depthSource = DepthSource::shortTermLufs;
        DepthRange range = depthRangeFor (DepthMode::relative);
        float referenceLufs = -100.0f;  // the loudest track (relative mode's 0 dB), in the depth measure
        bool trails = false;
        bool lowPower = false;          // no glow (set by the view)
        juce::String banner;            // e.g. the coverage warning, shown over the stage
        std::uint64_t serial = 0;       // goes up with every update

        // Mixing tools
        bool monoFold = false;
        juce::String holdTag;
        juce::String replayBadge;       // paused / replaying (drawn big, first in the tag row)
        juce::String overlayName;       // the snapshot shown as ghosts
        std::vector<GhostTrack> ghosts;
        std::vector<CrowdMark> crowds;
        float leftWeight = -1.0f;       // share of the tracks' loudness on the left, -1 = nothing playing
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
        /** Forgets clip timers and trails (replay: after jumping to another moment). */
        void reset()                                 { memory.clear(); lastUpdateMs = 0; }

        const StageSnapshot& getSnapshot() const noexcept   { return snapshot; }

    private:
        void updateTools (const StageSettings&);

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
