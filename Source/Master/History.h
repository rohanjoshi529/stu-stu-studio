#pragma once

#include <array>
#include <cmath>
#include <unordered_map>
#include <vector>
#include <juce_core/juce_core.h>
#include "Shared/Link/LinkReader.h"
#include "Shared/Meters/MeterReadings.h"

/** Pause and slow motion (Master mode, added in 1.2): only the DISPLAY goes back in time.
    The audio is never touched, and the DAW's transport is never controlled.

    - HistoryRecorder: every frame (30 per second) of every track (level, LUFS, pan, width...)
      plus the Master's own readings and the DAW's playhead, in a ring buffer of fixed size
      (allocated once when the length is set). Message thread only, never the audio thread.
    - ReplayClock: live / paused / playing back at 1x, 0.5x, 0.25x or 0.1x.
    - Calm motion: how much extra smoothing the spheres get (display only). */
namespace stu::history
{
    /** Where the DAW's playhead was (when the DAW tells us). */
    struct Playhead
    {
        bool valid = false;        // the DAW sent a position
        bool playing = false;
        bool hasBars = false;      // bars and beats known (the DAW sent a musical position)
        double seconds = 0.0;      // time on the DAW's timeline
        int bar = 1;               // 1 = the first bar
        float beat = 1.0f;         // 1.0 = the bar's first beat (1.5 = halfway to the second)
    };

    /** Bars and beats from a quarter-note position, the position of the bar start and the time signature. */
    inline void barAndBeat (double ppq, double ppqOfBarStart, int numerator, int denominator, int& bar, float& beat) noexcept
    {
        const double beatLength = 4.0 / juce::jmax (1, denominator);              // in quarter notes
        const double barLength = beatLength * juce::jmax (1, numerator);
        bar = 1 + (int) std::floor (ppqOfBarStart / barLength + 1.0e-6);
        beat = (float) (1.0 + juce::jmax (0.0, ppq - ppqOfBarStart) / beatLength);
    }

    //==========================================================================
    class HistoryRecorder
    {
    public:
        static constexpr int framesPerSecond = 30;           // like the link (link::publishRateHz)
        static constexpr int maxTracksPerFrame = 128;        // the link's slots per channel
        static constexpr int maxIdentities = 1024;           // different track names / colours remembered
        static constexpr int defaultSeconds = 60;
        static constexpr int minSeconds = 10;
        static constexpr int maxSeconds = 300;               // 5 minutes
        static constexpr std::uint64_t maxInterpolationGapMs = 1000;   // bigger gaps: no blending

        /** One recorded frame (the tracks' numbers are stored separately, compactly). */
        struct Frame
        {
            std::uint64_t timeMs = 0;
            std::uint64_t firstSample = 0;   // in the sample ring
            int numSamples = 0;
            bool held = false;               // Hold was on: the shown values are stored too
            Playhead playhead;
            MeterValues master;
        };

        HistoryRecorder() = default;

        /** Allocates the whole buffer (and clears it). 0 = release the memory. Message thread. */
        void setLengthSeconds (int seconds);
        int getLengthSeconds() const noexcept      { return lengthSeconds; }
        bool isAllocated() const noexcept          { return ! frames.empty(); }
        std::size_t getMemoryBytes() const noexcept;
        void clear() noexcept;

        /** Adds one frame. `shown` (optional) = the values on screen when Hold changes them.
            Frames must come in time order; one that isn't newer than the last is ignored.
            Only the first maxTracksPerFrame tracks are kept. */
        void record (std::uint64_t timeMs, const std::vector<link::LinkedTrack>& tracks,
                     const std::vector<link::LinkedTrack>* shown, const MeterValues& master, const Playhead& playhead);

        int getNumFrames() const noexcept          { return numFrames; }
        bool isEmpty() const noexcept              { return numFrames == 0; }
        /** 0 = the oldest frame. */
        const Frame& getFrame (int index) const noexcept   { return frames[(size_t) ((firstFrame + index) % (int) frames.size())]; }
        std::uint64_t getOldestTimeMs() const noexcept     { return numFrames > 0 ? getFrame (0).timeMs : 0; }
        std::uint64_t getNewestTimeMs() const noexcept     { return numFrames > 0 ? getFrame (numFrames - 1).timeMs : 0; }

        /** The index of the newest frame at or before `timeMs` (0 if it's older than everything). */
        int findFrame (double timeMs) const noexcept;

        /** Rebuilds the tracks, the shown (held) tracks, the Master readings and the playhead at
            any moment, blending the two nearest frames so slow motion is smooth. The set of tracks
            is the nearest frame's. Returns false if nothing is recorded. Uses only memory that
            is already there (after the first calls have sized the output vectors). */
        bool readAt (double timeMs, std::vector<link::LinkedTrack>& tracks, std::vector<link::LinkedTrack>& shown,
                     MeterValues& master, Playhead& playhead) const;

        /** The time between two frames. */
        static constexpr double frameMs = 1000.0 / framesPerSecond;

