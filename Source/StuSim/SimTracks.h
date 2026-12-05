#pragma once

#include "Shared/Link/TrackLink.h"

namespace stu::sim
{
    /** One pretend track: a fixed character (level, pan, width, how "punchy" it is)
        plus slow random drift, published exactly like a real Track-mode instance. */
    struct SimTrack
    {
        const char* name;
        std::uint32_t colour;
        float baseLufs;      // typical short-term loudness
        float basePan;       // -1..+1
        float baseWidth;     // 0..1
        float crestDb;       // peak above loudness
        float punch;         // 0 = steady (pads), 1 = very jumpy (drums)
        bool phaseTrouble = false;   // left and right partly out of phase (shows up in Mono fold)
    };

    /** The 24 tracks StuSim pretends to be. */
    const SimTrack* tracks (int& count);

    /** Runs the simulation and publishes through the link. Message thread only. */
    class Simulator
    {
    public:
        explicit Simulator (link::LinkHub&);
        ~Simulator();

        void setChannel (int channel);
        void setTrackCount (int count);   // 1..24 (extra tracks are removed from the link)
        void setRunning (bool shouldRun);
        bool isRunning() const noexcept   { return running; }

        /** Call ~30x per second. */
        void tick();

        bool isSharedMemoryAvailable();
        juce::String getSharedMemoryProblem();
        int getChannel() const noexcept     { return channel; }
        int getTrackCount() const noexcept  { return trackCount; }

    private:
        struct State
        {
            std::unique_ptr<link::TrackLink> link;
            std::uint8_t id[16] {};
            float volumeDb = 0.0f, panSetting = 0.0f;
            float drift = 0.0f, driftTarget = 0.0f, panDrift = 0.0f;
            float phase = 0.0f;
            double integratedEnergy = 0.0;
            std::uint64_t integratedBlocks = 0;
            float peakHold = -100.0f;
            int holdTicks = 0;
            std::uint32_t counter = 0;
        };

        link::LinkHub& hub;
        std::vector<State> states;
        juce::Random random;
        int channel = 1, trackCount = 24;
        bool running = true;
        std::uint64_t startMs;
        double time = 0.0;
    };
}
