// Unit tests for the 3D stage's maths and data (no OpenGL needed).
#include <juce_core/juce_core.h>
#include "Master/Stage/StageModel.h"

namespace stu::stage
{
namespace
{
    link::LinkedTrack makeTrack (std::uint8_t idByte, const char* name, float lufs, float pan, float width = 0.0f,
                                 float rmsDb = -20.0f, float peakHoldDb = -10.0f)
    {
        link::LinkedTrack t;
        t.data = {};
        std::memset (t.data.id, idByte, sizeof (t.data.id));
        juce::String (name).copyToUTF8 (t.data.name, sizeof (t.data.name));
        t.data.shortTermLufs = t.data.displayShortTermLufs = lufs;
        t.data.pan = t.data.displayPan = pan;
        t.data.width = t.data.displayWidth = width;
        t.data.displayRmsDb[0] = t.data.displayRmsDb[1] = rmsDb;
        t.data.peakHoldDb[0] = t.data.peakHoldDb[1] = peakHoldDb;
        t.data.peakDb[0] = t.data.peakDb[1] = peakHoldDb - 3.0f;
        t.route = link::Route::sameProcess;
        return t;
    }

    const StageTrack* find (const StageSnapshot& s, const char* name)
    {
        for (const auto& t : s.tracks)
            if (t.name == name)
                return &t;
        return nullptr;
    }
}

class StageTests final : public juce::UnitTest
{
public:
    StageTests() : juce::UnitTest ("3D stage (maths and data)", "Stu-Stu-Studio") {}

