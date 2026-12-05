// Unit tests for the mixing tools: targets, apply/nudge, hold, snapshots (saved state),
// pan crowding, left/right weight, mono fold, shortcuts, and how the stage shows them.
#include <juce_core/juce_core.h>
#include "Master/MixToolsState.h"
#include "Master/Stage/StageModel.h"

namespace stu::tools
{
namespace
{
    link::LinkedTrack makeTrack (std::uint8_t idByte, const char* name, float lufs, float pan,
                                 float rmsL = -20.0f, float rmsR = -20.0f, float correlation = 1.0f, std::uint32_t flags = 0)
    {
        link::LinkedTrack t;
        t.data = {};
        std::memset (t.data.id, idByte, sizeof (t.data.id));
        juce::String (name).copyToUTF8 (t.data.name, sizeof (t.data.name));
        t.data.shortTermLufs = t.data.displayShortTermLufs = lufs;
        t.data.pan = t.data.displayPan = pan;
        t.data.displayRmsDb[0] = t.data.rmsDb[0] = rmsL;
        t.data.displayRmsDb[1] = t.data.rmsDb[1] = rmsR;
        t.data.correlation = t.data.displayCorrelation = correlation;
        t.data.peakHoldDb[0] = t.data.peakHoldDb[1] = -10.0f;
        t.data.peakDb[0] = t.data.peakDb[1] = -12.0f;
        t.data.flags = flags;
        t.route = link::Route::sameProcess;
        return t;
    }

    TrackKey key (std::uint8_t b)
    {
        TrackKey k;
        k.fill (b);
        return k;
    }

    const stage::StageTrack* find (const stage::StageSnapshot& s, const char* name)
    {
        for (const auto& t : s.tracks)
            if (t.name == name)
                return &t;
        return nullptr;
    }
}

class MixToolsTests final : public juce::UnitTest
{
public:
    MixToolsTests() : juce::UnitTest ("Mixing tools (targets, hold, snapshots, crowding, mono)", "Stu-Stu-Studio") {}

