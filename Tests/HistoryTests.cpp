// Unit tests for pause / slow motion (1.2): the history ring buffer, blending between frames,
// the replay clock (pause, speeds, [ ], live), calm-motion smoothing, bars and beats.
#include <juce_core/juce_core.h>
#include "Master/History.h"
#include "Master/MixTools.h"

namespace stu::history
{
namespace
{
    link::LinkedTrack makeTrack (std::uint8_t idByte, const char* name, float lufs, float pan, float width = 0.0f,
                                 std::uint32_t colour = 0xff336699, std::uint32_t flags = 0)
    {
        link::LinkedTrack t;
        t.data = {};
        std::memset (t.data.id, idByte, sizeof (t.data.id));
        juce::String (name).copyToUTF8 (t.data.name, sizeof (t.data.name));
        t.data.colourARGB = colour;
        t.data.shortTermLufs = t.data.displayShortTermLufs = lufs;
        t.data.displayRmsDb[0] = lufs + 3.0f;
        t.data.displayRmsDb[1] = lufs + 2.0f;
        t.data.pan = t.data.displayPan = pan;
        t.data.width = t.data.displayWidth = width;
        t.data.displayCorrelation = 0.5f;
        t.data.peakHoldDb[0] = t.data.peakHoldDb[1] = lufs + 10.0f;
        t.data.peakDb[0] = t.data.peakDb[1] = lufs + 8.0f;
        t.data.volumeDb = -1.5f;
        t.data.panSetting = 0.25f;
        t.data.flags = flags;
        t.route = link::Route::sharedMemory;
        return t;
    }

    MeterValues makeMaster (float lufs)
    {
        MeterValues m;
        m.shortTermLufs = m.displayShortTermLufs = lufs;
        m.integratedLufs = lufs - 1.0f;
        m.truePeakMaxDb = lufs + 12.0f;
        return m;
    }
}

class HistoryTests final : public juce::UnitTest
{
public:
    HistoryTests() : juce::UnitTest ("Pause and slow motion: history, replay, calm motion", "Stu-Stu-Studio") {}

