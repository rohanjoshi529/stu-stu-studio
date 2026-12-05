// Tests of the whole plug-in, driven like a DAW would drive it.
#include "Shared/PluginProcessor.h"
#include "Shared/PluginEditor.h"
#include "Shared/WindowSizing.h"
#include "Shared/HelpOverlay.h"
#include "Master/Stage/StageView.h"
#include <iostream>
#include <thread>

namespace stu
{
namespace
{
    void fillTestSignal (juce::AudioBuffer<float>& b, double& phase, double sampleRate, juce::Random& rnd)
    {
        const double step = 2.0 * juce::MathConstants<double>::pi * 220.0 / sampleRate;

        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            const float s = 0.25f * (float) std::sin (phase) + 0.05f * (rnd.nextFloat() - 0.5f);
            phase += step;

            for (int ch = 0; ch < b.getNumChannels(); ++ch)
                b.setSample (ch, i, ch == 0 ? s : 0.7f * s);
        }
    }

    /** CPU use of one instance (fraction of one core), best of several tries. */
    double measureCpu (StuProcessor& p, double sampleRate, int blockSize, double seconds)
    {
        p.setPlayConfigDetails (2, 2, sampleRate, blockSize);
        p.prepareToPlay (sampleRate, blockSize);

        juce::AudioBuffer<float> buffer (2, blockSize);
        juce::MidiBuffer midi;
        juce::Random rnd (1);
        double phase = 0.0;
        const int blocks = (int) (seconds * sampleRate / blockSize);

        // Pre-generate the input so only the plug-in is timed.
        std::vector<juce::AudioBuffer<float>> input (64, juce::AudioBuffer<float> (2, blockSize));
        for (auto& b : input)
            fillTestSignal (b, phase, sampleRate, rnd);

        double best = 1.0e9;

        for (int attempt = 0; attempt < 5; ++attempt)
        {
            const auto start = juce::Time::getHighResolutionTicks();

            for (int i = 0; i < blocks; ++i)
            {
                buffer.makeCopyOf (input[(size_t) (i % 64)], true);
                p.processBlock (buffer, midi);
            }

            const double elapsed = juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - start);
            best = std::min (best, elapsed / seconds);
        }

        return best;
    }
}

class PluginPerformanceTests final : public juce::UnitTest
{
public:
    PluginPerformanceTests() : juce::UnitTest ("CPU use", "Stu-Stu-Studio plug-in") {}

    void runTest() override
    {
        beginTest ("Track mode: under 0.5% of one CPU core at 48 kHz / 128 samples");
        {
            StuProcessor p;
            const double cpu = measureCpu (p, 48000.0, 128, 10.0);
            logMessage ("Track mode at 48 kHz / 128: " + juce::String (cpu * 100.0, 3) + " % of one core");
            expect (cpu < 0.005, "Track mode uses " + juce::String (cpu * 100.0, 3) + " %");
        }

        beginTest ("Master mode (true peak + loudness range on top): measured and reported");
        {
            StuProcessor p;
            p.setMode (PluginMode::master);
            const double cpu = measureCpu (p, 48000.0, 128, 10.0);
            logMessage ("Master mode at 48 kHz / 128: " + juce::String (cpu * 100.0, 3) + " % of one core");
            expect (cpu < 0.02, "Master mode uses " + juce::String (cpu * 100.0, 3) + " %");
        }
    }
};

static PluginPerformanceTests pluginPerformanceTests;

//==============================================================================
namespace
{
    void setParam (StuProcessor& p, const juce::ParameterID& id, float realValue)
    {
        auto* param = p.getParameters().getParameter (id.getParamID());
        param->setValueNotifyingHost (param->convertTo0to1 (realValue));
    }

