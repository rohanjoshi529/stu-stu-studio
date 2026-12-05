#pragma once

// The mixing tools' logic: targets, hold averaging, pan crowding, mono fold and the
// keyboard shortcuts. Plain C++ (no JUCE), so every rule here is unit-tested.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <deque>
#include <string>
#include <vector>

namespace stu::tools
{
    using TrackKey = std::array<std::uint8_t, 16>;

    constexpr float silentDb = -99.0f;   // values at or below this mean "no signal"

    inline float dbToEnergy (float db) noexcept     { return db <= silentDb ? 0.0f : std::pow (10.0f, db * 0.1f); }
    inline float energyToDb (double e) noexcept     { return e <= 1.0e-12 ? -100.0f : (float) (10.0 * std::log10 (e)); }

    /** "L15" / "C" / "R30" (pan -1..+1). */
    inline std::string panText (float pan)
    {
        const int amount = (int) std::lround (std::clamp (pan, -1.0f, 1.0f) * 100.0f);
        if (amount == 0)
            return "C";
        return (amount < 0 ? "L" : "R") + std::to_string (std::abs (amount));
    }

    //==========================================================================
    // Targets: where the user wants a track (absolute short-term LUFS + pan).
    //==========================================================================
    struct Target
    {
        float lufs = -20.0f;
        float pan = 0.0f;       // -1..+1
    };

    struct Tolerance
    {
        float db = 0.5f;          // level: within ±db counts as on target
        float panPoints = 3.0f;   // pan: within ±panPoints (of 100) counts as on target
    };

    constexpr std::array<float, 4> levelToleranceChoices { 0.25f, 0.5f, 1.0f, 2.0f };
    constexpr std::array<float, 4> panToleranceChoices   { 1.0f, 3.0f, 5.0f, 10.0f };

    // The Track instance's own Volume range.
    constexpr float minVolumeDb = -60.0f, maxVolumeDb = 12.0f;

    struct TargetCheck
    {
        bool valid = false;      // false: the track has no signal, so no level can be compared
        float deltaDb = 0.0f;    // level change needed (target - current)
        float fromPan = 0.0f, toPan = 0.0f;
        bool levelOk = false, panOk = false;
        bool ok = false;         // both within tolerance
    };

    inline TargetCheck checkTarget (float currentLufs, float currentPan, Target target, Tolerance tol) noexcept
    {
        TargetCheck c;
        c.fromPan = currentPan;
        c.toPan = target.pan;
        c.panOk = std::abs (target.pan - currentPan) * 100.0f <= tol.panPoints + 1.0e-3f;

        if (currentLufs <= silentDb)
            return c;

        c.valid = true;
        c.deltaDb = target.lufs - currentLufs;
        c.levelOk = std::abs (c.deltaDb) <= tol.db + 1.0e-4f;
        c.ok = c.levelOk && c.panOk;
        return c;
    }

    /** The label on the line from the sphere to its target, e.g. "+2.5 dB, pan R15 → R30". */
    inline std::string describeChange (const TargetCheck& c)
    {
        if (! c.valid)
            return "no signal";

        if (c.ok)
            return "on target";

        std::string level;

        if (c.levelOk)
            level = "level OK";
        else
        {
            const float rounded = std::round (c.deltaDb * 10.0f) / 10.0f;
            char buffer[32];
            std::snprintf (buffer, sizeof (buffer), "%+.1f dB", (double) rounded);
            level = buffer;
        }

        const std::string pan = c.panOk ? std::string ("pan OK")
                                        : "pan " + panText (c.fromPan) + " \xe2\x86\x92 " + panText (c.toPan);   // →
        return level + ", " + pan;
    }

    /** What "Apply" sends to the track's own Volume / Pan. */
    struct ApplyPlan
    {
        float volumeDb = 0.0f;
        float panSetting = 0.0f;
        float wantedVolumeDb = 0.0f;   // before limiting to the Volume range
        bool outOfRange = false;       // the Volume range wasn't enough
    };

    /** Level: loudness changes one-for-one with gain, so the Volume moves by exactly the
        difference. Pan: the knob moves by the difference between where the track sits
        and where it should be (re-checked and nudged later, see nudgePan). */
    inline ApplyPlan planApply (float volumeDb, float panSetting, const TargetCheck& c) noexcept
    {
        ApplyPlan p;
        p.wantedVolumeDb = c.valid ? volumeDb + c.deltaDb : volumeDb;
        p.volumeDb = std::clamp (p.wantedVolumeDb, minVolumeDb, maxVolumeDb);
        p.outOfRange = p.wantedVolumeDb > maxVolumeDb + 0.05f || (c.valid && p.wantedVolumeDb < minVolumeDb + 0.05f);
        p.panSetting = std::clamp (panSetting + (c.toPan - c.fromPan), -1.0f, 1.0f);
        return p;
    }