    void runTest() override
    {
        const StageGeometry g;

        beginTest ("Pan -> left/right: L100 at the left edge, C in the middle, R100 at the right edge");
        expectWithinAbsoluteError (panToX (-1.0f, g), -g.halfWidth, 1.0e-5f);
        expectWithinAbsoluteError (panToX (0.0f, g), 0.0f, 1.0e-5f);
        expectWithinAbsoluteError (panToX (0.5f, g), g.halfWidth * 0.5f, 1.0e-5f);
        expectWithinAbsoluteError (panToX (2.0f, g), g.halfWidth, 1.0e-5f);

        beginTest ("Loudness -> front/back: relative 0 dB at the front, -30 dB at the back; absolute -6 .. -36 LUFS");
        {
            const auto rel = depthRangeFor (DepthMode::relative);
            expectWithinAbsoluteError (loudnessToZ (0.0f, rel, g), g.halfDepth, 1.0e-5f);
            expectWithinAbsoluteError (loudnessToZ (-30.0f, rel, g), -g.halfDepth, 1.0e-5f);
            expectWithinAbsoluteError (loudnessToZ (-15.0f, rel, g), 0.0f, 1.0e-5f);
            expectWithinAbsoluteError (loudnessToZ (-80.0f, rel, g), -g.halfDepth, 1.0e-5f);   // clamped at the back

            const auto abs = depthRangeFor (DepthMode::absolute);
            expectWithinAbsoluteError (loudnessToZ (-6.0f, abs, g), g.halfDepth, 1.0e-5f);
            expectWithinAbsoluteError (loudnessToZ (-36.0f, abs, g), -g.halfDepth, 1.0e-5f);
            expect (loudnessToRadius (0.0f, rel, g) > loudnessToRadius (-20.0f, rel, g));   // louder = bigger
        }

        beginTest ("Depth lines every 6 dB, labelled from front to back");
        {
            const auto lines = depthLines (depthRangeFor (DepthMode::relative));
            expectEquals ((int) lines.size(), 6);
            expectEquals (lines.front(), 0.0f);
            expectEquals (lines.back(), -30.0f);
            const auto absLines = depthLines (depthRangeFor (DepthMode::absolute));
            expectEquals (absLines.front(), -6.0f);
            expectEquals (absLines.back(), -36.0f);
            expectEquals ((int) depthLines (depthRangeFor (DepthMode::relative), 3.0f).size(), 11);
        }

        beginTest ("Level column: -60 dBFS empty, 0 dBFS full; width stretches the sphere");
        expectEquals (levelToHeight (-60.0f, g), 0.0f);
        expectWithinAbsoluteError (levelToHeight (0.0f, g), g.maxColumnHeight, 1.0e-5f);
        expectWithinAbsoluteError (levelToHeight (-30.0f, g), g.maxColumnHeight * 0.5f, 1.0e-5f);
        expectEquals (widthToStretch (0.0f, g), 1.0f);
        expectWithinAbsoluteError (widthToStretch (1.0f, g), g.maxStretch, 1.0e-5f);

        beginTest ("Camera: projection puts the target in the centre; presets glide smoothly");
        {
            const auto cam = presetCamera (CameraPreset::front, 1.5f);
            const auto vp = cam.projection (1.5f) * cam.view();
            const auto c = project (cam.target, vp, 1500.0f, 1000.0f);
            expect (c.visible);
            expectWithinAbsoluteError (c.x, 750.0f, 0.5f);
            expectWithinAbsoluteError (c.y, 500.0f, 0.5f);

            // Left of the stage appears left on screen in the front view.
            const auto l = project ({ -g.halfWidth, 0.0f, 0.0f }, vp, 1500.0f, 1000.0f);
            const auto r = project ({ g.halfWidth, 0.0f, 0.0f }, vp, 1500.0f, 1000.0f);
            expect (l.x < r.x);

            // Front (louder) appears lower on screen / nearer than the back.
            const auto front = project ({ 0.0f, 0.0f, g.halfDepth }, vp, 1500.0f, 1000.0f);
            const auto back = project ({ 0.0f, 0.0f, -g.halfDepth }, vp, 1500.0f, 1000.0f);
            expect (front.depth < back.depth && front.y > back.y);

            // Top view: straight down, left still on the left, front at the bottom.
            const auto top = presetCamera (CameraPreset::top, 1.5f);
            const auto tvp = top.projection (1.5f) * top.view();
            expect (project ({ -g.halfWidth, 0, 0 }, tvp, 1500, 1000).x < project ({ g.halfWidth, 0, 0 }, tvp, 1500, 1000).x);
            expect (project ({ 0, 0, g.halfDepth }, tvp, 1500, 1000).y > project ({ 0, 0, -g.halfDepth }, tvp, 1500, 1000).y);

            CameraRig rig;
            rig.jumpTo (cam);
            rig.glideTo (top);
            expect (rig.isMoving());
            rig.advance (CameraRig::transitionSeconds * 0.5f);
            expect (rig.current().pitch > cam.pitch && rig.current().pitch < top.pitch);
            rig.advance (CameraRig::transitionSeconds);
            expect (! rig.isMoving());
            expectWithinAbsoluteError (rig.current().pitch, top.pitch, 1.0e-4f);

            rig.orbit (0.1f, 10.0f);   // pitch is limited
            expect (rig.current().pitch <= maxPitch + 1.0e-5f);
            rig.zoom (1000.0f);
            expect (rig.current().distance <= maxDistance + 1.0e-3f);
        }

        beginTest ("Picking: a ray through a sphere's screen position hits it");
        {
            const auto cam = presetCamera (CameraPreset::free, 1.5f);
            const auto vp = cam.projection (1.5f) * cam.view();
            const Vec3 centre { 2.0f, 1.0f, -1.0f };
            const auto sp = project (centre, vp, 1500.0f, 1000.0f);
            const auto ray = rayThroughPixel (cam, sp.x, sp.y, 1500.0f, 1000.0f);
            expect (raySphere (ray, centre, 0.3f) > 0.0f);
            const auto miss = rayThroughPixel (cam, sp.x + 300.0f, sp.y, 1500.0f, 1000.0f);
            expect (raySphere (miss, centre, 0.3f) < 0.0f);
        }

        beginTest ("Labels never overlap; the higher priority keeps its spot");
        {
            std::vector<LabelBox> boxes;

            for (int i = 0; i < 12; ++i)
            {
                LabelBox b;
                b.x = 100.0f + (float) i * 7.0f; b.y = 300.0f; b.w = 120.0f; b.h = 30.0f;
                b.priority = i;
                boxes.push_back (b);
            }

            placeLabels (boxes, 800.0f, 600.0f, 400.0f);
            expect (boxes.back().shown);
            expectEquals (boxes.back().placedY, 300.0f);

            for (size_t a = 0; a < boxes.size(); ++a)
                for (size_t b = a + 1; b < boxes.size(); ++b)
                    if (boxes[a].shown && boxes[b].shown)
                        expect (! boxes[a].overlaps (boxes[b].x, boxes[b].placedY, boxes[b].w, boxes[b].h, boxes[a].placedY),
                                "labels " + juce::String ((int) a) + " and " + juce::String ((int) b) + " overlap");

            // Not enough room: some are hidden rather than overlapping.
            placeLabels (boxes, 800.0f, 600.0f, 20.0f);
            int shown = 0;
            for (const auto& b : boxes) shown += b.shown ? 1 : 0;
            expect (shown < 12 && shown >= 1);
        }

        beginTest ("Model: positions from pan and loudness relative to the loudest track");
        {
            StageModel model;
            StageSettings settings;
            std::vector<link::LinkedTrack> tracks { makeTrack (1, "Kick", -12.0f, 0.0f), makeTrack (2, "Pad", -27.0f, -0.5f, 0.8f) };
            model.update (tracks, 1000, settings);
            const auto& snap = model.getSnapshot();
            expectEquals ((int) snap.tracks.size(), 2);
            expectEquals (snap.referenceLufs, -12.0f);

            const auto* kick = find (snap, "Kick");
            const auto* pad = find (snap, "Pad");
            expect (kick != nullptr && pad != nullptr);
            expectWithinAbsoluteError (kick->position.z, g.halfDepth, 1.0e-4f);       // loudest: at the front
            expectWithinAbsoluteError (pad->depthValue, -15.0f, 1.0e-4f);
            expectWithinAbsoluteError (pad->position.z, 0.0f, 1.0e-4f);               // -15 dB: halfway back
            expectWithinAbsoluteError (pad->position.x, -g.halfWidth * 0.5f, 1.0e-4f);
            expect (pad->stretch > 1.5f && kick->radius > pad->radius);
            expectWithinAbsoluteError (kick->position.y, kick->columnHeight + kick->radius, 1.0e-4f);   // sits on its column

            settings.depthMode = DepthMode::absolute;
            model.update (tracks, 1033, settings);
            expectWithinAbsoluteError (find (model.getSnapshot(), "Kick")->depthValue, -12.0f, 1.0e-4f);
        }

        beginTest ("Model: buses are wireframe and don't set the 0 dB reference; stale tracks greyed; hidden tracks left out");
        {
            StageModel model;
            StageSettings settings;
            auto bus = makeTrack (3, "Drum Bus", -8.0f, 0.0f);
            bus.data.flags = link::flagBus;
            auto stale = makeTrack (4, "Old", -10.0f, 0.2f);
            stale.stale = true;
            std::vector<link::LinkedTrack> tracks { makeTrack (1, "Kick", -12.0f, 0.0f), bus, stale, makeTrack (5, "Hidden", -5.0f, 0.0f) };
            settings.hidden.insert (toTrackId (tracks[3].data.id));

            model.update (tracks, 1000, settings);
            const auto& snap = model.getSnapshot();
            expectEquals ((int) snap.tracks.size(), 3);
            expectEquals (snap.referenceLufs, -12.0f);
            expect (find (snap, "Drum Bus")->bus);
            expect (find (snap, "Old")->inactive);
            expect (find (snap, "Hidden") == nullptr);

            settings.hasHighlight = true;
            settings.highlighted = toTrackId (tracks[0].data.id);
            model.update (tracks, 1033, settings);
            expect (find (model.getSnapshot(), "Kick")->highlighted);
            expect (find (model.getSnapshot(), "Drum Bus")->dimmed);
        }

        beginTest ("Model: clipping shows a red ring for 2 seconds");
        {
            StageModel model;
            StageSettings settings;
            auto t = makeTrack (1, "Snare", -12.0f, 0.0f);
            std::vector<link::LinkedTrack> tracks { t };
            model.update (tracks, 1000, settings);
            expectEquals (model.getSnapshot().tracks[0].clipRing, 0.0f);

            tracks[0].data.peakDb[0] = 0.2f;   // a sample over 0 dBFS
            model.update (tracks, 1033, settings);
            expectEquals (model.getSnapshot().tracks[0].clipRing, 1.0f);

            tracks[0].data.peakDb[0] = -6.0f;
            model.update (tracks, 2500, settings);
            expectEquals (model.getSnapshot().tracks[0].clipRing, 1.0f);   // still held at 1.5 s
            model.update (tracks, 2900, settings);
            expect (model.getSnapshot().tracks[0].clipRing > 0.0f && model.getSnapshot().tracks[0].clipRing < 1.0f);   // fading
            model.update (tracks, 3040, settings);
            expectEquals (model.getSnapshot().tracks[0].clipRing, 0.0f);   // gone after 2 s
        }

        beginTest ("Model: trails keep the last 3 seconds of movement, only when switched on");
        {
            StageModel model;
            StageSettings settings;
            std::vector<link::LinkedTrack> tracks { makeTrack (1, "Lead", -12.0f, -1.0f) };
            model.update (tracks, 1000, settings);
            expect (model.getSnapshot().tracks[0].trail.empty());

            settings.trails = true;
            std::uint64_t now = 1000;

            for (int i = 0; i < 300; ++i)   // 10 s at 30 updates per second, panning across
            {
                now += 33;
                tracks[0].data.displayPan = -1.0f + (float) i / 150.0f;
                model.update (tracks, now, settings);
            }

            const auto& trail = model.getSnapshot().tracks[0].trail;
            expect (trail.size() >= 85 && trail.size() <= 95, "trail points: " + juce::String ((int) trail.size()));
            expect (trail.front().ageSeconds <= StageModel::trailSeconds);
            expectEquals (trail.back().ageSeconds, 0.0f);
            expect (trail.front().position.x < trail.back().position.x);   // it moved right

            settings.trails = false;
            model.update (tracks, now + 33, settings);
            expect (model.getSnapshot().tracks[0].trail.empty());
        }

        beginTest ("Settings: depth range and what drives depth (short-term LUFS / RMS / peak)");
        {
            expectWithinAbsoluteError (depthRangeFor (DepthMode::relative, 18.0f).backDb, -18.0f, 1.0e-4f);
            expectWithinAbsoluteError (depthRangeFor (DepthMode::absolute, 48.0f).frontDb, -6.0f, 1.0e-4f);
            expectWithinAbsoluteError (depthRangeFor (DepthMode::absolute, 48.0f).backDb, -54.0f, 1.0e-4f);
            expectWithinAbsoluteError (depthRangeFor (DepthMode::relative, 1000.0f).backDb, -60.0f, 1.0e-4f);   // clamped

            StageModel model;
            StageSettings settings;
            // A: quieter in LUFS but hotter in RMS and peak than B.
            std::vector<link::LinkedTrack> tracks { makeTrack (1, "A", -20.0f, 0.0f, 0.0f, -8.0f, -1.0f),
                                                    makeTrack (2, "B", -14.0f, 0.0f, 0.0f, -18.0f, -12.0f) };

            settings.depthSpanDb = 18.0f;
            model.update (tracks, 1000, settings);
            expectWithinAbsoluteError (find (model.getSnapshot(), "A")->depthValue, -6.0f, 1.0e-4f);
            expectWithinAbsoluteError (find (model.getSnapshot(), "A")->position.z, g.halfDepth - 2.0f * g.halfDepth * (6.0f / 18.0f), 1.0e-3f);

            settings.depthSource = DepthSource::rms;
            model.update (tracks, 1033, settings);
            expectWithinAbsoluteError (find (model.getSnapshot(), "A")->depthValue, 0.0f, 1.0e-4f);     // loudest by RMS
            expectWithinAbsoluteError (find (model.getSnapshot(), "B")->depthValue, -10.0f, 1.0e-4f);

            settings.depthSource = DepthSource::peak;
            model.update (tracks, 1066, settings);
            expectWithinAbsoluteError (find (model.getSnapshot(), "B")->depthValue, -11.0f, 1.0e-4f);   // held peaks -1 vs -12

            settings.depthMode = DepthMode::absolute;
            model.update (tracks, 1100, settings);
            expectWithinAbsoluteError (find (model.getSnapshot(), "A")->depthValue, -1.0f, 1.0e-4f);
        }

        beginTest ("Speed: 64 and 128 tracks (trails, targets, labels) fit easily in a 60 fps frame");
        {
            for (int count : { 64, 128 })
            {
                StageModel model;
                StageSettings settings;
                settings.trails = true;
                std::vector<link::LinkedTrack> tracks;
                juce::Random rnd (5);

                for (int i = 0; i < count; ++i)
                {
                    auto t = makeTrack ((std::uint8_t) 0, "Track", -10.0f - 25.0f * rnd.nextFloat(), rnd.nextFloat() * 2.0f - 1.0f,
                                        rnd.nextFloat());
                    t.data.id[0] = (std::uint8_t) i;
                    t.data.id[1] = 0x5a;
                    juce::String ("Track " + juce::String (i + 1)).copyToUTF8 (t.data.name, sizeof (t.data.name));
                    tracks.push_back (t);

                    TrackId id {};
                    std::memcpy (id.data(), t.data.id, id.size());
                    settings.targets[id] = { t.data.shortTermLufs + 2.0f, 0.0f };
                }

                std::uint64_t now = 1000;
                for (int i = 0; i < 100; ++i)   // fill the trails (3 s)
                {
                    for (auto& t : tracks)
                        t.data.displayPan = juce::jlimit (-1.0f, 1.0f, t.data.displayPan + 0.01f * (rnd.nextFloat() - 0.5f));
                    model.update (tracks, now += 33, settings);
                }

                const auto start = juce::Time::getHighResolutionTicks();
                const int frames = 60;

                for (int i = 0; i < frames; ++i)
                    model.update (tracks, now += 33, settings);

                const double modelMs = 1000.0 * juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - start) / frames;
                expectEquals ((int) model.getSnapshot().tracks.size(), count);

                // Worst case for labels: every sphere and target label piled into one corner.
                std::vector<LabelBox> boxes;
                for (int i = 0; i < count * 2; ++i)
                {
                    LabelBox b;
                    b.x = 400.0f + rnd.nextFloat() * 300.0f; b.y = 300.0f + rnd.nextFloat() * 100.0f;
                    b.w = 120.0f; b.h = 34.0f; b.priority = rnd.nextInt (1000);
                    boxes.push_back (b);
                }

                const auto start2 = juce::Time::getHighResolutionTicks();
                for (int i = 0; i < frames; ++i)
                    placeLabels (boxes, 1920.0f, 1080.0f, 140.0f);
                const double labelMs = 1000.0 * juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - start2) / frames;

                logMessage (juce::String (count) + " tracks: model " + juce::String (modelMs, 3) + " ms (30x/s), labels "
                            + juce::String (labelMs, 3) + " ms per frame");
                expect (modelMs < 2.0, "model update too slow: " + juce::String (modelMs) + " ms");
                expect (labelMs < 2.0, "label placement too slow: " + juce::String (labelMs) + " ms");
            }
        }

        beginTest ("Model: tracks that disappear are forgotten");
        {
            StageModel model;
            StageSettings settings;
            std::vector<link::LinkedTrack> tracks { makeTrack (1, "A", -12.0f, 0.0f), makeTrack (2, "B", -14.0f, 0.0f) };
            model.update (tracks, 1000, settings);
            tracks.pop_back();
            model.update (tracks, 1033, settings);
            expectEquals ((int) model.getSnapshot().tracks.size(), 1);
        }
    }
};

static StageTests stageTests;
}