    /** Runs `seconds` of a test signal through the processor in blocks of the given sizes
        (cycling), returning the output. Input is written to `inputOut` if given. */
    juce::AudioBuffer<float> render (StuProcessor& p, double sampleRate, const std::vector<int>& blockSizes,
                                     double seconds, int channels = 2, juce::AudioBuffer<float>* inputOut = nullptr)
    {
        const int total = (int) (seconds * sampleRate);
        juce::AudioBuffer<float> in (channels, total), out (channels, total);
        juce::Random rnd (7);
        double phase = 0.0;
        fillTestSignal (in, phase, sampleRate, rnd);

        int maxBlock = 1;
        for (auto b : blockSizes) maxBlock = std::max (maxBlock, b);

        p.setPlayConfigDetails (channels, channels, sampleRate, maxBlock);
        p.prepareToPlay (sampleRate, maxBlock);

        juce::MidiBuffer midi;
        juce::AudioBuffer<float> block (channels, maxBlock);
        const auto& sizes = blockSizes;
        size_t k = 0;

        for (int pos = 0; pos < total;)
        {
            const int n = std::min (sizes[k++ % sizes.size()], total - pos);
            block.setSize (channels, n, false, false, true);

            for (int ch = 0; ch < channels; ++ch)
                block.copyFrom (ch, 0, in, ch, pos, n);

            p.processBlock (block, midi);

            for (int ch = 0; ch < channels; ++ch)
                out.copyFrom (ch, pos, block, ch, 0, n);

            pos += n;
        }

        if (inputOut != nullptr)
            *inputOut = in;

        return out;
    }

    bool identical (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b)
    {
        if (a.getNumChannels() != b.getNumChannels() || a.getNumSamples() != b.getNumSamples())
            return false;

        for (int ch = 0; ch < a.getNumChannels(); ++ch)
            if (std::memcmp (a.getReadPointer (ch), b.getReadPointer (ch), sizeof (float) * (size_t) a.getNumSamples()) != 0)
                return false;

        return true;
    }

    std::vector<link::LinkedTrack> collectTracks (StuProcessor& master)
    {
        std::vector<link::LinkedTrack> tracks;
        master.getLinkReader().collect (master.getChannel(), link::nowMs(), tracks);
        return tracks;
    }

    void tick (StuProcessor& p, int times = 1)
    {
        for (int i = 0; i < times; ++i)
            p.runLinkTickForTests();
    }
}

class PluginHostTests final : public juce::UnitTest
{
public:
    PluginHostTests() : juce::UnitTest ("Driven like a DAW", "Stu-Stu-Studio plug-in") {}