    /** Stereo tracks don't follow the Pan knob one-for-one, so Apply looks again after a
        second and moves the knob by the remaining difference, up to `maxPanNudges` times. */
    inline float nudgePan (float panSetting, float measuredPan, float targetPan) noexcept
    {
        return std::clamp (panSetting + (targetPan - measuredPan), -1.0f, 1.0f);
    }

    constexpr int maxPanNudges = 3;
    constexpr std::uint64_t nudgeDelayMs = 1000;
    constexpr std::uint64_t applyingShownMs = 3500;   // "applying…" while short-term loudness catches up

    //==========================================================================
    // Hold: averages over a window, so the picture is steady enough to decide on.
    //==========================================================================
    enum class HoldWindow { seconds5 = 0, seconds30, sinceReset };

    inline const char* holdWindowName (HoldWindow w) noexcept
    {
        return w == HoldWindow::seconds5 ? "5 s" : (w == HoldWindow::seconds30 ? "30 s" : "since reset");
    }

    inline const char* holdWindowStateName (HoldWindow w) noexcept
    {
        return w == HoldWindow::seconds5 ? "5s" : (w == HoldWindow::seconds30 ? "30s" : "sinceReset");
    }

    inline HoldWindow holdWindowFromStateName (const std::string& s) noexcept
    {
        return s == "30s" ? HoldWindow::seconds30 : (s == "sinceReset" ? HoldWindow::sinceReset : HoldWindow::seconds5);
    }

    struct HoldSample
    {
        float lufs = -100.0f;      // short-term loudness
        float levelDb = -100.0f;   // RMS level (dBFS)
        float pan = 0.0f;
        float width = 0.0f;
    };

    /** One track's running averages. Message thread, fed ~30x per second.
        Loudness and level are averaged as energy (not by averaging dB numbers); pan and
        width are weighted by loudness, so quiet moments don't pull them around. */
    class HoldAverager
    {
    public:
        void add (std::uint64_t nowMs, const HoldSample& s)
        {
            Entry e;
            e.timeMs = nowMs;
            e.energy = dbToEnergy (s.lufs);
            e.level = dbToEnergy (s.levelDb);
            e.pan = std::clamp (s.pan, -1.0f, 1.0f);
            e.width = std::clamp (s.width, 0.0f, 1.0f);

            last5.add (e, 5000, nowMs);
            last30.add (e, 30000, nowMs);
            sinceReset.add (e, 0, nowMs);

            if (e.energy > 0.0f)
            {
                lastPan = e.pan;
                lastWidth = e.width;
            }
        }

        void resetSinceReset()   { sinceReset = {}; }

        HoldSample average (HoldWindow w) const
        {
            const auto& sum = w == HoldWindow::seconds5 ? last5 : (w == HoldWindow::seconds30 ? last30 : sinceReset);
            HoldSample r;

            if (sum.count == 0)
                return r;

            r.lufs = energyToDb (sum.energy / (double) sum.count);
            r.levelDb = energyToDb (sum.level / (double) sum.count);
            r.pan = sum.energy > 1.0e-12 ? (float) std::clamp (sum.energyPan / sum.energy, -1.0, 1.0) : lastPan;
            r.width = sum.energy > 1.0e-12 ? (float) std::clamp (sum.energyWidth / sum.energy, 0.0, 1.0) : lastWidth;
            return r;
        }

        /** How many seconds the window actually covers so far. */
        float coveredSeconds (HoldWindow w, std::uint64_t nowMs) const
        {
            const auto& sum = w == HoldWindow::seconds5 ? last5 : (w == HoldWindow::seconds30 ? last30 : sinceReset);
            return sum.count == 0 ? 0.0f : (float) (nowMs - sum.firstMs) * 0.001f;
        }

    private:
        struct Entry
        {
            std::uint64_t timeMs = 0;
            float energy = 0, level = 0, pan = 0, width = 0;
        };

