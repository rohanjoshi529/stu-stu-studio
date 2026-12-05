// Unit tests for the Track <-> Master link (process-wide table + shared memory).
#include <juce_core/juce_core.h>
#include <thread>
#include "Shared/Link/LinkReader.h"

namespace stu::link
{
namespace
{
    juce::String uniquePrefix()
    {
        return "StuTest" + juce::String::toHexString (juce::Random::getSystemRandom().nextInt64()).substring (0, 10);
    }

    TrackData makeData (std::uint8_t idByte, const char* name, std::uint64_t now, float level = -20.0f)
    {
        TrackData d {};
        std::memset (d.id, idByte, sizeof (d.id));
        juce::String (name).copyToUTF8 (d.name, sizeof (d.name));
        d.shortTermLufs = d.displayShortTermLufs = level;
        d.timestampMs = now;
        d.idSinceMs = now;
        return d;
    }
}

/** Used by the cross-process test: the test program runs a copy of itself with
    "--link-child <prefix> <channel> <count> <milliseconds>" which publishes tracks. */
int runLinkChild (const juce::StringArray& args)
{
    const auto prefix = args[1];
    const int channel = args[2].getIntValue();
    const int count = args[3].getIntValue();
    const int runMs = args[4].getIntValue();

    LinkHub hub (prefix, true);
    std::vector<std::unique_ptr<TrackLink>> links;

    for (int i = 0; i < count; ++i)
    {
        links.push_back (std::make_unique<TrackLink> (hub));
        links.back()->setChannel (channel);
    }

    const auto start = nowMs();

    while (nowMs() - start < (std::uint64_t) runMs)
    {
        const auto now = nowMs();

        for (int i = 0; i < count; ++i)
        {
            auto d = makeData ((std::uint8_t) (100 + i), ("Child " + juce::String (i)).toRawUTF8(), now);
            d.idSinceMs = start;
            links[(size_t) i]->publish (d, now);

            float v = 0.0f, p = 0.0f;
            if (links[(size_t) i]->takeCommand (v, p))
                std::printf ("child %d got command %.1f\n", i, v);
        }

        juce::Thread::sleep (30);
    }

    links.clear();   // releases the slots
    return 0;
}

class LinkTests final : public juce::UnitTest
{
public:
    LinkTests() : juce::UnitTest ("Track/Master link", "Stu-Stu-Studio") {}