    void runTest() override
    {
        beginTest ("The buffer is allocated once, sized by the length, and can be released");
        {
            HistoryRecorder h;
            expect (! h.isAllocated());
            h.record (1000, {}, nullptr, {}, {});   // not allocated: ignored, no crash
            expect (h.isEmpty());

            h.setLengthSeconds (HistoryRecorder::defaultSeconds);
            expect (h.isAllocated());
            expectEquals (h.getLengthSeconds(), 60);
            const auto bytes60 = h.getMemoryBytes();
            expect (bytes60 > (size_t) (60 * 30 * 128 * sizeof (HistoryRecorder::Sample)) - 1);

            h.setLengthSeconds (5);     // below the minimum
            expectEquals (h.getLengthSeconds(), HistoryRecorder::minSeconds);
            h.setLengthSeconds (100000);
            expectEquals (h.getLengthSeconds(), HistoryRecorder::maxSeconds);
            expect (h.getMemoryBytes() > bytes60 * 4);

            h.setLengthSeconds (0);
            expect (! h.isAllocated());
            expectEquals ((int) h.getMemoryBytes(), 0);
        }

        beginTest ("Recording frames: exact values back, in time order, older times ignored");
        {
            HistoryRecorder h;
            h.setLengthSeconds (10);
            std::vector<link::LinkedTrack> tracks { makeTrack (1, "Kick", -12.0f, 0.0f), makeTrack (2, "Pad", -20.5f, -0.4f, 0.8f) };
            Playhead ph;
            ph.valid = ph.playing = ph.hasBars = true;
            ph.seconds = 12.5;
            ph.bar = 7;
            ph.beat = 2.5f;
            h.record (1000, tracks, nullptr, makeMaster (-14.0f), ph);
            h.record (1000, tracks, nullptr, makeMaster (-99.0f), ph);   // same time: ignored
            h.record (900, tracks, nullptr, makeMaster (-99.0f), ph);    // older: ignored
            expectEquals (h.getNumFrames(), 1);

            std::vector<link::LinkedTrack> out, shown;
            MeterValues m;
            Playhead p;
            expect (h.readAt (1000, out, shown, m, p));
            expectEquals ((int) out.size(), 2);
            expectEquals (juce::String (out[1].data.name), juce::String ("Pad"));
            expect (out[1].data.id[0] == 2 && out[1].data.colourARGB == 0xff336699u);
            expectWithinAbsoluteError (out[1].data.displayShortTermLufs, -20.5f, 0.01f);
            expectWithinAbsoluteError (out[1].data.displayPan, -0.4f, 0.0001f);
            expectWithinAbsoluteError (out[1].data.displayWidth, 0.8f, 0.0001f);
            expectWithinAbsoluteError (out[1].data.displayRmsDb[0], -17.5f, 0.01f);
            expectWithinAbsoluteError (out[1].data.peakHoldDb[1], -10.5f, 0.01f);
            expectWithinAbsoluteError (out[1].data.volumeDb, -1.5f, 0.01f);
            expectWithinAbsoluteError (out[1].data.panSetting, 0.25f, 0.0001f);
            expect (out[1].route == link::Route::sharedMemory && ! out[1].stale);
            expect (out[1].table == nullptr);   // a recording can't receive commands
            expectWithinAbsoluteError (m.shortTermLufs, -14.0f, 0.001f);
            expectWithinAbsoluteError (m.integratedLufs, -15.0f, 0.001f);
            expect (p.valid && p.hasBars && p.bar == 7);
            expectWithinAbsoluteError (p.beat, 2.5f, 0.001f);
            expectWithinAbsoluteError (shown[1].data.displayShortTermLufs, -20.5f, 0.01f);   // no Hold: the same
        }

        beginTest ("The ring wraps: only the last N seconds are kept, oldest first");
        {
            HistoryRecorder h;
            h.setLengthSeconds (10);   // 300 frames
            std::vector<link::LinkedTrack> tracks { makeTrack (1, "A", -20.0f, 0.0f) };

            for (int i = 0; i < 1000; ++i)
            {
                tracks[0].data.displayShortTermLufs = -60.0f + (float) (i % 50);
                h.record (10000 + (std::uint64_t) i * 33, tracks, nullptr, makeMaster ((float) -i * 0.01f), {});
            }

            expectEquals (h.getNumFrames(), 300);
            expect (h.getOldestTimeMs() == 10000 + 700 * 33);
            expect (h.getNewestTimeMs() == 10000 + 999 * 33);

            for (int k = 0; k < h.getNumFrames(); ++k)
                expect (h.getFrame (k).timeMs == 10000 + (std::uint64_t) (700 + k) * 33);

            std::vector<link::LinkedTrack> out, shown;
            MeterValues m;
            Playhead p;
            h.readAt ((double) (10000 + 850 * 33), out, shown, m, p);
            expectWithinAbsoluteError (out[0].data.displayShortTermLufs, -60.0f + (float) (850 % 50), 0.01f);
            expectWithinAbsoluteError (m.shortTermLufs, -8.5f, 0.001f);

            // Before the oldest / after the newest: clamped.
            h.readAt (0.0, out, shown, m, p);
            expectWithinAbsoluteError (m.shortTermLufs, -7.0f, 0.001f);
            h.readAt (1.0e12, out, shown, m, p);
            expectWithinAbsoluteError (m.shortTermLufs, -9.99f, 0.001f);

            expectEquals (h.findFrame (0.0), 0);
            expectEquals (h.findFrame (1.0e12), 299);
            expectEquals (h.findFrame ((double) (10000 + 850 * 33) + 10.0), 150);
        }

        beginTest ("Blending between frames makes slow motion smooth");
        {
            HistoryRecorder h;
            h.setLengthSeconds (10);
            std::vector<link::LinkedTrack> a { makeTrack (1, "Vox", -30.0f, -0.5f, 0.0f), makeTrack (2, "Bass", -18.0f, 0.0f) };
            std::vector<link::LinkedTrack> b { makeTrack (1, "Vox", -20.0f, 0.5f, 0.6f), makeTrack (2, "Bass", -18.0f, 0.0f) };
            h.record (1000, a, nullptr, makeMaster (-20.0f), {});
            h.record (1100, b, nullptr, makeMaster (-10.0f), {});

            std::vector<link::LinkedTrack> out, shown;
            MeterValues m;
            Playhead p;

            h.readAt (1025, out, shown, m, p);   // a quarter of the way
            expectWithinAbsoluteError (out[0].data.displayShortTermLufs, -27.5f, 0.02f);
            expectWithinAbsoluteError (out[0].data.displayPan, -0.25f, 0.001f);
            expectWithinAbsoluteError (out[0].data.displayWidth, 0.15f, 0.001f);
            expectWithinAbsoluteError (m.shortTermLufs, -17.5f, 0.01f);

            h.readAt (1050, out, shown, m, p);   // halfway
            expectWithinAbsoluteError (out[0].data.displayShortTermLufs, -25.0f, 0.02f);
            expectWithinAbsoluteError (out[0].data.displayPan, 0.0f, 0.001f);
            expectWithinAbsoluteError (out[1].data.displayShortTermLufs, -18.0f, 0.02f);

            // Monotonic: every step of a slow replay moves the same way (no jumps back).
            float last = -100.0f;
            for (int t = 1000; t <= 1100; t += 2)
            {
                h.readAt (t, out, shown, m, p);
                expect (out[0].data.displayShortTermLufs >= last - 0.001f);
                last = out[0].data.displayShortTermLufs;
            }

            // A track that appears: the nearest frame decides which tracks are there.
            std::vector<link::LinkedTrack> c { makeTrack (1, "Vox", -20.0f, 0.5f), makeTrack (2, "Bass", -18.0f, 0.0f),
                                               makeTrack (3, "Gtr", -24.0f, 0.7f) };
            h.record (1200, c, nullptr, makeMaster (-10.0f), {});
            h.readAt (1140, out, shown, m, p);
            expectEquals ((int) out.size(), 2);
            h.readAt (1160, out, shown, m, p);
            expectEquals ((int) out.size(), 3);
            expectWithinAbsoluteError (out[2].data.displayShortTermLufs, -24.0f, 0.02f);   // nothing to blend with

            // A gap in the recording (e.g. the computer was asleep): no blending across it.
            h.record (5000, a, nullptr, makeMaster (-40.0f), {});
            h.readAt (2000, out, shown, m, p);
            expectWithinAbsoluteError (m.shortTermLufs, -10.0f, 0.01f);
            h.readAt (4500, out, shown, m, p);
            expectWithinAbsoluteError (m.shortTermLufs, -40.0f, 0.01f);
        }

        beginTest ("A renamed or recoloured track keeps its history under the old name");
        {
            HistoryRecorder h;
            h.setLengthSeconds (10);
            h.record (1000, { makeTrack (1, "Gtr 1", -20.0f, 0.0f) }, nullptr, {}, {});
            h.record (1033, { makeTrack (1, "Lead guitar", -20.0f, 0.0f, 0.0f, 0xffff0000) }, nullptr, {}, {});
            std::vector<link::LinkedTrack> out, shown;
            MeterValues m;
            Playhead p;
            h.readAt (1000, out, shown, m, p);
            expectEquals (juce::String (out[0].data.name), juce::String ("Gtr 1"));
            h.readAt (1033, out, shown, m, p);
            expectEquals (juce::String (out[0].data.name), juce::String ("Lead guitar"));
            expect (out[0].data.colourARGB == 0xffff0000u);
        }

        beginTest ("Hold: the shown (averaged) values are recorded too");
        {
            HistoryRecorder h;
            h.setLengthSeconds (10);
            std::vector<link::LinkedTrack> live { makeTrack (1, "Snare", -10.0f, 0.2f) };
            auto held = live;
            held[0].data.displayShortTermLufs = -16.0f;
            held[0].data.displayPan = 0.1f;
            h.record (1000, live, &held, {}, {});
            std::vector<link::LinkedTrack> out, shown;
            MeterValues m;
            Playhead p;
            h.readAt (1000, out, shown, m, p);
            expect (h.getFrame (0).held);
            expectWithinAbsoluteError (out[0].data.displayShortTermLufs, -10.0f, 0.01f);
            expectWithinAbsoluteError (shown[0].data.displayShortTermLufs, -16.0f, 0.01f);
            expectWithinAbsoluteError (shown[0].data.displayPan, 0.1f, 0.0001f);
        }

        beginTest ("Flags, stale tracks and the 128-track limit");
        {
            HistoryRecorder h;
            h.setLengthSeconds (10);
            std::vector<link::LinkedTrack> tracks;

            for (int i = 0; i < 140; ++i)
                tracks.push_back (makeTrack ((std::uint8_t) i, "T", -20.0f, 0.0f, 0.0f, 0, link::flagBus | link::flagClipped));

            tracks[3].stale = true;
            h.record (1000, tracks, nullptr, {}, {});
            std::vector<link::LinkedTrack> out, shown;
            MeterValues m;
            Playhead p;
            h.readAt (1000, out, shown, m, p);
            expectEquals ((int) out.size(), HistoryRecorder::maxTracksPerFrame);
            expect (out[3].stale && ! out[4].stale);
            expect (out[0].data.flags == (link::flagBus | link::flagClipped));

            // Many frames of 128 tracks: the sample ring never overwrites a frame still kept.
            for (int i = 1; i < 700; ++i)
            {
                tracks[0].data.displayShortTermLufs = (float) -(i % 60);
                h.record (1000 + (std::uint64_t) i * 33, tracks, nullptr, {}, {});
            }

            for (int k = 0; k < h.getNumFrames(); k += 37)
            {
                h.readAt ((double) h.getFrame (k).timeMs, out, shown, m, p);
                const int i = (int) ((h.getFrame (k).timeMs - 1000) / 33);
                expectWithinAbsoluteError (out[0].data.displayShortTermLufs, (float) -(i % 60), 0.01f);
            }
        }

        beginTest ("16-bit storage: precise enough, silence and nonsense handled");
        {
            for (float db : { -100.0f, -60.0f, -23.456f, 0.0f, 6.02f })
                expectWithinAbsoluteError (HistoryRecorder::decode (HistoryRecorder::encode (db, true), true), db, 0.006f);

            for (float x : { -1.0f, -0.333f, 0.0f, 0.5f, 1.0f })
                expectWithinAbsoluteError (HistoryRecorder::decode (HistoryRecorder::encode (x, false), false), x, 0.00006f);

            expectWithinAbsoluteError (HistoryRecorder::decode (HistoryRecorder::encode (std::nanf (""), true), true), -100.0f, 0.01f);
            expectWithinAbsoluteError (HistoryRecorder::decode (HistoryRecorder::encode (-1.0e9f, true), true), -327.67f, 0.01f);
        }

        beginTest ("Replay clock: pause, play at 1x / 0.5x / 0.25x / 0.1x, seek, back to live");
        {
            ReplayClock c;
            expect (c.isLive());
            c.advance (100.0, 0.0, 1000.0);   // live: nothing happens
            expect (c.isLive());

            c.pause (5000.0);
            expect (c.state == ReplayState::paused);
            expectEquals (c.positionMs, 5000.0);
            c.advance (1000.0, 0.0, 6000.0);
            expectEquals (c.positionMs, 5000.0);   // paused: frozen

            c.seek (2000.0, 1000.0, 6000.0);
            expectEquals (c.positionMs, 2000.0);
            c.seek (-50.0, 1000.0, 6000.0);
            expectEquals (c.positionMs, 1000.0);   // clamped to the recording

            for (int i = 0; i < 4; ++i)
            {
                c.seek (2000.0, 0.0, 9000.0);
                c.play (i);
                c.advance (1000.0, 0.0, 9000.0);
                expectWithinAbsoluteError (c.positionMs, 2000.0 + 1000.0 * ReplayClock::speeds[(size_t) i], 1.0e-9);
            }

            // Catching up with now goes live.
            c.seek (8900.0, 0.0, 9000.0);
            c.play (0);
            expect (c.advance (200.0, 0.0, 9000.0));
            expect (c.isLive());

            // What was paused on has been overwritten: the oldest moment that's left.
            c.pause (100.0);
            c.advance (33.0, 500.0, 70000.0);
            expectEquals (c.positionMs, 500.0);

            c.goLive();
            expect (c.isLive());
        }

        beginTest ("[ and ]: slower and faster, from live too");
        {
            ReplayClock c;
            c.faster();                 // live: ] does nothing
            expect (c.isLive());

            c.slower (4000.0);          // live: pause now and play at 0.5x
            expect (c.state == ReplayState::playing);
            expectEquals (c.speed(), 0.5f);
            expectEquals (c.positionMs, 4000.0);
            c.slower (4000.0);
            expectEquals (c.speed(), 0.25f);
            c.slower (4000.0);
            expectEquals (c.speed(), 0.1f);
            c.slower (4000.0);
            expectEquals (c.speed(), 0.1f);   // the slowest
            c.faster(); c.faster(); c.faster(); c.faster();
            expectEquals (c.speed(), 1.0f);

            c.pause (0.0);              // paused: [ / ] start playing at the chosen speed
            expect (c.state == ReplayState::paused);
            c.slower (0.0);
            expect (c.state == ReplayState::playing);
            expectEquals (c.speed(), 1.0f);
        }

        beginTest ("Calm motion: Fast = no smoothing at all; Calm = slower glide");
        {
            expectEquals (motionTimeConstant (0.0f), 0.0f);
            expectEquals (smoothingStep (0.016f, motionTimeConstant (0.0f)), 1.0f);   // exactly the old behaviour
            expect (motionTimeConstant (0.5f) > 0.0f);
            expect (motionTimeConstant (1.0f) > motionTimeConstant (0.5f));
            expectWithinAbsoluteError (motionTimeConstant (1.0f), 0.8f, 0.001f);
            expectEquals (motionTimeConstant (5.0f), motionTimeConstant (1.0f));

            // A jump of 1.0, smoothed at 60 fps: after one time constant ~63% of the way.
            const float tau = motionTimeConstant (1.0f);
            float x = 0.0f;
            const int frames = juce::roundToInt (tau * 60.0f);
            for (int i = 0; i < frames; ++i)
                x += (1.0f - x) * smoothingStep (1.0f / 60.0f, tau);
            expectWithinAbsoluteError (x, 0.632f, 0.02f);

            // Frame-rate independent: 30 fps gets to the same place.
            float y = 0.0f;
            for (int i = 0; i < frames / 2; ++i)
                y += (1.0f - y) * smoothingStep (1.0f / 30.0f, tau);
            expectWithinAbsoluteError (y, x, 0.01f);
            expectEquals (smoothingStep (-1.0f, tau), 0.0f);
        }

        beginTest ("Bars and beats from the DAW's musical position");
        {
            int bar = 0;
            float beat = 0.0f;
            barAndBeat (0.0, 0.0, 4, 4, bar, beat);
            expect (bar == 1 && juce::approximatelyEqual (beat, 1.0f));
            barAndBeat (17.5, 16.0, 4, 4, bar, beat);   // bar 5, halfway through beat 2
            expect (bar == 5);
            expectWithinAbsoluteError (beat, 2.5f, 0.001f);
            barAndBeat (7.5, 6.0, 6, 8, bar, beat);     // 6/8: a bar is 3 quarter notes; eighth-note beats
            expect (bar == 3);
            expectWithinAbsoluteError (beat, 4.0f, 0.001f);
            barAndBeat (1.0, 0.0, 0, 0, bar, beat);      // nonsense time signature: no crash
            expect (bar == 1);
        }

        beginTest ("Time labels");
        {
            expectEquals (describeAgo (0.0), juce::String ("now"));
            expectEquals (describeAgo (12400.0), juce::String ("12.4 s ago"));
            expectEquals (describeAgo (65300.0), juce::String ("1:05.3 ago"));
        }

        beginTest ("Shortcuts P, L, [ and ] (plain keys only)");
        {
            using tools::Shortcut;
            using tools::shortcutFor;
            expect (shortcutFor ('p', false, false, false, false) == Shortcut::pause);
            expect (shortcutFor ('P', false, false, false, false) == Shortcut::pause);
            expect (shortcutFor ('l', false, false, false, false) == Shortcut::live);
            expect (shortcutFor ('[', false, false, false, false) == Shortcut::slower);
            expect (shortcutFor (']', false, false, false, false) == Shortcut::faster);
            expect (shortcutFor ('p', true, false, false, false) == Shortcut::none);    // Ctrl+P = the DAW's
            expect (shortcutFor ('l', false, false, true, false) == Shortcut::none);
            expect (shortcutFor ('[', false, true, false, false) == Shortcut::none);
            expect (shortcutFor ('P', false, false, false, true) == Shortcut::none);    // Shift+P
        }
    }
};

static HistoryTests historyTests;
}