        // Running sums over a sliding window (spanMs = 0: everything since the last reset).
        struct Window
        {
            std::deque<Entry> entries;
            double energy = 0, level = 0, energyPan = 0, energyWidth = 0;
            std::size_t count = 0;
            std::uint64_t firstMs = 0;

            void add (const Entry& e, std::uint64_t spanMs, std::uint64_t nowMs)
            {
                if (count == 0)
                    firstMs = e.timeMs;

                apply (e, 1.0);
                ++count;

                if (spanMs == 0)
                    return;

                entries.push_back (e);

                while (! entries.empty() && nowMs - entries.front().timeMs > spanMs)
                {
                    apply (entries.front(), -1.0);
                    entries.pop_front();
                    --count;
                }

                firstMs = entries.empty() ? nowMs : entries.front().timeMs;

                if (entries.empty())
                    energy = level = energyPan = energyWidth = 0.0;

                // Rounding can't make a sum of energies negative.
                energy = std::max (0.0, energy);
                level = std::max (0.0, level);
            }

            void apply (const Entry& e, double sign)
            {
                energy += sign * e.energy;
                level += sign * e.level;
                energyPan += sign * e.energy * e.pan;
                energyWidth += sign * e.energy * e.width;
            }
        };

        Window last5, last30, sinceReset;
        float lastPan = 0.0f, lastWidth = 0.0f;
    };

    //==========================================================================
    // Pan crowding and the left / right weight of the mix.
    //==========================================================================
    struct CrowdInput
    {
        float pan = 0.0f;
        float lufs = -100.0f;
        bool counts = true;        // false: bus, hidden, stale, bypassed, no audio
    };

    struct Crowd
    {
        float centrePan = 0.0f, minPan = 0.0f, maxPan = 0.0f;
        std::vector<int> members;  // indices into the input
    };

    constexpr float crowdLoudWindowDb = 10.0f;   // "loud" = within 10 dB of the loudest track
    constexpr float crowdPanSpan = 0.10f;        // all within 10 pan points of each other
    constexpr int crowdMinTracks = 3;

    /** Groups of loud tracks sitting at nearly the same pan position (the biggest first). */
    inline std::vector<Crowd> findCrowds (const std::vector<CrowdInput>& in,
                                          float loudWindowDb = crowdLoudWindowDb,
                                          float panSpan = crowdPanSpan,
                                          int minTracks = crowdMinTracks)
    {
        float loudest = -100.0f;

        for (const auto& t : in)
            if (t.counts && t.lufs > silentDb)
                loudest = std::max (loudest, t.lufs);

        std::vector<int> loud;

        for (int i = 0; i < (int) in.size(); ++i)
            if (in[(size_t) i].counts && in[(size_t) i].lufs > silentDb && in[(size_t) i].lufs >= loudest - loudWindowDb)
                loud.push_back (i);

        std::sort (loud.begin(), loud.end(), [&] (int a, int b) { return in[(size_t) a].pan < in[(size_t) b].pan; });

        std::vector<Crowd> crowds;
        std::vector<bool> used (loud.size(), false);

        for (;;)
        {
            // The largest group of unused tracks within `panSpan` of each other.
            size_t bestStart = 0, bestCount = 0;

            for (size_t i = 0; i < loud.size(); ++i)
            {
                if (used[i])
                    continue;

                size_t count = 0;

                for (size_t j = i; j < loud.size() && ! used[j]
                                   && in[(size_t) loud[j]].pan - in[(size_t) loud[i]].pan <= panSpan + 1.0e-4f; ++j)
                    ++count;

                if (count > bestCount)
                {
                    bestCount = count;
                    bestStart = i;
                }
            }

            if ((int) bestCount < minTracks)
                break;

            Crowd c;
            float sum = 0.0f;

            for (size_t j = bestStart; j < bestStart + bestCount; ++j)
            {
                used[j] = true;
                c.members.push_back (loud[j]);
                sum += in[(size_t) loud[j]].pan;
            }

            c.minPan = in[(size_t) loud[bestStart]].pan;
            c.maxPan = in[(size_t) loud[bestStart + bestCount - 1]].pan;
            c.centrePan = sum / (float) bestCount;
            crowds.push_back (std::move (c));
        }

        return crowds;
    }

    inline std::string describeCrowd (const Crowd& c)
    {
        // Rounded to 5 pan points: "around C", "around R25".
        return std::to_string (c.members.size()) + " loud tracks around " + panText (std::round (c.centrePan * 20.0f) / 20.0f);
    }