    void runTest() override
    {
        beginTest ("Seqlock: a reader never sees a half-written update");
        {
            auto table = std::make_unique<ChannelTable>();
            std::memset (table.get(), 0, sizeof (ChannelTable));
            auto& slot = table->slots[0];
            std::atomic<bool> stop { false };

            std::thread writer ([&]
            {
                TrackData d {};
                std::uint32_t k = 0;

                while (! stop.load())
                {
                    ++k;
                    const float f = (float) (k % 100000);
                    d.publishCounter = k;
                    d.shortTermLufs = d.momentaryLufs = d.integratedLufs = f;
                    d.pan = d.width = d.correlation = f;
                    d.volumeDb = d.panSetting = f;
                    std::memset (d.id, (int) (k & 0xff), sizeof (d.id));
                    d.timestampMs = k;
                    writeTrackData (slot, d);
                }
            });

            int good = 0, torn = 0;
            const auto start = nowMs();

            while (nowMs() - start < 400)
            {
                TrackData r;

                if (! readTrackData (slot, r))
                    continue;

                const float f = (float) (r.publishCounter % 100000);
                const bool consistent = juce::exactlyEqual (r.shortTermLufs, f) && juce::exactlyEqual (r.integratedLufs, f)
                                     && juce::exactlyEqual (r.panSetting, f)
                                     && r.id[0] == (std::uint8_t) (r.publishCounter & 0xff)
                                     && r.id[15] == r.id[0] && r.timestampMs == r.publishCounter;
                (consistent ? good : torn)++;
            }

            stop = true;
            writer.join();
            logMessage ("  " + juce::String (good) + " consistent reads, " + juce::String (torn) + " torn");
            expectEquals (torn, 0);
            expectGreaterThan (good, 100);
        }

        beginTest ("Publishing appears in the Master's list (in-process route)");
        {
            LinkHub hub (uniquePrefix(), false);
            TrackLink a (hub), b (hub);
            LinkReader reader (hub);
            const auto now = nowMs();
            a.publish (makeData (1, "Kick", now), now);
            b.publish (makeData (2, "Bass", now), now);

            std::vector<LinkedTrack> tracks;
            reader.collect (1, now, tracks);
            expectEquals ((int) tracks.size(), 2);
            expect (tracks[0].route == Route::sameProcess);
            expectEquals (juce::String::fromUTF8 (tracks[0].data.name), juce::String ("Kick"));

            b.release();
            reader.collect (1, now, tracks);
            expectEquals ((int) tracks.size(), 1, "released track disappears at once");
        }

        beginTest ("Channels are kept apart");
        {
            LinkHub hub (uniquePrefix(), false);
            TrackLink a (hub), b (hub);
            b.setChannel (3);
            LinkReader reader (hub);
            const auto now = nowMs();
            a.publish (makeData (1, "On 1", now), now);
            b.publish (makeData (2, "On 3", now), now);

            std::vector<LinkedTrack> tracks;
            reader.collect (1, now, tracks);
            expectEquals ((int) tracks.size(), 1);
            reader.collect (3, now, tracks);
            expectEquals ((int) tracks.size(), 1);
            expectEquals (juce::String::fromUTF8 (tracks[0].data.name), juce::String ("On 3"));
            reader.collect (2, now, tracks);
            expectEquals ((int) tracks.size(), 0);
        }

        beginTest ("500 ms -> greyed out, 10 s -> removed, slot reusable");
        {
            LinkHub hub (uniquePrefix(), false);
            TrackLink a (hub);
            LinkReader reader (hub);
            const std::uint64_t t0 = 1000000;
            a.publish (makeData (1, "Old", t0), t0);

            std::vector<LinkedTrack> tracks;
            reader.collect (1, t0 + 400, tracks);
            expect (tracks.size() == 1 && ! tracks[0].stale);
            reader.collect (1, t0 + 600, tracks);
            expect (tracks.size() == 1 && tracks[0].stale);
            reader.collect (1, t0 + 10001, tracks);
            expectEquals ((int) tracks.size(), 0);

            // Fill every other slot; the dead one can then be taken over.
            std::vector<std::unique_ptr<TrackLink>> others;
            for (int i = 0; i < slotsPerChannel - 1; ++i)
            {
                others.push_back (std::make_unique<TrackLink> (hub));
                others.back()->publish (makeData ((std::uint8_t) (i + 2), "x", t0 + 10001), t0 + 10001);
                expect (! others.back()->isTableFull());
            }

            TrackLink late (hub);
            late.publish (makeData (200, "Late", t0 + 10002), t0 + 10002);
            expect (! late.isTableFull(), "took over the dead slot");

            TrackLink tooMany (hub);
            tooMany.publish (makeData (201, "Too many", t0 + 10003), t0 + 10003);
            expect (tooMany.isTableFull(), "129th live track is refused");
        }

        beginTest ("Duplicated track ID: the newer copy takes a new ID");
        {
            LinkHub hub (uniquePrefix(), false);
            TrackLink original (hub), copy (hub);
            const auto now = nowMs();
            auto d1 = makeData (7, "Vocal", now);
            d1.idSinceMs = now - 60000;            // loaded a minute ago
            auto d2 = makeData (7, "Vocal copy", now);
            d2.idSinceMs = now;                    // just duplicated

            original.publish (d1, now);
            copy.publish (d2, now);
            expect (copy.shouldRegenerateId (d2, now));
            expect (! original.shouldRegenerateId (d1, now));

            // Same "since" time: exactly one of them gives way.
            d2.idSinceMs = d1.idSinceMs;
            copy.publish (d2, now);
            expect (original.shouldRegenerateId (d1, now) != copy.shouldRegenerateId (d2, now));
        }

        beginTest ("Master -> Track commands (newest wins)");
        {
            LinkHub hub (uniquePrefix(), false);
            TrackLink track (hub);
            LinkReader reader (hub);
            const auto now = nowMs();
            track.publish (makeData (1, "Snare", now), now);

            float v = 0.0f, p = 0.0f;
            expect (! track.takeCommand (v, p), "no command yet");

            std::vector<LinkedTrack> tracks;
            reader.collect (1, now, tracks);
            const float nan = std::numeric_limits<float>::quiet_NaN();
            LinkReader::sendCommand (tracks[0], -3.0f, nan);
            LinkReader::sendCommand (tracks[0], -6.5f, nan);

            expect (track.takeCommand (v, p));
            expectEquals (v, -6.5f);
            expect (std::isnan (p), "pan left alone");
            expect (! track.takeCommand (v, p), "each command is applied once");

            LinkReader::sendCommand (tracks[0], nan, 0.25f);
            expect (track.takeCommand (v, p));
            expectEquals (p, 0.25f);
        }

        beginTest ("Master presence is detected");
        {
            LinkHub hub (uniquePrefix(), false);
            TrackLink track (hub);
            LinkReader reader (hub);
            const std::uint64_t t0 = 5000000;
            expect (track.findMaster (t0) == Route::none);
            reader.writeMasterHeartbeat (1, t0);
            expect (track.findMaster (t0 + 100) == Route::sameProcess);
            expect (track.findMaster (t0 + 2000) == Route::none);
        }

        beginTest ("Shared memory: two hubs see the same table; in-process copy wins");
        {
            const auto prefix = uniquePrefix();
            {
                LinkHub hubA (prefix, true), hubB (prefix, true);
                expect (hubA.getSharedTable (1) != nullptr, hubA.getSharedMemoryProblem (1));
                expect (hubB.getSharedTable (1) != nullptr);

                TrackLink inA (hubA);
                LinkReader readerA (hubA), readerB (hubB);
                const auto now = nowMs();
                inA.publish (makeData (9, "Guitar", now), now);

                std::vector<LinkedTrack> tracks;
                readerB.collect (1, now, tracks);
                expectEquals ((int) tracks.size(), 1);
                expect (tracks[0].route == Route::sharedMemory, "other 'process' sees it via shared memory");

                readerA.collect (1, now, tracks);
                expectEquals ((int) tracks.size(), 1, "not listed twice");
                expect (tracks[0].route == Route::sameProcess);

                // Commands through shared memory.
                readerB.collect (1, now, tracks);
                LinkReader::sendCommand (tracks[0], 2.0f, std::numeric_limits<float>::quiet_NaN());
                float v = 0.0f, p = 0.0f;
                expect (inA.takeCommand (v, p));
                expectEquals (v, 2.0f);

                readerB.writeMasterHeartbeat (1, now);
                expect (inA.findMaster (now) == Route::sharedMemory);
            }
            SharedMemoryBlock::removeName (LinkHub::sharedMemoryName (prefix, 1));
        }

        beginTest ("Shared memory with a wrong magic number or version is ignored safely");
        {
            const auto prefix = uniquePrefix();
            {
                SharedMemoryBlock block;
                expect (block.open (LinkHub::sharedMemoryName (prefix, 2), sizeof (ChannelTable)));
                auto* table = static_cast<ChannelTable*> (block.getData());
                table->magicNumber = 0x12345678;   // something else using the name

                LinkHub hub (prefix, true);
                expect (hub.getSharedTable (2) == nullptr);
                expect (hub.getSharedMemoryProblem (2).contains ("incompatible"));

                table->magicNumber = magic;
                table->version = layoutVersion + 1;   // a newer Stu-Stu-Studio
                LinkHub hub2 (prefix, true);
                expect (hub2.getSharedTable (2) == nullptr);

                TrackLink track (hub2);   // still works in-process
                track.setChannel (2);
                track.publish (makeData (1, "x", nowMs()), nowMs());
                expect (! track.isTableFull());
            }
            SharedMemoryBlock::removeName (LinkHub::sharedMemoryName (prefix, 2));
        }

        beginTest ("Cross-process: tracks published by another program arrive via shared memory");
        {
            const auto prefix = uniquePrefix();
            {
                LinkHub hub (prefix, true);
                LinkReader reader (hub);
                expect (reader.isSharedMemoryAvailable (4));

                juce::ChildProcess child;
                const auto exe = juce::File::getSpecialLocation (juce::File::currentExecutableFile).getFullPathName();
                expect (child.start (juce::StringArray { exe, "--link-child", prefix, "4", "3", "3000" }));

                std::vector<LinkedTrack> tracks;
                const auto start = nowMs();

                while (nowMs() - start < 2500)
                {
                    reader.collect (4, nowMs(), tracks);

                    if (tracks.size() == 3)
                        break;

                    juce::Thread::sleep (20);
                }

                expectEquals ((int) tracks.size(), 3);

                if (! tracks.empty())
                {
                    expect (tracks[0].route == Route::sharedMemory);
                    expect (juce::String::fromUTF8 (tracks[0].data.name).startsWith ("Child"));
                    LinkReader::sendCommand (tracks[0], -12.0f, std::numeric_limits<float>::quiet_NaN());
                }

                expect (child.waitForProcessToFinish (10000));
                const auto output = child.readAllProcessOutput();
                logMessage ("  child said: " + output.trim());
                expect (output.contains ("got command -12.0"), "the other process received the command");

                reader.collect (4, nowMs(), tracks);
                expectEquals ((int) tracks.size(), 0, "gone once the other program closed");
            }
            SharedMemoryBlock::removeName (LinkHub::sharedMemoryName (prefix, 4));
        }
    }
};

static LinkTests linkTests;
}
