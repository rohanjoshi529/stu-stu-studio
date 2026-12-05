#include "History.h"

namespace stu::history
{
//==============================================================================
std::int16_t HistoryRecorder::encode (float value, bool isDb) noexcept
{
    if (! std::isfinite (value))
        value = isDb ? MeterValues::silenceDb : 0.0f;

    const float scaled = isDb ? value * 100.0f : value * 10000.0f;
    return (std::int16_t) juce::jlimit (-32767, 32767, juce::roundToInt (scaled));
}

float HistoryRecorder::decode (std::int16_t value, bool isDb) noexcept
{
    return isDb ? (float) value * 0.01f : (float) value * 0.0001f;
}

void HistoryRecorder::setLengthSeconds (int seconds)
{
    if (seconds <= 0)
    {
        lengthSeconds = 0;
        std::vector<Frame>().swap (frames);
        std::vector<Sample>().swap (samples);
        std::vector<Identity>().swap (identities);
        std::vector<int>().swap (scratch);
        identityIndex.clear();
        firstFrame = numFrames = 0;
        samplesWritten = 0;
        return;
    }

    seconds = juce::jlimit (minSeconds, maxSeconds, seconds);

    if (seconds == lengthSeconds && isAllocated())
        return;

    lengthSeconds = seconds;
    const auto numFramesWanted = (size_t) (seconds * framesPerSecond);
    frames.assign (numFramesWanted, Frame {});
    samples.assign (numFramesWanted * (size_t) maxTracksPerFrame, Sample {});
    identities.reserve ((size_t) maxIdentities);
    identityIndex.reserve ((size_t) maxIdentities);
    scratch.assign ((size_t) maxIdentities, -1);
    clear();
}

std::size_t HistoryRecorder::getMemoryBytes() const noexcept
{
    return frames.capacity() * sizeof (Frame) + samples.capacity() * sizeof (Sample) + identities.capacity() * sizeof (Identity);
}

void HistoryRecorder::clear() noexcept
{
    firstFrame = numFrames = 0;
    samplesWritten = 0;
    identities.clear();
    identityIndex.clear();
}

std::uint16_t HistoryRecorder::identityFor (const link::TrackData& d)
{
    const auto nameLength = strnlen (d.name, sizeof (d.name));
    std::string key;
    key.reserve (16 + nameLength + 4);
    key.append (reinterpret_cast<const char*> (d.id), 16);
    key.append (d.name, nameLength);
    key.append (reinterpret_cast<const char*> (&d.colourARGB), 4);

    if (const auto it = identityIndex.find (key); it != identityIndex.end())
        return it->second;

    Identity identity;
    std::memcpy (identity.id, d.id, sizeof (identity.id));
    std::memcpy (identity.name, d.name, nameLength);
    identity.name[juce::jmin (nameLength, sizeof (identity.name) - 1)] = 0;
    identity.colourARGB = d.colourARGB;
    identities.push_back (identity);

    const auto index = (std::uint16_t) (identities.size() - 1);
    identityIndex.emplace (std::move (key), index);
    return index;
}

void HistoryRecorder::record (std::uint64_t timeMs, const std::vector<link::LinkedTrack>& tracks,
                              const std::vector<link::LinkedTrack>* shown, const MeterValues& master, const Playhead& playhead)
{
    if (! isAllocated())
        return;

    if (numFrames > 0 && timeMs <= getNewestTimeMs())
        return;

    const int capacity = (int) frames.size();

    if (numFrames == capacity)
    {
        firstFrame = (firstFrame + 1) % capacity;
        --numFrames;
    }

    // Identities first. Very many renames fill the table: then the history starts again
    // (rather than showing wrong names); clear() resets the frames too.
    const int n = juce::jmin ((int) tracks.size(), maxTracksPerFrame);

    if ((int) identities.size() + n > maxIdentities)
        clear();

    std::array<std::uint16_t, maxTracksPerFrame> ids {};

    for (int i = 0; i < n; ++i)
        ids[(size_t) i] = identityFor (tracks[(size_t) i].data);

    auto& f = frames[(size_t) ((firstFrame + numFrames) % capacity)];
    f.timeMs = timeMs;
    f.firstSample = samplesWritten;
    f.numSamples = n;
    f.held = shown != nullptr && shown->size() == tracks.size();
    f.playhead = playhead;
    f.master = master;

    for (int i = 0; i < n; ++i)
    {
        const auto& t = tracks[(size_t) i];
        const auto& d = t.data;
        Sample s;
        s.identity = ids[(size_t) i];
        s.flags = (std::uint8_t) (d.flags & 0xffu);
        s.state = (std::uint8_t) ((t.stale ? 1 : 0) | (((int) t.route & 3) << 1));

        const auto put = [&s] (Value v, float x) { s.v[v] = encode (x, isDbValue (v)); };
        put (stLufs, d.displayShortTermLufs);
        put (rmsL, d.displayRmsDb[0]);
        put (rmsR, d.displayRmsDb[1]);
        put (pan, d.displayPan);
        put (width, d.displayWidth);
        put (correlation, d.displayCorrelation);
        put (peakHoldL, d.peakHoldDb[0]);
        put (peakHoldR, d.peakHoldDb[1]);
        put (peakL, d.peakDb[0]);
        put (peakR, d.peakDb[1]);
        put (rawStLufs, d.shortTermLufs);
        put (volume, d.volumeDb);
        put (panSetting, d.panSetting);

        const auto& h = f.held ? (*shown)[(size_t) i].data : d;
        put (heldStLufs, h.displayShortTermLufs);
        put (heldRmsL, h.displayRmsDb[0]);
        put (heldRmsR, h.displayRmsDb[1]);
        put (heldPan, h.displayPan);
        put (heldWidth, h.displayWidth);

        samples[(size_t) (samplesWritten % samples.size())] = s;
        ++samplesWritten;
    }

    ++numFrames;
}

int HistoryRecorder::findFrame (double timeMs) const noexcept
{
    if (numFrames == 0 || timeMs <= (double) getOldestTimeMs())
        return 0;

    int lo = 0, hi = numFrames - 1;   // the answer is in [lo, hi]

    while (lo < hi)
    {
        const int mid = (lo + hi + 1) / 2;

        if ((double) getFrame (mid).timeMs <= timeMs)
            lo = mid;
        else
            hi = mid - 1;
    }

    return lo;
}

void HistoryRecorder::fillTrack (link::LinkedTrack& t, const Sample& s, const Sample* other, float w, bool shownValues) const
{
    const auto value = [&] (Value v)
    {
        const bool db = isDbValue (v);
        const float a = decode (s.v[v], db);
        return other != nullptr ? a + (decode (other->v[v], db) - a) * w : a;
    };

    const auto& identity = identities[s.identity];
    auto& d = t.data;
    d = link::TrackData {};
    std::memcpy (d.id, identity.id, sizeof (d.id));
    std::memcpy (d.name, identity.name, sizeof (d.name));
    d.colourARGB = identity.colourARGB;
    d.flags = s.flags;

    d.displayShortTermLufs = value (shownValues ? heldStLufs : stLufs);
    d.displayRmsDb[0] = value (shownValues ? heldRmsL : rmsL);
    d.displayRmsDb[1] = value (shownValues ? heldRmsR : rmsR);
    d.displayPan = value (shownValues ? heldPan : pan);
    d.displayWidth = value (shownValues ? heldWidth : width);
    d.displayCorrelation = value (correlation);
    d.peakHoldDb[0] = value (peakHoldL);
    d.peakHoldDb[1] = value (peakHoldR);
    d.peakDb[0] = d.displayPeakDb[0] = value (peakL);
    d.peakDb[1] = d.displayPeakDb[1] = value (peakR);
    d.shortTermLufs = value (rawStLufs);
    d.momentaryLufs = d.displayMomentaryLufs = d.displayShortTermLufs;
    d.integratedLufs = MeterValues::silenceDb;
    d.rmsDb[0] = d.displayRmsDb[0];
    d.rmsDb[1] = d.displayRmsDb[1];
    d.pan = d.displayPan;
    d.width = d.displayWidth;
    d.correlation = d.displayCorrelation;
    d.volumeDb = value (volume);
    d.panSetting = value (panSetting);

    t.stale = (s.state & 1) != 0;
    t.route = (link::Route) ((s.state >> 1) & 3);
    t.ageMs = 0;
    t.table = nullptr;   // a recording: no commands can be sent to it
    t.slot = -1;
}

namespace
{
    MeterValues blend (const MeterValues& a, const MeterValues& b, float w) noexcept
    {
        if (w <= 0.0f)
            return a;

        MeterValues m = w < 0.5f ? a : b;
        const auto mix = [w] (float x, float y) { return x + (y - x) * w; };

        for (int c = 0; c < 2; ++c)
        {
            m.peakDb[c] = mix (a.peakDb[c], b.peakDb[c]);
            m.peakHoldDb[c] = mix (a.peakHoldDb[c], b.peakHoldDb[c]);
            m.rmsDb[c] = mix (a.rmsDb[c], b.rmsDb[c]);
            m.truePeakDb[c] = mix (a.truePeakDb[c], b.truePeakDb[c]);
            m.displayPeakDb[c] = mix (a.displayPeakDb[c], b.displayPeakDb[c]);
            m.displayRmsDb[c] = mix (a.displayRmsDb[c], b.displayRmsDb[c]);
        }

        m.momentaryLufs = mix (a.momentaryLufs, b.momentaryLufs);
        m.shortTermLufs = mix (a.shortTermLufs, b.shortTermLufs);
        m.integratedLufs = mix (a.integratedLufs, b.integratedLufs);
        m.pan = mix (a.pan, b.pan);
        m.width = mix (a.width, b.width);
        m.correlation = mix (a.correlation, b.correlation);
        m.truePeakMaxDb = mix (a.truePeakMaxDb, b.truePeakMaxDb);
        m.loudnessRange = mix (a.loudnessRange, b.loudnessRange);
        m.balanceDb = mix (a.balanceDb, b.balanceDb);
        m.displayMomentaryLufs = mix (a.displayMomentaryLufs, b.displayMomentaryLufs);
        m.displayShortTermLufs = mix (a.displayShortTermLufs, b.displayShortTermLufs);
        m.displayPan = mix (a.displayPan, b.displayPan);
        m.displayWidth = mix (a.displayWidth, b.displayWidth);
        m.displayCorrelation = mix (a.displayCorrelation, b.displayCorrelation);
        m.displayBalanceDb = mix (a.displayBalanceDb, b.displayBalanceDb);
        return m;
    }
}

bool HistoryRecorder::readAt (double timeMs, std::vector<link::LinkedTrack>& tracks, std::vector<link::LinkedTrack>& shown,
                              MeterValues& master, Playhead& playhead) const
{
    if (numFrames == 0)
        return false;

    const int i = findFrame (timeMs);
    const auto& a = getFrame (i);
    const auto& b = i + 1 < numFrames ? getFrame (i + 1) : a;
    float frac = 0.0f;

    if (&a != &b)
    {
        frac = (float) juce::jlimit (0.0, 1.0, (timeMs - (double) a.timeMs) / (double) (b.timeMs - a.timeMs));

        if (b.timeMs - a.timeMs > maxInterpolationGapMs)
            frac = frac < 0.5f ? 0.0f : 1.0f;   // a gap in the recording: don't blend across it
    }

    const bool nearestIsA = frac < 0.5f;
    const auto& nearest = nearestIsA ? a : b;
    const auto& other = nearestIsA ? b : a;
    const float otherWeight = nearestIsA ? frac : 1.0f - frac;
    const bool blendTracks = &nearest != &other && otherWeight > 0.0f;

    const auto sampleAt = [this] (const Frame& f, int k) -> const Sample&
    {
        return samples[(size_t) ((f.firstSample + (std::uint64_t) k) % samples.size())];
    };

    // Which sample of the other frame belongs to each track.
    if (blendTracks)
        for (int k = 0; k < other.numSamples; ++k)
            scratch[sampleAt (other, k).identity] = k;

    tracks.resize ((size_t) nearest.numSamples);
    shown.resize ((size_t) nearest.numSamples);

    for (int k = 0; k < nearest.numSamples; ++k)
    {
        const auto& s = sampleAt (nearest, k);
        const Sample* o = nullptr;

        // The same track (same ID, name and colour) in the other frame.
        if (blendTracks && scratch[s.identity] >= 0)
            o = &sampleAt (other, scratch[s.identity]);

        fillTrack (tracks[(size_t) k], s, o, otherWeight, false);
        fillTrack (shown[(size_t) k], s, o, otherWeight, nearest.held);
    }

    if (blendTracks)
        for (int k = 0; k < other.numSamples; ++k)
            scratch[sampleAt (other, k).identity] = -1;

    master = &nearest != &other ? blend (nearest.master, other.master, otherWeight) : nearest.master;
    playhead = nearest.playhead;

    if (otherWeight > 0.0f && nearest.playhead.valid && other.playhead.valid)
    {
        playhead.seconds += (other.playhead.seconds - nearest.playhead.seconds) * otherWeight;

        if (nearest.playhead.hasBars && other.playhead.hasBars && nearest.playhead.bar == other.playhead.bar)
            playhead.beat += (other.playhead.beat - nearest.playhead.beat) * otherWeight;
    }

    return true;
}

//==============================================================================
juce::String describeAgo (double ms)
{
    if (ms < 50.0)
        return "now";

    const double seconds = ms / 1000.0;

    if (seconds < 60.0)
        return juce::String (seconds, 1) + " s ago";

    const int minutes = (int) (seconds / 60.0);
    const double rest = seconds - minutes * 60.0;
    return juce::String (minutes) + ":" + (rest < 10.0 ? "0" : "") + juce::String (rest, 1) + " ago";
}
}