    /** Share of the tracks' combined loudness on the left (0..1), splitting each track
        between the speakers by its pan (constant power). -1 when nothing is playing. */
    inline float leftWeight (const std::vector<CrowdInput>& in)
    {
        double left = 0.0, right = 0.0;

        for (const auto& t : in)
        {
            if (! t.counts)
                continue;

            const double e = dbToEnergy (t.lufs);
            const double angle = (std::clamp (t.pan, -1.0f, 1.0f) + 1.0) * 0.25 * 3.14159265358979;
            left += e * std::cos (angle) * std::cos (angle);
            right += e * std::sin (angle) * std::sin (angle);
        }

        return left + right > 1.0e-12 ? (float) (left / (left + right)) : -1.0f;
    }

    //==========================================================================
    // Mono fold: how much a track loses when the mix is summed to mono.
    //==========================================================================
    struct MonoFold
    {
        bool valid = false;
        float lossDb = 0.0f;       // <= 0 (0 = nothing lost)
        bool phaseProblem = false; // left and right partly cancel (negative correlation)
        int severity = 0;          // 0 fine, 1 noticeable (orange), 2 big loss or phase problem (red)
    };

    constexpr float monoWarnDb = 3.5f;      // a hard-panned or wide uncorrelated track loses ~3 dB: that's normal
    constexpr float monoBadDb = 6.0f;
    constexpr float monoPhaseCorrelation = -0.2f;
    constexpr float monoMaxLossDb = 40.0f;

    /** From each channel's level and the correlation of left and right:
        mono = (L + R) / 2 on both speakers, compared with the stereo level.
        Centred mono source: 0 dB. Wide uncorrelated or hard-panned: about -3 dB.
        Opposite phase: much more. */
    inline MonoFold monoFold (float leftDb, float rightDb, float correlation) noexcept
    {
        MonoFold m;
        const double l = dbToEnergy (leftDb), r = dbToEnergy (rightDb);

        if (l + r <= 1.0e-12)
            return m;

        const double rho = std::clamp ((double) correlation, -1.0, 1.0);
        const double ratio = (1.0 + 2.0 * rho * std::sqrt (l * r) / (l + r)) * 0.5;
        m.valid = true;
        m.lossDb = std::max (-monoMaxLossDb, energyToDb (ratio));
        m.lossDb = std::min (0.0f, m.lossDb);
        m.phaseProblem = correlation < monoPhaseCorrelation;
        m.severity = (m.phaseProblem || -m.lossDb > monoBadDb) ? 2 : (-m.lossDb > monoWarnDb ? 1 : 0);
        return m;
    }

    //==========================================================================
    // Keyboard shortcuts: only these plain keys; anything else goes back to the DAW.
    //==========================================================================
    enum class Shortcut { none, cameraFront, cameraTop, cameraFree, setTarget, hold, snapshot, monoFold, fitToScreen, help,
                          screenshot,     // C (Master mode, added in 1.1)
                          pause, live, slower, faster };   // P, L, [, ] (Master mode, added in 1.2)

    /** `character` = the typed character. Any modifier key (Ctrl, Alt, Cmd, Shift) means
        "not ours", so the DAW's own shortcuts (Ctrl+S, Shift+M, ...) keep working. */
    inline Shortcut shortcutFor (int character, bool ctrl, bool alt, bool cmd, bool shift) noexcept
    {
        if (ctrl || alt || cmd)
            return Shortcut::none;

        // "?" needs Shift on most keyboards, so it is the one key allowed with Shift.
        if (character == '?')
            return Shortcut::help;

        if (shift)
            return Shortcut::none;

        switch (character)
        {
            case '1': return Shortcut::cameraFront;
            case '2': return Shortcut::cameraTop;
            case '3': return Shortcut::cameraFree;
            case 't': case 'T': return Shortcut::setTarget;
            case 'h': case 'H': return Shortcut::hold;
            case 's': case 'S': return Shortcut::snapshot;
            case 'm': case 'M': return Shortcut::monoFold;
            case 'f': case 'F': return Shortcut::fitToScreen;
            case 'c': case 'C': return Shortcut::screenshot;
            case 'p': case 'P': return Shortcut::pause;
            case 'l': case 'L': return Shortcut::live;
            case '[': return Shortcut::slower;
            case ']': return Shortcut::faster;
            default: return Shortcut::none;
        }
    }

    constexpr int maxSnapshots = 20;
    constexpr int maxSnapshotNameLength = 40;
}
