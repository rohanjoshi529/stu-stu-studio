// Pause and slow motion (1.2), driven like a DAW: the history keeps recording (also with the
// window closed), the DAW's playhead is picked up without touching the audio, Pause freezes the
// picture exactly while the music and the measuring go on, the timeline jumps to any moment,
// slow replay moves at the chosen speed, LIVE returns, the keys P / L / [ / ] (Master only),
// "Freeze when the DAW stops", targets can't be applied from the past, screenshots show the
// paused moment, and the settings are saved with the project.
#include <juce_audio_utils/juce_audio_utils.h>
#include "Shared/PluginProcessor.h"
#include "Shared/PluginEditor.h"
#include "Master/MasterView.h"

using namespace stu;

namespace
{
    struct FakePlayHead final : juce::AudioPlayHead
    {
        juce::AudioPlayHead::PositionInfo info;
        juce::Optional<juce::AudioPlayHead::PositionInfo> getPosition() const override { return info; }
    };

    /** About 30 ms of a stereo sine at `gain` (whatever the block size: 1440 samples at 48 kHz). */
    void play (StuProcessor& p, float gain, juce::AudioBuffer<float>* keepInput = nullptr, juce::AudioBuffer<float>* keepOutput = nullptr)
    {
        juce::AudioBuffer<float> b (2, 1440);
        juce::MidiBuffer midi;
        static double phase = 0.0;

        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            const float v = gain * (float) std::sin (phase);
            phase += 2.0 * juce::MathConstants<double>::pi * 220.0 / 48000.0;
            b.setSample (0, i, v);
            b.setSample (1, i, v * 0.7f);
        }

        if (keepInput != nullptr)
            *keepInput = b;

        p.processBlock (b, midi);

        if (keepOutput != nullptr)
            *keepOutput = b;
    }

    template <typename T>
    T* findChild (juce::Component& c)
    {
        for (auto* child : c.getChildren())
        {
            if (auto* found = dynamic_cast<T*> (child))
                return found;

            if (auto* deeper = findChild<T> (*child))
                return deeper;
        }

        return nullptr;
    }

    bool sameValues (const std::vector<link::LinkedTrack>& a, const std::vector<link::LinkedTrack>& b)
    {
        if (a.size() != b.size())
            return false;

        for (size_t i = 0; i < a.size(); ++i)
        {
            const auto& x = a[i].data;
            const auto& y = b[i].data;

            if (std::memcmp (x.id, y.id, sizeof (x.id)) != 0
                || ! juce::exactlyEqual (x.displayShortTermLufs, y.displayShortTermLufs)
                || ! juce::exactlyEqual (x.displayRmsDb[0], y.displayRmsDb[0]) || ! juce::exactlyEqual (x.displayRmsDb[1], y.displayRmsDb[1])
                || ! juce::exactlyEqual (x.peakHoldDb[0], y.peakHoldDb[0]) || ! juce::exactlyEqual (x.displayPan, y.displayPan)
                || ! juce::exactlyEqual (x.displayWidth, y.displayWidth) || ! juce::exactlyEqual (x.displayCorrelation, y.displayCorrelation))
                return false;
        }

        return true;
    }

    bool sameMeters (const MeterValues& a, const MeterValues& b)
    {
        return juce::exactlyEqual (a.shortTermLufs, b.shortTermLufs) && juce::exactlyEqual (a.integratedLufs, b.integratedLufs)
            && juce::exactlyEqual (a.truePeakMaxDb, b.truePeakMaxDb) && juce::exactlyEqual (a.displayRmsDb[0], b.displayRmsDb[0])
            && juce::exactlyEqual (a.displayCorrelation, b.displayCorrelation) && juce::exactlyEqual (a.momentaryLufs, b.momentaryLufs)
            && a.sequence == b.sequence;
    }
}

class ReplayTests final : public juce::UnitTest
{
public:
    ReplayTests() : juce::UnitTest ("Pause and slow motion", "Stu-Stu-Studio plug-in") {}