    void runTest() override
    {
        //======================================================================
        beginTest ("Target: the change needed and its label, e.g. \"+2.5 dB, pan R15 -> R30\"");
        {
            const Tolerance tol;
            const auto c = checkTarget (-20.0f, 0.15f, { -17.5f, 0.30f }, tol);
            expect (c.valid);
            expectWithinAbsoluteError (c.deltaDb, 2.5f, 1.0e-4f);
            expect (! c.levelOk && ! c.panOk && ! c.ok);
            expectEquals (juce::String::fromUTF8 (describeChange (c).c_str()), juce::String::fromUTF8 ("+2.5 dB, pan R15 \xe2\x86\x92 R30"));

            const auto down = checkTarget (-10.0f, -0.2f, { -13.2f, 0.0f }, tol);
            expectEquals (juce::String (describeChange (down).substr (0, 12)), juce::String ("-3.2 dB, pan"));
            expect (juce::String::fromUTF8 (describeChange (down).c_str()).endsWith ("L20 \xe2\x86\x92 C"));
        }

        beginTest ("Target: green within tolerance (default +/-0.5 dB, +/-3 pan), and the tolerance is adjustable");
        {
            Tolerance tol;
            expect (checkTarget (-20.0f, 0.10f, { -20.4f, 0.12f }, tol).ok);
            expect (checkTarget (-20.0f, 0.10f, { -20.5f, 0.13f }, tol).ok);       // exactly at the edge
            expect (! checkTarget (-20.0f, 0.10f, { -20.6f, 0.10f }, tol).ok);     // level 0.6 dB off
            expect (! checkTarget (-20.0f, 0.10f, { -20.0f, 0.14f }, tol).ok);     // pan 4 points off
            expectEquals (juce::String (describeChange (checkTarget (-20.0f, 0.1f, { -20.2f, 0.1f }, tol))), juce::String ("on target"));

            const auto panOnly = checkTarget (-20.0f, 0.0f, { -20.2f, 0.5f }, tol);
            expect (panOnly.levelOk && ! panOnly.panOk);
            expect (juce::String::fromUTF8 (describeChange (panOnly).c_str()).startsWith ("level OK, pan C"));

            tol.db = 1.0f;
            tol.panPoints = 5.0f;
            expect (checkTarget (-20.0f, 0.10f, { -20.9f, 0.14f }, tol).ok);
            expect (! checkTarget (-20.0f, 0.10f, { -21.2f, 0.10f }, tol).ok);
        }

        beginTest ("Target: no signal = no level comparison");
        {
            const auto c = checkTarget (-100.0f, 0.0f, { -20.0f, 0.0f }, {});
            expect (! c.valid && ! c.ok);
            expectEquals (juce::String (describeChange (c)), juce::String ("no signal"));
        }

        beginTest ("Apply: Volume moves by exactly the difference; Pan by the pan difference; range limits");
        {
            const auto c = checkTarget (-20.0f, 0.15f, { -17.5f, 0.30f }, {});
            const auto p = planApply (-3.0f, 0.10f, c);
            expectWithinAbsoluteError (p.volumeDb, -0.5f, 1.0e-4f);
            expectWithinAbsoluteError (p.panSetting, 0.25f, 1.0e-4f);
            expect (! p.outOfRange);

            // Needs more than +12 dB: stops at +12 and says so.
            const auto big = planApply (8.0f, 0.0f, checkTarget (-30.0f, 0.0f, { -20.0f, 0.0f }, {}));
            expectWithinAbsoluteError (big.volumeDb, 12.0f, 1.0e-4f);
            expectWithinAbsoluteError (big.wantedVolumeDb, 18.0f, 1.0e-4f);
            expect (big.outOfRange);

            // Below -60 dB (= silence) is also out of range.
            const auto low = planApply (-55.0f, 0.0f, checkTarget (-20.0f, 0.0f, { -30.0f, 0.0f }, {}));
            expectWithinAbsoluteError (low.volumeDb, -60.0f, 1.0e-4f);
            expect (low.outOfRange);

            // Pan is limited to L100..R100.
            expectWithinAbsoluteError (planApply (0.0f, 0.9f, checkTarget (-20.0f, 0.5f, { -20.0f, 1.0f }, {})).panSetting, 1.0f, 1.0e-5f);
        }

        beginTest ("Apply: the pan nudge converges for a track that doesn't follow the knob one-for-one");
        {
            // A made-up stereo track whose measured pan is 0.6 x the knob (like a balance law on wide material).
            const auto measured = [] (float knob) { return 0.6f * knob; };
            const float target = 0.3f;
            float knob = 0.0f;
            knob = planApply (0.0f, knob, checkTarget (-20.0f, measured (knob), { -20.0f, target }, {})).panSetting;

            int nudges = 0;

            while (std::abs (measured (knob) - target) * 100.0f > 3.0f && nudges < maxPanNudges)
            {
                knob = nudgePan (knob, measured (knob), target);
                ++nudges;
            }

            expect (std::abs (measured (knob) - target) * 100.0f <= 3.0f, "pan within tolerance after <= 3 nudges");
            expect (nudges <= maxPanNudges);
        }

        //======================================================================
        beginTest ("Hold: energy average of loudness, loudness-weighted pan, over 5 s / 30 s / since reset");
        {
            HoldAverager h;
            std::uint64_t t = 1000;

            // 10 s at -20 LUFS panned L50, then 4 s at -10 LUFS panned R50 (30 updates per second).
            for (int i = 0; i < 300; ++i, t += 33)
                h.add (t, { -20.0f, -18.0f, -0.5f, 0.2f });
            for (int i = 0; i < 120; ++i, t += 33)
                h.add (t, { -10.0f, -8.0f, 0.5f, 0.6f });

            // Last 5 s: ~1 s of the first part + 4 s of the second.
            const auto a5 = h.average (HoldWindow::seconds5);
            const double e5 = (30.0 * std::pow (10.0, -2.0) + 120.0 * std::pow (10.0, -1.0)) / 150.0;
            expectWithinAbsoluteError (a5.lufs, (float) (10.0 * std::log10 (e5)), 0.25f);
            expect (a5.pan > 0.4f, "loud right part dominates the weighted pan");

            // Since reset (everything): energy average, not dB average.
            const auto all = h.average (HoldWindow::sinceReset);
            const double eAll = (300.0 * 0.01 + 120.0 * 0.1) / 420.0;
            expectWithinAbsoluteError (all.lufs, (float) (10.0 * std::log10 (eAll)), 0.05f);
            const float panExpected = (float) ((300.0 * 0.01 * -0.5 + 120.0 * 0.1 * 0.5) / (300.0 * 0.01 + 120.0 * 0.1));
            expectWithinAbsoluteError (all.pan, panExpected, 0.01f);
            expect (all.lufs > -16.0f && all.lufs < -14.0f, "averaging dB numbers would give -17.1; energy gives ~-14.5");

            // 30 s holds everything so far (14 s).
            expectWithinAbsoluteError (h.average (HoldWindow::seconds30).lufs, all.lufs, 0.05f);

            // After 40 s of silence, 30 s window is silent, but pan keeps its last value.
            for (int i = 0; i < 1200; ++i, t += 33)
                h.add (t, { -100.0f, -100.0f, 0.0f, 0.0f });

            const auto silent = h.average (HoldWindow::seconds30);
            expect (silent.lufs <= -99.0f);
            expectWithinAbsoluteError (silent.pan, 0.5f, 1.0e-4f);

            h.resetSinceReset();
            expect (h.average (HoldWindow::sinceReset).lufs <= -99.0f);
            h.add (t, { -23.0f, -20.0f, 0.1f, 0.0f });
            expectWithinAbsoluteError (h.average (HoldWindow::sinceReset).lufs, -23.0f, 1.0e-3f);
        }

        beginTest ("Hold: a steady signal averages to itself");
        {
            HoldAverager h;
            for (int i = 0; i < 2000; ++i)
                h.add ((std::uint64_t) i * 33, { -14.0f, -12.0f, 0.25f, 0.4f });

            for (const auto w : { HoldWindow::seconds5, HoldWindow::seconds30, HoldWindow::sinceReset })
            {
                const auto a = h.average (w);
                expectWithinAbsoluteError (a.lufs, -14.0f, 0.01f);
                expectWithinAbsoluteError (a.levelDb, -12.0f, 0.01f);
                expectWithinAbsoluteError (a.pan, 0.25f, 1.0e-4f);
                expectWithinAbsoluteError (a.width, 0.4f, 1.0e-4f);
            }

            expectWithinAbsoluteError (h.coveredSeconds (HoldWindow::seconds5, 1999 * 33), 5.0f, 0.05f);
        }

        //======================================================================
        beginTest ("Pan crowding: 3+ loud tracks within 10 pan points are found; quiet ones and buses don't count");
        {
            std::vector<CrowdInput> in {
                { 0.00f, -12.0f }, { 0.03f, -14.0f }, { -0.04f, -15.0f }, { 0.05f, -16.0f },  // 4 loud around C
                { 0.02f, -40.0f },                                                            // quiet: ignored
                { 0.01f, -10.0f, false },                                                     // bus: ignored
                { -0.8f, -13.0f }, { 0.7f, -13.0f }
            };

            const auto crowds = findCrowds (in);
            expectEquals ((int) crowds.size(), 1);
            expectEquals ((int) crowds[0].members.size(), 4);
            expectEquals (juce::String (describeCrowd (crowds[0])), juce::String ("4 loud tracks around C"));

            // Spread out: no warning.
            std::vector<CrowdInput> spread { { -0.5f, -12.0f }, { 0.0f, -12.0f }, { 0.5f, -12.0f }, { 0.2f, -13.0f } };
            expect (findCrowds (spread).empty());

            // Two loud tracks only: no warning.
            std::vector<CrowdInput> two { { 0.0f, -12.0f }, { 0.02f, -12.0f } };
            expect (findCrowds (two).empty());

            // Two separate crowds.
            std::vector<CrowdInput> both { { -0.5f, -12.0f }, { -0.48f, -12.0f }, { -0.45f, -12.0f },
                                           { 0.6f, -12.0f }, { 0.62f, -13.0f }, { 0.65f, -14.0f } };
            const auto c2 = findCrowds (both);
            expectEquals ((int) c2.size(), 2);
        }

        beginTest ("Left / right weight: centred = 50/50; hard left = 100/0; energy-weighted");
        {
            expectWithinAbsoluteError (leftWeight ({ { 0.0f, -14.0f } }), 0.5f, 1.0e-4f);
            expectWithinAbsoluteError (leftWeight ({ { -1.0f, -14.0f } }), 1.0f, 1.0e-4f);
            expectWithinAbsoluteError (leftWeight ({ { -1.0f, -14.0f }, { 1.0f, -14.0f } }), 0.5f, 1.0e-4f);
            // Left track 3 dB louder than the right one: 2/3 on the left.
            expectWithinAbsoluteError (leftWeight ({ { -1.0f, -11.0f }, { 1.0f, -14.0f } }), 0.666f, 0.01f);
            expect (leftWeight ({ { 0.0f, -14.0f, false } }) < 0.0f, "nothing counted -> no value");
        }

        //======================================================================
        beginTest ("Mono fold: centred mono = no loss; wide uncorrelated ~-3 dB; opposite phase = big loss");
        {
            const auto centred = monoFold (-20.0f, -20.0f, 1.0f);
            expect (centred.valid);
            expectWithinAbsoluteError (centred.lossDb, 0.0f, 1.0e-3f);
            expectEquals (centred.severity, 0);

            const auto wide = monoFold (-20.0f, -20.0f, 0.0f);
            expectWithinAbsoluteError (wide.lossDb, -3.01f, 0.02f);
            expectEquals (wide.severity, 0);   // normal for wide sounds

            const auto hardLeft = monoFold (-20.0f, -100.0f, 0.0f);
            expectWithinAbsoluteError (hardLeft.lossDb, -3.01f, 0.02f);

            const auto partly = monoFold (-20.0f, -20.0f, -0.15f);
            expectWithinAbsoluteError (partly.lossDb, (float) (10.0 * std::log10 (0.425)), 0.02f);
            expectEquals (partly.severity, 1);   // orange

            const auto phase = monoFold (-20.0f, -20.0f, -0.9f);
            expect (phase.phaseProblem);
            expectEquals (phase.severity, 2);    // red
            expect (phase.lossDb < -10.0f);

            const auto cancel = monoFold (-20.0f, -20.0f, -1.0f);
            expectWithinAbsoluteError (cancel.lossDb, -monoMaxLossDb, 1.0e-3f);

            expect (! monoFold (-100.0f, -100.0f, 1.0f).valid);
        }

        //======================================================================
        beginTest ("Shortcuts: 1-3, T, H, S, M, F only as plain keys; everything else goes back to the DAW");
        {
            expect (shortcutFor ('1', false, false, false, false) == Shortcut::cameraFront);
            expect (shortcutFor ('2', false, false, false, false) == Shortcut::cameraTop);
            expect (shortcutFor ('3', false, false, false, false) == Shortcut::cameraFree);
            expect (shortcutFor ('t', false, false, false, false) == Shortcut::setTarget);
            expect (shortcutFor ('T', false, false, false, false) == Shortcut::setTarget);   // caps lock
            expect (shortcutFor ('h', false, false, false, false) == Shortcut::hold);
            expect (shortcutFor ('s', false, false, false, false) == Shortcut::snapshot);
            expect (shortcutFor ('m', false, false, false, false) == Shortcut::monoFold);
            expect (shortcutFor ('f', false, false, false, false) == Shortcut::fitToScreen);
            expect (shortcutFor ('c', false, false, false, false) == Shortcut::screenshot);   // 1.1
            expect (shortcutFor ('c', true, false, false, false) == Shortcut::none);          // Ctrl+C = the DAW's copy

            expect (shortcutFor ('s', true, false, false, false) == Shortcut::none);    // Ctrl+S = the DAW's save
            expect (shortcutFor ('S', false, false, false, true) == Shortcut::none);    // Shift+S
            expect (shortcutFor ('m', false, true, false, false) == Shortcut::none);    // Alt+M
            expect (shortcutFor ('1', false, false, true, false) == Shortcut::none);    // Cmd+1
            expect (shortcutFor (' ', false, false, false, false) == Shortcut::none);   // Space = play
            expect (shortcutFor ('r', false, false, false, false) == Shortcut::none);
            expect (shortcutFor ('4', false, false, false, false) == Shortcut::none);
            expect (shortcutFor (0, false, false, false, false) == Shortcut::none);
            expect (shortcutFor ('?', false, false, false, true) == Shortcut::help);    // Shift+/ on most keyboards
            expect (shortcutFor ('?', false, false, false, false) == Shortcut::help);
            expect (shortcutFor ('?', true, false, false, true) == Shortcut::none);     // Ctrl+? stays the DAW's
        }

        //======================================================================
        beginTest ("Saved state: targets, tolerances, hold, mono fold, snapshots and overlay survive a save/load");
        {
            MixToolsState st;
            st.targets[key (1)] = { -17.5f, 0.3f };
            st.targets[key (2)] = { -22.0f, -1.0f };
            st.tolerance = { 1.0f, 5.0f };
            st.holdOn = true;
            st.holdWindow = HoldWindow::seconds30;
            st.monoFold = true;

            Snapshot verse;
            verse.name = "Verse";
            verse.tracks.push_back ({ key (1), "Vocals & \"lead\" <1>", 0xffff8800, -18.0f, 0.1f, 0.3f, -20.0f });
            verse.tracks.push_back ({ key (2), juce::String::fromUTF8 ("Bass \xe2\x99\xab"), 0, -15.5f, 0.0f, 0.0f, -14.0f });
            st.snapshots.push_back (verse);
            Snapshot chorus;
            chorus.name = "Before vocal fix";
            st.snapshots.push_back (chorus);
            st.overlay = "Verse";

            const auto xmlText = toXml (st)->toString();
            const auto parsed = juce::parseXML (xmlText);
            const auto back = fromXml (parsed.get());
            expect (back == st, "round trip");
            expectEquals (back.snapshots[0].tracks[0].name, juce::String ("Vocals & \"lead\" <1>"));
            expectEquals ((int) back.snapshots[0].tracks[0].colourARGB, (int) 0xffff8800);

            // Missing state = defaults (older projects open fine).
            const auto empty = fromXml (nullptr);
            expect (empty.targets.empty() && ! empty.holdOn && ! empty.monoFold && empty.snapshots.empty());
            expectWithinAbsoluteError (empty.tolerance.db, 0.5f, 1.0e-6f);
            expectWithinAbsoluteError (empty.tolerance.panPoints, 3.0f, 1.0e-6f);

            // Junk is cleaned up: bad IDs dropped, values limited, unknown overlay cleared.
            juce::XmlElement junk ("MixTools");
            junk.setAttribute ("targetToleranceDb", 999.0);
            junk.setAttribute ("snapshotOverlay", "Nope");
            auto* bad = junk.createNewChildElement ("Target");
            bad->setAttribute ("id", "xyz");
            auto* ok = junk.createNewChildElement ("Target");
            ok->setAttribute ("id", keyToHex (key (7)));
            ok->setAttribute ("pan", 5.0);
            const auto cleaned = fromXml (&junk);
            expectEquals ((int) cleaned.targets.size(), 1);
            expectWithinAbsoluteError (cleaned.targets.at (key (7)).pan, 1.0f, 1.0e-6f);
            expectWithinAbsoluteError (cleaned.tolerance.db, 6.0f, 1.0e-6f);
            expect (cleaned.overlay.isEmpty());
        }

        beginTest ("Snapshot names: trimmed, at most 40 characters, made unique, and a default when empty");
        {
            MixToolsState st;
            expectEquals (uniqueSnapshotName (st, "  Verse  "), juce::String ("Verse"));
            expectEquals (uniqueSnapshotName (st, ""), juce::String ("Snapshot 1"));
            st.snapshots.push_back ({ "Verse", {} });
            expectEquals (uniqueSnapshotName (st, "Verse"), juce::String ("Verse 2"));
            st.snapshots.push_back ({ "Verse 2", {} });
            expectEquals (uniqueSnapshotName (st, "Verse"), juce::String ("Verse 3"));
            expect (uniqueSnapshotName (st, juce::String::repeatedString ("x", 100)).length() <= maxSnapshotNameLength);
        }

        //======================================================================
        beginTest ("Stage: target ghost position, green when on target, 'applying...' after Apply");
        {
            stage::StageModel model;
            stage::StageSettings settings;
            settings.depthMode = stage::DepthMode::absolute;
            std::vector<link::LinkedTrack> tracks { makeTrack (1, "Vox", -20.0f, 0.15f), makeTrack (2, "Bass", -14.0f, 0.0f) };
            settings.targets[key (1)] = { -17.5f, 0.30f };
            model.update (tracks, 1000, settings);

            const auto* vox = find (model.getSnapshot(), "Vox");
            const auto* bass = find (model.getSnapshot(), "Bass");
            expect (vox != nullptr && vox->hasTarget && ! vox->targetOk);
            expect (bass != nullptr && ! bass->hasTarget);
            const auto& g = model.getSnapshot().geometry;
            const auto range = stage::depthRangeFor (stage::DepthMode::absolute);
            expectWithinAbsoluteError (vox->targetPosition.x, stage::panToX (0.30f, g), 1.0e-4f);
            expectWithinAbsoluteError (vox->targetPosition.z, stage::loudnessToZ (-17.5f, range, g), 1.0e-4f);
            expectEquals (vox->targetText, juce::String::fromUTF8 ("+2.5 dB, pan R15 \xe2\x86\x92 R30"));

            // The track moves to the target: green.
            tracks[0] = makeTrack (1, "Vox", -17.6f, 0.31f);
            model.update (tracks, 1033, settings);
            vox = find (model.getSnapshot(), "Vox");
            expect (vox->targetOk);
            expectEquals (vox->targetText, juce::String ("on target"));

            // Applying (not yet there): says so.
            tracks[0] = makeTrack (1, "Vox", -20.0f, 0.15f);
            settings.applying.insert (key (1));
            model.update (tracks, 1066, settings);
            expect (find (model.getSnapshot(), "Vox")->targetText.startsWith ("applying"));

            // Relative mode: the ghost sits relative to the loudest track.
            settings.applying.clear();
            settings.depthMode = stage::DepthMode::relative;
            model.update (tracks, 1100, settings);
            vox = find (model.getSnapshot(), "Vox");
            const auto rel = stage::depthRangeFor (stage::DepthMode::relative);
            expectWithinAbsoluteError (vox->targetPosition.z, stage::loudnessToZ (-17.5f - (-14.0f), rel, g), 1.0e-4f);
        }

        beginTest ("Stage: zToLoudness / xToPan undo the mapping (used when dragging a ghost)");
        {
            const stage::StageGeometry g;
            for (const auto mode : { stage::DepthMode::relative, stage::DepthMode::absolute })
            {
                const auto r = stage::depthRangeFor (mode);
                for (float v = r.backDb; v <= r.frontDb; v += 1.5f)
                    expectWithinAbsoluteError (stage::zToLoudness (stage::loudnessToZ (v, r, g), r, g), v, 1.0e-3f);
            }
            expectWithinAbsoluteError (stage::xToPan (stage::panToX (-0.37f, g), g), -0.37f, 1.0e-5f);

            // Ray straight down onto the floor.
            stage::Vec3 hit;
            expect (stage::rayPlaneY ({ { 1.0f, 10.0f, 2.0f }, { 0.0f, -1.0f, 0.0f } }, 0.0f, hit));
            expectWithinAbsoluteError (hit.x, 1.0f, 1.0e-5f);
            expectWithinAbsoluteError (hit.z, 2.0f, 1.0e-5f);
            expect (! stage::rayPlaneY ({ { 0.0f, 10.0f, 0.0f }, { 0.0f, 1.0f, 0.0f } }, 0.0f, hit));
        }

        beginTest ("Stage: mono fold moves spheres back by their loss (the 0 dB reference stays the stereo one)");
        {
            stage::StageModel model;
            stage::StageSettings settings;
            std::vector<link::LinkedTrack> tracks { makeTrack (1, "Kick", -12.0f, 0.0f, -14.0f, -14.0f, 1.0f),
                                                    makeTrack (2, "Pad", -18.0f, 0.0f, -20.0f, -20.0f, 0.0f),
                                                    makeTrack (3, "Weird", -18.0f, 0.0f, -20.0f, -20.0f, -0.9f) };
            model.update (tracks, 1000, settings);
            const float padStereo = find (model.getSnapshot(), "Pad")->depthValue;

            settings.monoFold = true;
            model.update (tracks, 1033, settings);
            const auto& snap = model.getSnapshot();
            expect (snap.monoFold);
            expectWithinAbsoluteError (find (snap, "Kick")->depthValue, 0.0f, 1.0e-3f);
            expectWithinAbsoluteError (find (snap, "Pad")->depthValue, padStereo - 3.01f, 0.03f);
            expectEquals (find (snap, "Weird")->monoSeverity, 2);
            expect (find (snap, "Weird")->phaseProblem);
            expectWithinAbsoluteError (snap.referenceLufs, -12.0f, 1.0e-4f);
        }

        beginTest ("Stage: snapshot overlay = ghosts at the saved positions, joined to the current ones");
        {
            stage::StageModel model;
            stage::StageSettings settings;
            settings.depthMode = stage::DepthMode::absolute;

            Snapshot snap;
            snap.name = "Verse";
            snap.tracks.push_back ({ key (1), "Vox", 0xffff0000, -16.0f, -0.5f, 0.0f, -18.0f });
            snap.tracks.push_back ({ key (9), "Gone", 0, -20.0f, 0.5f, 0.0f, -22.0f });   // not connected now
            settings.overlay = &snap;

            std::vector<link::LinkedTrack> tracks { makeTrack (1, "Vox", -20.0f, 0.2f) };
            model.update (tracks, 1000, settings);
            const auto& s = model.getSnapshot();
            expectEquals (s.overlayName, juce::String ("Verse"));
            expectEquals ((int) s.ghosts.size(), 2);
            const auto& g = s.geometry;
            expectWithinAbsoluteError (s.ghosts[0].position.x, stage::panToX (-0.5f, g), 1.0e-4f);
            expect (s.ghosts[0].hasCurrent && ! s.ghosts[1].hasCurrent);

            // Hidden tracks have no ghost.
            settings.hidden.insert (key (9));
            model.update (tracks, 1033, settings);
            expectEquals ((int) model.getSnapshot().ghosts.size(), 1);
        }

        beginTest ("Stage: crowding marks and left/right weight come from the shown tracks");
        {
            stage::StageModel model;
            stage::StageSettings settings;
            std::vector<link::LinkedTrack> tracks { makeTrack (1, "Kick", -12.0f, 0.0f), makeTrack (2, "Bass", -13.0f, 0.02f),
                                                    makeTrack (3, "Vox", -12.5f, -0.03f), makeTrack (4, "Gtr", -14.0f, -0.9f) };
            model.update (tracks, 1000, settings);
            const auto& s = model.getSnapshot();
            expectEquals ((int) s.crowds.size(), 1);
            expectEquals (s.crowds[0].text, juce::String ("3 loud tracks around C"));
            expect (s.leftWeight > 0.5f, "the guitar on the left tips the weight left");

            // Hiding one of them removes the warning.
            settings.hidden.insert (key (2));
            model.update (tracks, 1033, settings);
            expect (model.getSnapshot().crowds.empty());
        }
    }
};

static MixToolsTests mixToolsTests;
}