    void runTest() override
    {
        beginTest ("Sample-rate and block-size changes: audio stays bit-identical at default, meters stay sane");
        {
            StuProcessor p;

            for (double sr : { 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0, 22050.0, 48000.0 })
            {
                for (const auto& sizes : { std::vector<int> { 1 }, std::vector<int> { 7, 64, 3 }, std::vector<int> { 128 },
                                           std::vector<int> { 512, 13, 4096 } })
                {
                    juce::AudioBuffer<float> in;
                    const auto out = render (p, sr, sizes, sizes[0] == 1 ? 0.05 : 0.4, 2, &in);
                    expect (identical (in, out), "not bit-identical at " + juce::String (sr) + " Hz, block " + juce::String (sizes[0]));
                }

                const auto m = p.getMeters().read();
                expect (std::isfinite (m.momentaryLufs) && std::isfinite (m.rmsDb[0]) && std::isfinite (m.pan),
                        "meter not finite at " + juce::String (sr));
                expect (m.peakDb[0] > -20.0f && m.peakDb[0] < 0.0f, "peak " + juce::String (m.peakDb[0]));
            }

            // Mono layout too.
            juce::AudioBuffer<float> in;
            const auto out = render (p, 48000.0, { 64, 1, 255 }, 0.3, 1, &in);
            expect (identical (in, out), "mono not bit-identical");
        }

        beginTest ("Volume / Pan keep working after a sample-rate change");
        {
            StuProcessor p;
            setParam (p, ParamIDs::volume, -6.0f);
            render (p, 44100.0, { 512 }, 0.2);
            juce::AudioBuffer<float> in;
            const auto out = render (p, 96000.0, { 256 }, 0.5, 2, &in);   // smoothing settled after 20 ms
            const int s = out.getNumSamples() - 1000;
            const float ratio = out.getMagnitude (0, s, 1000) / in.getMagnitude (0, s, 1000);
            expectWithinAbsoluteError (juce::Decibels::gainToDecibels (ratio), -6.0f, 0.05f);
        }

        beginTest ("Offline render (bounce) gives exactly the same audio and meters as real time");
        {
            for (auto mode : { PluginMode::track, PluginMode::master })
            {
                StuProcessor realtime, offline;
                realtime.setMode (mode);
                offline.setMode (mode);
                offline.setNonRealtime (true);

                for (auto* p : { &realtime, &offline })
                {
                    setParam (*p, ParamIDs::volume, -4.5f);
                    setParam (*p, ParamIDs::pan, 30.0f);
                }

                const auto a = render (realtime, 48000.0, { 128 }, 4.0);
                const auto b = render (offline, 48000.0, { 4096, 333 }, 4.0);   // bounces often use big blocks
                expect (identical (a, b), "offline audio differs");

                const auto ma = realtime.getMeters().read(), mb = offline.getMeters().read();
                expectWithinAbsoluteError (ma.integratedLufs, mb.integratedLufs, 0.05f);
                expectWithinAbsoluteError (ma.shortTermLufs, mb.shortTermLufs, 0.05f);
                expectWithinAbsoluteError (ma.pan, mb.pan, 0.02f);
            }
        }

        beginTest ("Save and reload: every setting comes back");
        {
            StuProcessor a;
            a.setMode (PluginMode::master);
            a.setChannel (6);
            a.setBus (true);
            setParam (a, ParamIDs::volume, -7.5f);
            setParam (a, ParamIDs::pan, -42.0f);
            a.setUserTrackName ("Lead vox");
            a.setUserTrackColour (juce::Colour (0xff3366cc));
            a.setSavedEditorSize (PluginMode::master, { 1800, 1200 });   // 150%
            a.setSavedEditorSize (PluginMode::track, { 760, 480 });      // 200%
            a.setTargetPreset (mix::TargetPreset::custom);
            a.setCustomTargetLufs (-11.5f);
            a.setCeilingDbtp (-2.0f);

            StageState st;
            st.camera = stage::CameraPreset::top;
            st.depth = stage::DepthMode::absolute;
            st.trails = true;
            st.sidePanelOpen = false;
            st.hidden = { stage::TrackId { 1, 2, 3 }, stage::TrackId { 0xab, 0, 0xff } };
            st.depthSource = stage::DepthSource::peak;
            st.depthSpanDb = 40.0f;
            st.lowPower = true;
            a.setStageState (st);

            tools::MixToolsState mt;
            tools::TrackKey k1 {}, k2 {};
            k1[0] = 0x11; k2[15] = 0x22;
            mt.targets[k1] = { -18.25f, 0.3f };
            mt.targets[k2] = { -24.0f, -1.0f };
            mt.tolerance = { 1.0f, 5.0f };
            mt.holdOn = true;
            mt.holdWindow = tools::HoldWindow::seconds30;
            mt.monoFold = true;

            tools::Snapshot snap;
            snap.name = "Chorus – vocal up";
            tools::SnapshotTrack t;
            t.id = k1; t.name = "Kick & \"Sub\" <1>"; t.colourARGB = 0xffaa5500;
            t.lufs = -12.5f; t.pan = -0.25f; t.width = 0.4f; t.levelDb = -15.0f; t.peakDb = -3.5f;
            snap.tracks.push_back (t);
            mt.snapshots.push_back (snap);
            snap.name = "Verse";
            mt.snapshots.push_back (snap);
            mt.overlay = "Verse";
            a.setMixTools (mt);

            juce::MemoryBlock data;
            a.getStateInformation (data);

            StuProcessor b;
            b.setStateInformation (data.getData(), (int) data.getSize());

            expect (b.getMode() == PluginMode::master);
            expectEquals (b.getChannel(), 6);
            expect (b.isBus());
            expectWithinAbsoluteError (b.getParameters().getRawParameterValue ("volume")->load(), -7.5f, 0.01f);
            expectWithinAbsoluteError (b.getParameters().getRawParameterValue ("pan")->load(), -42.0f, 0.01f);
            expectEquals (b.getTrackIdentity().name, juce::String ("Lead vox"));
            expect (b.getTrackIdentity().colour == juce::Colour (0xff3366cc));
            expect (b.getTrackId() == a.getTrackId());
            expect (b.getSavedEditorSize (PluginMode::master) == juce::Point<int> (1800, 1200));
            expect (b.getSavedEditorSize (PluginMode::track) == juce::Point<int> (760, 480));
            expectWithinAbsoluteError (sizing::uiScaleFor (PluginMode::master, b.getSavedEditorSize (PluginMode::master)),
                                       std::pow (1.5f, 0.6f), 0.001f);   // Master text grows more gently than the window
            expectWithinAbsoluteError (sizing::uiScaleFor (PluginMode::track, b.getSavedEditorSize (PluginMode::track)), 2.0f, 0.001f);
            expect (b.getTargetPreset() == mix::TargetPreset::custom);
            expectWithinAbsoluteError (b.getCustomTargetLufs(), -11.5f, 0.001f);
            expectWithinAbsoluteError (b.getCeilingDbtp(), -2.0f, 0.001f);
            expect (b.getStageState() == st, "stage settings differ");
            expect (b.getMixTools() == mt, "targets / snapshots differ");

            // And again (a reload of a reload must not drift).
            juce::MemoryBlock data2;
            b.getStateInformation (data2);
            StuProcessor c;
            c.setStateInformation (data2.getData(), (int) data2.getSize());
            expect (c.getStageState() == st && c.getMixTools() == mt && c.getChannel() == 6);
        }

        beginTest ("Projects saved by version 0.1 (no new settings) load with the new defaults");
        {
            const juce::String old = "<StuStuStudioState stateVersion=\"1\" mode=\"master\" masterEditorWidth=\"1300\" "
                                     "masterEditorHeight=\"850\" linkChannel=\"3\" stageCamera=\"free\">"
                                     "<PARAM id=\"pan\" value=\"25.0\"/><PARAM id=\"volume\" value=\"-3.0\"/></StuStuStudioState>";
            StuProcessor fresh;
            juce::MemoryBlock freshState;
            fresh.getStateInformation (freshState);
            const auto tag = juce::AudioProcessor::getXmlFromBinary (freshState.getData(), (int) freshState.getSize())->getTagName();

            auto xml = juce::parseXML (old.replace ("StuStuStudioState", tag));
            juce::MemoryBlock data;
            juce::AudioProcessor::copyXmlToBinary (*xml, data);

            StuProcessor p;
            p.setStateInformation (data.getData(), (int) data.getSize());
            expect (p.getMode() == PluginMode::master);
            expectEquals (p.getChannel(), 3);
            expect (p.getStageState().camera == stage::CameraPreset::free);
            expect (p.getStageState().depthSource == stage::DepthSource::shortTermLufs);
            expectWithinAbsoluteError (p.getStageState().depthSpanDb, stage::defaultDepthSpanDb, 0.001f);
            expect (! p.getStageState().lowPower);
            expect (p.getMixTools() == tools::MixToolsState {});
            expectWithinAbsoluteError (p.getParameters().getRawParameterValue ("volume")->load(), -3.0f, 0.01f);
        }

        beginTest ("Junk state data is ignored");
        {
            StuProcessor p;
            const char junk[] = "this is not a saved state";
            p.setStateInformation (junk, (int) sizeof (junk));
            p.setStateInformation (nullptr, 0);
            expect (p.getMode() == PluginMode::track);
        }

        beginTest ("120 tracks reach the Master; above 128 the extra ones are told the table is full");
        {
            StuProcessor master;
            master.setMode (PluginMode::master);
            master.setChannel (7);

            std::vector<std::unique_ptr<StuProcessor>> tracks;

            for (int i = 0; i < 140; ++i)
            {
                auto t = std::make_unique<StuProcessor>();
                t->setChannel (7);
                t->setUserTrackName ("Track " + juce::String (i + 1));
                render (*t, 48000.0, { 512 }, 0.02);
                tracks.push_back (std::move (t));
            }

            for (int round = 0; round < 5; ++round)
            {
                tick (master);
                for (size_t i = 0; i < 120; ++i)
                    tick (*tracks[i]);
            }

            expectEquals ((int) collectTracks (master).size(), 120);

            for (int round = 0; round < 5; ++round)
                for (size_t i = 120; i < tracks.size(); ++i)
                    tick (*tracks[i]);

            expectEquals ((int) collectTracks (master).size(), link::slotsPerChannel);

            int full = 0;
            for (auto& t : tracks)
                full += t->getLinkStatus().tableFull ? 1 : 0;

            expectEquals (full, 140 - link::slotsPerChannel);

            // Delete 20: the waiting ones get in on their next tick.
            tracks.erase (tracks.begin(), tracks.begin() + 20);
            for (auto& t : tracks)
                tick (*t);

            expectEquals ((int) collectTracks (master).size(), 120);
        }

        beginTest ("Deleting tracks during playback: no crash, the Master drops them at once");
        {
            StuProcessor master;
            master.setMode (PluginMode::master);
            master.setChannel (8);

            juce::CriticalSection graphLock;   // what a DAW's audio graph does when it removes a plug-in
            std::vector<std::unique_ptr<StuProcessor>> tracks;

            for (int i = 0; i < 40; ++i)
            {
                auto t = std::make_unique<StuProcessor>();
                t->setChannel (8);
                t->setPlayConfigDetails (2, 2, 48000.0, 128);
                t->prepareToPlay (48000.0, 128);
                tracks.push_back (std::move (t));
            }

            std::atomic<bool> running { true };
            std::atomic<int> blocksProcessed { 0 };

            std::thread audio ([&]
            {
                juce::AudioBuffer<float> b (2, 128);
                juce::MidiBuffer midi;
                juce::Random rnd (3);
                double phase = 0.0;

                while (running.load())
                {
                    {
                        const juce::ScopedLock sl (graphLock);
                        for (auto& t : tracks)
                        {
                            fillTestSignal (b, phase, 48000.0, rnd);
                            t->processBlock (b, midi);
                        }
                        master.processBlock (b, midi);
                    }
                    ++blocksProcessed;
                    std::this_thread::yield();
                }
            });

            juce::Random rnd (11);

            for (int i = 0; i < 5; ++i)   // the Tracks wait a few ticks for the DAW to restore their state
            {
                tick (master);
                for (auto& t : tracks)
                    tick (*t);
            }

            expectEquals ((int) collectTracks (master).size(), 40);
            const auto end = juce::Time::getMillisecondCounter() + 2000;
            bool countsRight = true;

            while (juce::Time::getMillisecondCounter() < end)
            {
                tick (master);
                for (auto& t : tracks)
                    tick (*t);

                // The DAW deletes a random track every few ticks.
                if (rnd.nextInt (4) == 0 && tracks.size() > 5)
                {
                    std::unique_ptr<StuProcessor> removed;
                    {
                        const juce::ScopedLock sl (graphLock);
                        const auto i = (size_t) rnd.nextInt ((int) tracks.size());
                        removed = std::move (tracks[i]);
                        tracks.erase (tracks.begin() + (std::ptrdiff_t) i);
                    }
                    removed.reset();   // destroyed on the message thread, like in a DAW

                    if ((int) collectTracks (master).size() != (int) tracks.size())
                        countsRight = false;
                }

                juce::Thread::sleep (5);
            }

            running = false;
            audio.join();

            expect (countsRight, "the Master's track count was wrong after a delete");
            expect (blocksProcessed.load() > 100, "audio thread barely ran: " + juce::String (blocksProcessed.load()));
            expectEquals ((int) collectTracks (master).size(), (int) tracks.size());
        }
    }
};