        // The numbers kept per track (16-bit each: dB in 1/100 dB, pan / width / correlation in 1/10000).
        enum Value
        {
            stLufs, rmsL, rmsR, pan, width, correlation, peakHoldL, peakHoldR, peakL, peakR, rawStLufs,
            volume, panSetting,
            heldStLufs, heldRmsL, heldRmsR, heldPan, heldWidth,
            numValues
        };

        struct Sample
        {
            std::uint16_t identity = 0;     // index into the identity table (ID, name, colour)
            std::uint8_t flags = 0;         // link flags (they all fit in 8 bits)
            std::uint8_t state = 0;         // bit 0: stale; bits 1-2: route
            std::int16_t v[numValues] {};
        };

        static std::int16_t encode (float value, bool isDb) noexcept;
        static float decode (std::int16_t value, bool isDb) noexcept;
        static bool isDbValue (int v) noexcept   { return ! (v == pan || v == width || v == correlation || v == panSetting
                                                             || v == heldPan || v == heldWidth); }

    private:
        struct Identity
        {
            std::uint8_t id[16] {};
            char name[64] {};
            std::uint32_t colourARGB = 0;
        };

        std::uint16_t identityFor (const link::TrackData&);
        void fillTrack (link::LinkedTrack&, const Sample&, const Sample* other, float otherWeight, bool shownValues) const;

        int lengthSeconds = 0;
        std::vector<Frame> frames;
        int firstFrame = 0, numFrames = 0;
        std::vector<Sample> samples;
        std::uint64_t samplesWritten = 0;

        std::vector<Identity> identities;
        std::unordered_map<std::string, std::uint16_t> identityIndex;   // key: ID bytes + name + colour
        mutable std::vector<int> scratch;   // per identity: index of its sample in the other frame (-1 = none)
    };

    //==========================================================================
    enum class ReplayState { live, paused, playing };

    /** Live / paused / playing back, and where in the recording we are. Pure logic. */
    struct ReplayClock
    {
        static constexpr std::array<float, 4> speeds { 1.0f, 0.5f, 0.25f, 0.1f };

        ReplayState state = ReplayState::live;
        double positionMs = 0.0;      // the moment shown (same clock as the recorded frames)
        int speedIndex = 0;           // into `speeds`
        bool autoPaused = false;      // paused because the DAW stopped ("Freeze when the DAW stops")

        bool isLive() const noexcept         { return state == ReplayState::live; }
        float speed() const noexcept         { return speeds[(size_t) speedIndex]; }

        void pause (double atMs) noexcept    { if (state == ReplayState::live) positionMs = atMs; state = ReplayState::paused; autoPaused = false; }
        void goLive() noexcept               { state = ReplayState::live; autoPaused = false; }
        void play (int newSpeedIndex) noexcept
        {
            speedIndex = juce::jlimit (0, (int) speeds.size() - 1, newSpeedIndex);
            state = ReplayState::playing;
            autoPaused = false;
        }

        /** Jump to a moment (dragging the timeline). Playing back stops there. */
        void seek (double ms, double oldestMs, double newestMs) noexcept
        {
            positionMs = juce::jlimit (oldestMs, juce::jmax (oldestMs, newestMs), ms);
            state = ReplayState::paused;
            autoPaused = false;
        }

        /** "[": slower (from live: pause now and play slower from here). "]": faster. */
        void slower (double newestMs) noexcept
        {
            if (state == ReplayState::live)
            {
                pause (newestMs);
                play (1);
                return;
            }

            play (state == ReplayState::playing ? speedIndex + 1 : speedIndex);
        }

        void faster() noexcept
        {
            if (state == ReplayState::live)
                return;

            play (state == ReplayState::playing ? speedIndex - 1 : speedIndex);
        }

        /** Moves the playback on by `realMs` of real time. Returns true when it caught up with
            the newest frame (it then goes live). Keeps the position inside the recording. */
        bool advance (double realMs, double oldestMs, double newestMs) noexcept
        {
            if (state == ReplayState::live)
                return false;

            if (state == ReplayState::playing)
                positionMs += realMs * speed();

            if (positionMs < oldestMs)
                positionMs = oldestMs;   // what was shown has been overwritten: the oldest moment left

            if (state == ReplayState::playing && positionMs >= newestMs)
            {
                goLive();
                return true;
            }

            return false;
        }
    };

    //==========================================================================
    // Calm motion: extra smoothing of the spheres' movement (display only, the numbers stay exact).

    /** 0 = Fast (no extra smoothing: exactly as before 1.2) .. 1 = Calm. Returns the time constant in seconds. */
    inline float motionTimeConstant (float calm) noexcept
    {
        calm = juce::jlimit (0.0f, 1.0f, calm);
        return calm < 0.001f ? 0.0f : 0.04f + 0.76f * calm * calm;   // up to 0.8 s
    }

    /** How far to move towards the target this frame (1 = all the way). */
    inline float smoothingStep (float dtSeconds, float timeConstant) noexcept
    {
        if (timeConstant <= 0.0f)
            return 1.0f;

        return 1.0f - std::exp (-juce::jmax (0.0f, dtSeconds) / timeConstant);
    }

    /** "1:05.3 ago", "12.4 s ago", "now". */
    juce::String describeAgo (double msBeforeNewest);
}
