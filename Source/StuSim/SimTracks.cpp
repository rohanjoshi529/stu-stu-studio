#include "SimTracks.h"

namespace stu::sim
{
const SimTrack* tracks (int& count)
{
    static const SimTrack list[] = {
        { "Kick",            0xffef4444, -14.0f,  0.00f, 0.02f, 11.0f, 1.0f },
        { "Snare",           0xfff97316, -16.0f,  0.05f, 0.12f, 12.0f, 1.0f },
        { "Hi-Hat",          0xfff59e0b, -25.0f,  0.35f, 0.08f, 10.0f, 0.8f },
        { "Tom 1",           0xffeab308, -23.0f, -0.30f, 0.10f, 12.0f, 1.0f },
        { "Tom 2",           0xffeab308, -23.0f,  0.30f, 0.10f, 12.0f, 1.0f },
        { "Overheads",       0xfffbbf24, -21.0f,  0.00f, 0.80f,  9.0f, 0.7f },
        { "Room Mics",       0xfffcd34d, -26.0f,  0.00f, 0.90f,  8.0f, 0.6f },
        { "Bass",            0xff84cc16, -15.0f,  0.00f, 0.04f,  7.0f, 0.3f },
        { "Rhythm Gtr L",    0xff22c55e, -20.0f, -0.80f, 0.10f,  8.0f, 0.3f },
        { "Rhythm Gtr R",    0xff22c55e, -20.0f,  0.80f, 0.10f,  8.0f, 0.3f },
        { "Lead Gtr",        0xff10b981, -19.0f,  0.20f, 0.30f,  8.0f, 0.4f },
        { "Piano",           0xff14b8a6, -21.0f, -0.15f, 0.60f, 10.0f, 0.4f },
        { "Organ",           0xff06b6d4, -25.0f,  0.25f, 0.50f,  6.0f, 0.1f },
        { "Pad",             0xff3b82f6, -24.0f,  0.00f, 0.95f,  5.0f, 0.0f },
        { "Strings",         0xff6366f1, -23.0f, -0.10f, 0.85f,  6.0f, 0.1f },
        { "Synth Arp",       0xff8b5cf6, -22.0f,  0.45f, 0.40f,  9.0f, 0.6f, true },
        { "Lead Vocal",      0xffa855f7, -13.0f,  0.00f, 0.05f,  9.0f, 0.5f },
        { "Backing Vox L",   0xffc084fc, -21.0f, -0.55f, 0.20f,  9.0f, 0.4f },
        { "Backing Vox R",   0xffc084fc, -21.0f,  0.55f, 0.20f,  9.0f, 0.4f },
        { "Harmony",         0xffd946ef, -23.0f,  0.10f, 0.30f,  9.0f, 0.4f },
        { "Shaker",          0xffec4899, -27.0f,  0.60f, 0.10f, 10.0f, 0.8f },
        { "Percussion",      0xfff43f5e, -25.0f, -0.50f, 0.20f, 11.0f, 0.9f },
        { "FX Riser",        0xff94a3b8, -28.0f,  0.00f, 1.00f,  6.0f, 0.2f },
        { "Reverb Return",   0xff64748b, -26.0f,  0.00f, 1.00f,  6.0f, 0.1f },
    };

    count = (int) std::size (list);
    return list;
}

Simulator::Simulator (link::LinkHub& h) : hub (h), startMs (link::nowMs())
{
    int count = 0;
    const auto* list = tracks (count);
    states.resize ((size_t) count);

    for (int i = 0; i < count; ++i)
    {
        auto& s = states[(size_t) i];
        s.link = std::make_unique<link::TrackLink> (hub);

        // A stable ID per simulated track (so the Master keeps them apart across restarts).
        const auto a = juce::String ("StuSim/A/" + juce::String (list[i].name)).hashCode64();
        const auto b = juce::String ("StuSim/B/" + juce::String (list[i].name)).hashCode64();
        std::memcpy (s.id, &a, 8);
        std::memcpy (s.id + 8, &b, 8);
        s.phase = random.nextFloat() * juce::MathConstants<float>::twoPi;
    }
}

Simulator::~Simulator()
{
    for (auto& s : states)
        s.link->release();
}

void Simulator::setChannel (int newChannel)
{
    channel = juce::jlimit (1, link::numChannels, newChannel);

    for (auto& s : states)
        s.link->setChannel (channel);
}

void Simulator::setTrackCount (int count)
{
    trackCount = juce::jlimit (1, (int) states.size(), count);

    for (int i = trackCount; i < (int) states.size(); ++i)
        states[(size_t) i].link->release();
}

void Simulator::setRunning (bool shouldRun)
{
    running = shouldRun;

    if (! running)
        for (auto& s : states)
            s.link->release();
}

bool Simulator::isSharedMemoryAvailable()       { return hub.getSharedTable (channel) != nullptr; }
juce::String Simulator::getSharedMemoryProblem() { return hub.getSharedMemoryProblem (channel); }

void Simulator::tick()
{
    if (! running)
        return;

    const auto now = link::nowMs();
    const float dt = 1.0f / (float) link::publishRateHz;
    time += dt;

    int count = 0;
    const auto* list = tracks (count);

    for (int i = 0; i < trackCount; ++i)
    {
        auto& s = states[(size_t) i];
        const auto& def = list[i];

        // Answer the Master's Volume / Pan commands, like a real Track would.
        float volumeCmd = 0.0f, panCmd = 0.0f;

        if (s.link->takeCommand (volumeCmd, panCmd))
        {
            if (std::isfinite (volumeCmd)) s.volumeDb = juce::jlimit (-60.0f, 12.0f, volumeCmd);
            if (std::isfinite (panCmd))    s.panSetting = juce::jlimit (-1.0f, 1.0f, panCmd);
        }

        // Slow drift (+-3 dB over tens of seconds), plus faster movement for punchy tracks.
        if (random.nextFloat() < 0.01f)
            s.driftTarget = (random.nextFloat() * 2.0f - 1.0f) * 3.0f;

        s.drift += (s.driftTarget - s.drift) * 0.01f;
        s.panDrift = 0.06f * std::sin ((float) time * 0.13f + s.phase);
        const float wobble = def.punch * 2.5f * std::sin ((float) time * (2.0f + def.punch * 5.0f) + s.phase)
                           + def.punch * (random.nextFloat() - 0.5f) * 2.0f;

        const bool silent = s.volumeDb <= -59.95f;
        const float level = silent ? -100.0f : def.baseLufs + s.drift + s.volumeDb;
        const float momentary = silent ? -100.0f : level + wobble;
        const float pan = juce::jlimit (-1.0f, 1.0f, def.basePan + s.panDrift + s.panSetting * (1.0f - std::abs (def.basePan)));
        const float width = juce::jlimit (0.0f, 1.0f, def.baseWidth + 0.04f * std::sin ((float) time * 0.21f + s.phase));

        // Integrated: energy average of the loudness so far.
        if (! silent)
        {
            s.integratedEnergy += std::pow (10.0, level / 10.0);
            ++s.integratedBlocks;
        }

        const float integrated = s.integratedBlocks > 0
                                   ? (float) (10.0 * std::log10 (s.integratedEnergy / (double) s.integratedBlocks))
                                   : -100.0f;

        const float peak = silent ? -100.0f : juce::jmin (0.5f, momentary + def.crestDb);

        if (peak >= s.peakHold) { s.peakHold = peak; s.holdTicks = 45; }
        else if (s.holdTicks > 0) --s.holdTicks;
        else s.peakHold = juce::jmax (peak, s.peakHold - 0.7f);

        // Left/right RMS from the pan position.
        const float rms = silent ? -100.0f : level - 0.7f;
        const float angle = (pan + 1.0f) * juce::MathConstants<float>::pi * 0.25f;
        const float rmsL = silent ? -100.0f : rms + 20.0f * std::log10 (juce::jmax (0.001f, std::cos (angle) * 1.41421356f));
        const float rmsR = silent ? -100.0f : rms + 20.0f * std::log10 (juce::jmax (0.001f, std::sin (angle) * 1.41421356f));

        link::TrackData d {};
        std::memcpy (d.id, s.id, 16);
        juce::String (def.name).copyToUTF8 (d.name, sizeof (d.name));
        d.colourARGB = def.colour;
        d.flags = link::flagSimulated | (peak >= 0.0f ? link::flagClipped : 0u);
        d.shortTermLufs = d.displayShortTermLufs = level;
        d.momentaryLufs = d.displayMomentaryLufs = momentary;
        d.integratedLufs = integrated;
        d.peakDb[0] = d.peakDb[1] = d.displayPeakDb[0] = d.displayPeakDb[1] = peak;
        d.peakHoldDb[0] = d.peakHoldDb[1] = s.peakHold;
        d.rmsDb[0] = d.displayRmsDb[0] = rmsL;
        d.rmsDb[1] = d.displayRmsDb[1] = rmsR;
        d.pan = d.displayPan = pan;
        d.width = d.displayWidth = width;
        d.correlation = d.displayCorrelation = def.phaseTrouble ? -0.55f : 1.0f - width;
        d.volumeDb = s.volumeDb;
        d.panSetting = s.panSetting;
        d.publishCounter = ++s.counter;
        d.timestampMs = now;
        d.idSinceMs = startMs;

        s.link->setChannel (channel);
        s.link->publish (d, now);
    }
}
}