static PluginHostTests pluginHostTests;

//==============================================================================
namespace
{
    void forEachDescendant (juce::Component& c, const std::function<void (juce::Component&)>& f)
    {
        for (auto* child : c.getChildren())
        {
            f (*child);
            forEachDescendant (*child, f);
        }
    }

    template <typename T>
    T* findDescendant (juce::Component& c)
    {
        T* found = nullptr;
        forEachDescendant (c, [&] (juce::Component& d) { if (found == nullptr) found = dynamic_cast<T*> (&d); });
        return found;
    }

    bool reallyVisible (juce::Component& c, juce::Component& top)
    {
        for (auto* p = &c; p != nullptr && p != &top; p = p->getParentComponent())
            if (! p->isVisible())
                return false;
        return true;
    }
}

class PluginEditorTests final : public juce::UnitTest
{
public:
    PluginEditorTests() : juce::UnitTest ("Window, help and tooltips", "Stu-Stu-Studio plug-in") {}

    void checkLayout (juce::Component& editor, const juce::String& what)
    {
        const auto bounds = editor.getLocalBounds();
        int problems = 0;
        juce::Component* stage = findDescendant<stage::StageView> (editor);
        const auto stageArea = stage != nullptr && reallyVisible (*stage, editor)
                                 ? editor.getLocalArea (stage->getParentComponent(), stage->getBounds()) : juce::Rectangle<int>();

        forEachDescendant (editor, [&] (juce::Component& c)
        {
            if (! reallyVisible (c, editor) || dynamic_cast<juce::ScrollBar*> (&c) != nullptr)
                return;

            const auto area = editor.getLocalArea (c.getParentComponent(), c.getBounds());

            // Inside a viewport, only what's on screen counts.
            for (auto* p = c.getParentComponent(); p != nullptr && p != &editor; p = p->getParentComponent())
                if (dynamic_cast<juce::Viewport*> (p) != nullptr)
                    return;

            if (! bounds.contains (area) && problems++ < 5)
                logMessage (what + ": " + c.getName() + " " + juce::String (typeid (c).name()) + " sticks out: " + area.toString());

            // Nothing may cover the OpenGL stage (overlays hide it first).
            if (! stageArea.isEmpty() && &c != stage && ! stage->isParentOf (&c) && ! c.isParentOf (stage)
                && area.intersects (stageArea) && problems++ < 5)
                logMessage (what + ": " + juce::String (typeid (c).name()) + " overlaps the 3D stage: " + area.toString());
        });

        expectEquals (problems, 0, what);
    }