    void runTest() override
    {
        beginTest ("The Master records the history with its window closed; Track mode gives the memory back");
        {
            StuProcessor master;
            master.setMode (PluginMode::master);
            master.setChannel (5);
            master.prepareToPlay (48000.0, 1440);
            StuProcessor kick, pad;

            for (auto* t : { &kick, &pad })
            {
                t->setChannel (5);
                t->prepareToPlay (48000.0, 1440);
            }

            kick.setUserTrackName ("Kick");
            pad.setUserTrackName ("Pad");

            for (int i = 0; i < 30; ++i)
            {
                play (kick, 0.5f);
                play (pad, 0.05f);
                play (master, 0.4f);
                kick.runLinkTickForTests();
                pad.runLinkTickForTests();
                master.runLinkTickForTests();
                juce::Thread::sleep (34);
            }

            auto& h = master.getHistory();
            expect (h.isAllocated());
            expectEquals (h.getLengthSeconds(), 60);
            expect (h.getNumFrames() >= 20, juce::String (h.getNumFrames()) + " frames");

            const auto& last = h.getFrame (h.getNumFrames() - 1);
            expectEquals (last.numSamples, 2);
            expect (last.master.shortTermLufs > -60.0f);

            std::vector<link::LinkedTrack> tracks, shown;
            MeterValues m;
            history::Playhead ph;
            expect (h.readAt ((double) last.timeMs, tracks, shown, m, ph));
            juce::StringArray names;
            for (auto& t : tracks)
                names.add (juce::String (t.data.name));
            expect (names.contains ("Kick") && names.contains ("Pad"));

            master.setMode (PluginMode::track);
            master.runLinkTickForTests();
            expect (! master.getHistory().isAllocated());

            for (auto* t : { &kick, &pad })
                expect (! t->getHistory().isAllocated(), "Track mode never allocates the history");
        }

        beginTest ("The DAW's playhead (bars, beats, time) is picked up; the audio stays bit-identical");
        {
            StuProcessor master;
            master.setMode (PluginMode::master);
            master.prepareToPlay (48000.0, 1440);
            FakePlayHead head;
            head.info.setIsPlaying (true);
            head.info.setTimeInSeconds (8.0);
            head.info.setPpqPosition (17.5);
            head.info.setPpqPositionOfLastBarStart (16.0);
            head.info.setTimeSignature (juce::AudioPlayHead::TimeSignature { 4, 4 });
            master.setPlayHead (&head);

            expect (! master.getPlayhead().valid);   // nothing processed yet

            juce::AudioBuffer<float> in, out;
            play (master, 0.3f, &in, &out);
            bool identical = true;
            for (int ch = 0; ch < 2; ++ch)
                identical = identical && std::memcmp (in.getReadPointer (ch), out.getReadPointer (ch), sizeof (float) * 1440) == 0;
            expect (identical, "Master mode must pass the audio through untouched");

            auto ph = master.getPlayhead();
            expect (ph.valid && ph.playing && ph.hasBars);
            expectEquals (ph.bar, 5);
            expectWithinAbsoluteError (ph.beat, 2.5f, 0.001f);
            expectWithinAbsoluteError (ph.seconds, 8.0, 1.0e-9);

            head.info.setIsPlaying (false);
            play (master, 0.3f);
            expect (master.getPlayhead().valid && ! master.getPlayhead().playing);

            // The DAW stops calling the plug-in: after a moment the position doesn't count.
            juce::Thread::sleep (350);
            expect (! master.getPlayhead().valid);

            // Track mode doesn't read it at all.
            StuProcessor track;
            track.prepareToPlay (48000.0, 1440);
            track.setPlayHead (&head);
            play (track, 0.3f);
            expect (! track.getPlayhead().valid);

            master.setPlayHead (nullptr);
            track.setPlayHead (nullptr);
        }

        beginTest ("Settings are saved with the project; old projects get the defaults; nonsense is limited");
        {
            StuProcessor a;
            const auto d = a.getReplaySettings();
            expectEquals (d.historySeconds, 60);
            expectEquals (d.motion, 0.0f);
            expect (! d.freezeOnStop);

            a.setReplaySettings ({ 300, 0.75f, true });
            juce::MemoryBlock data;
            a.getStateInformation (data);
            StuProcessor b;
            b.setStateInformation (data.getData(), (int) data.getSize());
            expect (b.getReplaySettings() == ReplaySettings { 300, 0.75f, true });

            auto xml = juce::AudioProcessor::getXmlFromBinary (data.getData(), (int) data.getSize());
            for (auto* name : { "historySeconds", "stageMotion", "freezeOnStop" })
                xml->removeAttribute (name);
            juce::MemoryBlock old;
            juce::AudioProcessor::copyXmlToBinary (*xml, old);
            StuProcessor c;
            c.setStateInformation (old.getData(), (int) old.getSize());
            expect (c.getReplaySettings() == ReplaySettings {});

            c.setReplaySettings ({ 99999, 7.0f, false });
            expectEquals (c.getReplaySettings().historySeconds, history::HistoryRecorder::maxSeconds);
            expectEquals (c.getReplaySettings().motion, 1.0f);

            // A new length: a new buffer of that size (in Master mode).
            c.setMode (PluginMode::master);
            c.runLinkTickForTests();
            expectEquals (c.getHistory().getLengthSeconds(), 300);
            c.setReplaySettings ({ 30, 0.0f, false });
            expectEquals (c.getHistory().getLengthSeconds(), 30);
        }

        beginTest ("Pause freezes the picture exactly while the music plays on; timeline, slow replay, keys, LIVE");
        {
            StuProcessor master;
            master.setMode (PluginMode::master);
            master.setChannel (6);
            master.prepareToPlay (48000.0, 1440);
            master.runLinkTickForTests();   // allocates the history

            StuProcessor vox;
            vox.setChannel (6);
            vox.setUserTrackName ("Vox");
            vox.prepareToPlay (48000.0, 1440);

            std::unique_ptr<juce::AudioProcessorEditor> editor (master.createEditor());
            editor->setSize (1200, 800);
            auto* view = findChild<MasterView> (*editor);
            expect (view != nullptr);

            if (view == nullptr)
                return;

            auto& tools = view->getToolsBar();
            auto& bar = view->getReplayBar();
            auto& stageView = view->getStage();
            int step = 0;

            const auto run = [&] (int frames)
            {
                for (int i = 0; i < frames; ++i, ++step)
                {
                    const float gain = 0.02f + 0.5f * (float) ((step / 5) % 6) / 6.0f;   // the level keeps changing
                    play (vox, gain);
                    play (master, gain);
                    vox.runLinkTickForTests();
                    master.runLinkTickForTests();
                    view->refreshForTests();
                    juce::Thread::sleep (34);
                }
            };

            run (60);
            expect (view->getReplayClock().isLive());
            expect (! bar.isVisible());
            expectEquals ((int) view->getShownTracks().size(), 1);
            const auto stageLive = stageView.getBounds();

            // P: paused.
            expect (editor->keyPressed (juce::KeyPress ('p')));
            expect (view->getReplayClock().state == history::ReplayState::paused);
            expect (tools.getPauseButton().getToggleState());
            expectEquals (tools.getPauseButton().getButtonText(), juce::String ("Paused"));
            expect (bar.isVisible());
            expect (bar.getY() >= stageView.getBottom(), "the timeline sits under the 3D view, never on it");
            expect (stageView.getHeight() < stageLive.getHeight());

            const auto frozenTracks = view->getShownTracks();
            const auto frozenMeters = view->getShownMeters();
            const int framesAtPause = master.getHistory().getNumFrames();

            run (20);   // the music goes on (and its level changes)
            expect (sameValues (view->getShownTracks(), frozenTracks), "the paused tracks changed");
            expect (sameMeters (view->getShownMeters(), frozenMeters), "the paused Master numbers changed");
            expect (master.getHistory().getNumFrames() > framesAtPause, "recording must continue while paused");
            expect (master.getMeters().read().sequence != frozenMeters.sequence, "measuring must continue while paused");
            expect (stageView.getSnapshotForTests().replayBadge.startsWith ("PAUSED"), stageView.getSnapshotForTests().replayBadge);

            // Screenshots show the paused moment.
            MeterValues shownForShot;
            juce::String note;
            expect (view->getShownMasterReadings (shownForShot, note));
            expect (note.startsWith ("PAUSED"));
            expect (sameMeters (shownForShot, frozenMeters));

            // Targets can't be applied from the past.
            const auto id = stage::toTrackId (frozenTracks[0].data.id);
            view->setTargetForTesting (id, { -10.0f, 0.8f });
            view->applyAllTargets();
            run (3);
            expectWithinAbsoluteError (vox.getParameters().getRawParameterValue ("volume")->load(), 0.0f, 1.0e-6f);
            expectWithinAbsoluteError (vox.getParameters().getRawParameterValue ("pan")->load(), 0.0f, 1.0e-6f);

            // The timeline: its left edge is the oldest moment, its right edge the newest.
            const auto& h = master.getHistory();
            const auto area = bar.getTimelineArea();
            expectWithinAbsoluteError (bar.timeAtX (area.getX()), (double) h.getOldestTimeMs(), 40.0, "timeline left edge");
            expectWithinAbsoluteError (bar.timeAtX (area.getRight()), (double) h.getNewestTimeMs(), 40.0, "timeline right edge");

            // Jump back: the picture shows that moment (a quieter one).
            const auto target = (double) h.getFrame (5).timeMs;
            view->seekReplay (target);
            run (1);
            expectWithinAbsoluteError (view->getReplayClock().positionMs, target, 1.0);
            expect (! sameValues (view->getShownTracks(), frozenTracks), "jumping back should show another moment");
            const auto atTarget = view->getShownTracks()[0].data.displayShortTermLufs;
            std::vector<link::LinkedTrack> expected, expectedShown;
            MeterValues expectedMeters;
            history::Playhead expectedHead;
            h.readAt (target, expected, expectedShown, expectedMeters, expectedHead);
            expectWithinAbsoluteError (atTarget, expected[0].data.displayShortTermLufs, 0.02f);

            // Slow replay at 0.1x: it moves at a tenth of real time.
            view->playReplay (3);
            const double startPos = view->getReplayClock().positionMs;
            const auto startMs = juce::Time::getMillisecondCounterHiRes();
            run (30);
            const double real = juce::Time::getMillisecondCounterHiRes() - startMs;
            const double moved = view->getReplayClock().positionMs - startPos;
            expectWithinAbsoluteError (moved, real * 0.1, real * 0.03 + 40.0);
            expect (stageView.getSnapshotForTests().replayBadge.startsWith ("REPLAY 0.1x"), stageView.getSnapshotForTests().replayBadge);

            // [ and ]: slower / faster.
            expect (editor->keyPressed (juce::KeyPress (']')));
            expectEquals (view->getReplayClock().speed(), 0.25f);
            expect (editor->keyPressed (juce::KeyPress (']')));
            expectEquals (view->getReplayClock().speed(), 0.5f);
            expect (editor->keyPressed (juce::KeyPress ('[')));
            expectEquals (view->getReplayClock().speed(), 0.25f);

            // P while replaying: stops on the moment shown.
            expect (editor->keyPressed (juce::KeyPress ('p')));
            expect (view->getReplayClock().state == history::ReplayState::paused);

            // L: live again, the timeline goes away, the picture moves again.
            expect (editor->keyPressed (juce::KeyPress ('l')));
            expect (view->getReplayClock().isLive());
            expect (! bar.isVisible());
            expect (stageView.getBounds() == stageLive);
            run (2);
            expect (stageView.getSnapshotForTests().replayBadge.isEmpty());

            // [ from live: slow motion from now.
            expect (editor->keyPressed (juce::KeyPress ('[')));
            expect (view->getReplayClock().state == history::ReplayState::playing);
            expectEquals (view->getReplayClock().speed(), 0.5f);

            // The buttons do the same as the keys.
            tools.getPauseButton().onClick();     // replaying -> paused (what a click does)
            expect (view->getReplayClock().state == history::ReplayState::paused);
            tools.getPauseButton().onClick();     // paused -> live
            expect (view->getReplayClock().isLive());

            // 1x from the very newest moment catches up at once: live.
            view->pauseDisplay();
            view->playReplay (0);
            run (2);
            expect (view->getReplayClock().isLive());

            // Ctrl+P / Shift+L are the DAW's.
            expect (! editor->keyPressed (juce::KeyPress ('p', juce::ModifierKeys::ctrlModifier, 'p')));
            expect (! editor->keyPressed (juce::KeyPress ('L', juce::ModifierKeys::shiftModifier, 'L')));

            // Track mode: these keys go to the DAW.
            master.setMode (PluginMode::track);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
            for (auto key : { 'p', 'l', '[', ']' })
                expect (! editor->keyPressed (juce::KeyPress (key)), juce::String::charToString (key) + " in Track mode");

            editor.reset();
        }

        beginTest ("Freeze when the DAW stops: the last moment stays; playing again goes live");
        {
            StuProcessor master;
            master.setMode (PluginMode::master);
            master.setChannel (4);
            master.prepareToPlay (48000.0, 1440);
            master.runLinkTickForTests();
            master.setReplaySettings ({ 60, 0.0f, true });
            FakePlayHead head;
            head.info.setIsPlaying (true);
            master.setPlayHead (&head);

            std::unique_ptr<juce::AudioProcessorEditor> editor (master.createEditor());
            auto* view = findChild<MasterView> (*editor);
            expect (view != nullptr);

            const auto run = [&] (int frames, float gain)
            {
                for (int i = 0; i < frames; ++i)
                {
                    play (master, gain);
                    view->refreshForTests();
                    juce::Thread::sleep (34);
                }
            };

            run (10, 0.3f);
            expect (view->getReplayClock().isLive());

            head.info.setIsPlaying (false);
            run (1, 0.3f);
            expect (view->getReplayClock().state == history::ReplayState::paused);
            expect (view->getReplayClock().autoPaused);
            const auto frozen = view->getShownMeters();
            run (5, 0.01f);
            expect (sameMeters (view->getShownMeters(), frozen));

            head.info.setIsPlaying (true);
            run (1, 0.3f);
            expect (view->getReplayClock().isLive());

            // A pause by hand stays paused when the DAW plays.
            view->pauseDisplay();
            head.info.setIsPlaying (false);
            run (2, 0.3f);
            head.info.setIsPlaying (true);
            run (2, 0.3f);
            expect (! view->getReplayClock().isLive());

            // Off: stopping the DAW changes nothing.
            view->goLive();
            master.setReplaySettings ({ 60, 0.0f, false });
            head.info.setIsPlaying (false);
            run (2, 0.3f);
            expect (view->getReplayClock().isLive());

            editor.reset();
            master.setPlayHead (nullptr);
        }

        beginTest ("The timeline and the new settings have tooltips; the paused window lays out at every size");
        {
            StuProcessor master;
            master.setMode (PluginMode::master);
            master.runLinkTickForTests();
            std::unique_ptr<juce::AudioProcessorEditor> editor (master.createEditor());
            auto* view = findChild<MasterView> (*editor);
            expect (view != nullptr);
            view->refreshForTests();
            view->pauseDisplay();

            for (auto size : { juce::Point<int> (640, 400), { 1200, 800 }, { 2400, 1600 }, { 2300, 1300 }, { 1300, 2000 } })
            {
                editor->setSize (size.x, size.y);
                auto& bar = view->getReplayBar();
                auto& stageView = view->getStage();
                const auto what = juce::String (size.x) + "x" + juce::String (size.y);
                expect (bar.isVisible() && bar.getHeight() > 10, what);
                expect (! bar.getBounds().intersects (stageView.getBounds()), what + ": the timeline covers the 3D view");
                expect (view->getLocalBounds().contains (bar.getBounds()), what + ": the timeline sticks out");

                for (auto* child : bar.getChildren())
                {
                    expect (bar.getLocalBounds().contains (child->getBounds()), what + ": a timeline control sticks out");
                    auto* tip = dynamic_cast<juce::TooltipClient*> (child);
                    expect (tip != nullptr && tip->getTooltip().isNotEmpty(), what + ": no tooltip in the timeline strip");
                }
            }

            expect (view->getToolsBar().getPauseButton().getTooltip().contains ("music keeps playing"));
            editor.reset();
        }
    }
};

static ReplayTests replayTests;