    void checkTooltips (juce::Component& editor, const juce::String& what)
    {
        forEachDescendant (editor, [&] (juce::Component& c)
        {
            if (! reallyVisible (c, editor))
                return;

            const bool control = dynamic_cast<juce::Button*> (&c) != nullptr || dynamic_cast<juce::ComboBox*> (&c) != nullptr
                              || dynamic_cast<juce::Slider*> (&c) != nullptr;

            if (! control || dynamic_cast<juce::ScrollBar*> (c.getParentComponent()) != nullptr
                || dynamic_cast<juce::Slider*> (c.getParentComponent()) != nullptr
                || dynamic_cast<juce::ComboBox*> (c.getParentComponent()) != nullptr)
                return;

            auto* tip = dynamic_cast<juce::TooltipClient*> (&c);
            expect (tip != nullptr && tip->getTooltip().isNotEmpty(),
                    what + ": no tooltip on " + juce::String (typeid (c).name()) + " '" + c.getName()
                        + (dynamic_cast<juce::Button*> (&c) ? "' " + dynamic_cast<juce::Button*> (&c)->getButtonText() : juce::String()));
        });
    }

    void runTest() override
    {
        beginTest ("Help text exists for both modes and explains every part");
        {
            for (auto m : { PluginMode::track, PluginMode::master })
            {
                const auto sections = HelpOverlay::sectionsFor (m);
                expect (sections.size() >= 5);
                for (const auto& [heading, text] : sections)
                    expect (heading.isNotEmpty() && text.length() > 40, heading);
            }

            juce::String all;
            for (const auto& [h, t] : HelpOverlay::sectionsFor (PluginMode::master))
                all << h << " " << t << " ";

            for (auto word : { "Hold", "Snapshot", "Mono", "Target", "Low power", "Bus", "LUFS", "pan", "Screenshot", "Pause", "slow", "LIVE", "Motion" })
                expect (all.containsIgnoreCase (word), juce::String ("master help doesn't mention ") + word);
        }

        for (auto mode : { PluginMode::track, PluginMode::master })
        {
            const auto modeName = toString (mode);
            beginTest (modeName + " window: 50% .. 300% and fit-to-screen sizes lay out without overlaps; tooltips everywhere; ? shows help");

            StuProcessor p;
            p.setMode (mode);
            std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
            expect (editor != nullptr);

            const auto def = sizing::defaultSize (mode);
            std::vector<juce::Point<int>> sizes;
            for (float s : sizing::scalePresets)
                sizes.push_back ({ juce::roundToInt ((float) def.x * s), juce::roundToInt ((float) def.y * s) });
            sizes.push_back ({ 2400, 1300 });   // fit to a wide screen
            sizes.push_back ({ 1300, 2000 });   // fit to a tall (portrait) screen

            for (auto size : sizes)
            {
                const auto clamped = sizing::clampSize (size, mode, { 0, 0, 8000, 8000 });
                editor->setSize (clamped.x, clamped.y);
                checkLayout (*editor, modeName + " at " + juce::String (clamped.x) + "x" + juce::String (clamped.y));
            }

            editor->setSize (def.x, def.y);
            checkTooltips (*editor, modeName);

            if (mode == PluginMode::master)
            {
                // The Settings tab too.
                forEachDescendant (*editor, [] (juce::Component& c)
                {
                    if (auto* b = dynamic_cast<juce::TextButton*> (&c); b != nullptr && b->getButtonText() == "Settings" && b->onClick)
                        b->onClick();
                });
                editor->resized();
                checkTooltips (*editor, "Master settings");
                checkLayout (*editor, "Master settings");
            }

            auto* help = findDescendant<HelpOverlay> (*editor);
            expect (help != nullptr && ! help->isVisible());
            editor->keyPressed (juce::KeyPress ('?', juce::ModifierKeys::shiftModifier, '?'));
            expect (help->isVisible(), "? didn't open the help");

            if (auto* stage = findDescendant<stage::StageView> (*editor))
                expect (! stage->isVisible(), "the 3D view must hide under the help page");

            editor->keyPressed (juce::KeyPress (juce::KeyPress::escapeKey));
            help->keyPressed (juce::KeyPress (juce::KeyPress::escapeKey));
            expect (! help->isVisible(), "Esc didn't close the help");

            if (auto* stage = findDescendant<stage::StageView> (*editor))
                expect (stage->isVisible(), "the 3D view must come back after the help page");

            // Other keys go to the DAW (Space = play, Ctrl+S = save).
            expect (! editor->keyPressed (juce::KeyPress (' ')));
            expect (! editor->keyPressed (juce::KeyPress ('s', juce::ModifierKeys::ctrlModifier, 's')));

            editor.reset();
        }

        beginTest ("Switching modes with the window open, many times");
        {
            StuProcessor p;
            std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());

            for (int i = 0; i < 6; ++i)
            {
                p.setMode (i % 2 == 0 ? PluginMode::master : PluginMode::track);
                juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
                expect (editor->getWidth() >= sizing::minimumSize (p.getMode()).x);
            }
        }
    }
};

static PluginEditorTests pluginEditorTests;
}
