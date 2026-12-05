#pragma once

#include <algorithm>
#include <cmath>

/** The Master's "verdicts" on the full mix, as plain functions (no UI, no JUCE),
    so the unit tests can check them directly:
      - loudness targets (how far off the target loudness and true-peak ceiling), and
      - the coverage check (how much of the mix comes from tracks without Stu-Stu-Studio). */
namespace stu::mix
{
    //==============================================================================
    // Loudness targets
    enum class TargetPreset : int { streaming = 0, appleMusic = 1, club = 2, custom = 3 };
    constexpr int numTargetPresets = 4;

    constexpr float defaultCeilingDbtp = -1.0f;
    constexpr float defaultCustomLufs  = -14.0f;
    constexpr float minTargetLufs = -30.0f, maxTargetLufs = -5.0f;
    constexpr float minCeilingDbtp = -6.0f, maxCeilingDbtp = 0.0f;
    constexpr float onTargetToleranceLu = 0.5f;   // within this counts as "on target"

    inline TargetPreset presetFromIndex (int index) noexcept
    {
        return (TargetPreset) std::clamp (index, 0, numTargetPresets - 1);
    }

    inline const char* presetName (TargetPreset p) noexcept
    {
        switch (p)
        {
            case TargetPreset::streaming:  return "Streaming";
            case TargetPreset::appleMusic: return "Apple Music";
            case TargetPreset::club:       return "Loud / Club";
            case TargetPreset::custom:     return "Custom";
        }

        return "Streaming";
    }

    /** Stable names for the saved state (never change these). */
    inline const char* presetStateName (TargetPreset p) noexcept
    {
        switch (p)
        {
            case TargetPreset::streaming:  return "streaming";
            case TargetPreset::appleMusic: return "appleMusic";
            case TargetPreset::club:       return "club";
            case TargetPreset::custom:     return "custom";
        }

        return "streaming";
    }

    /** Target loudness in LUFS. */
    inline float presetLufs (TargetPreset p, float customLufs) noexcept
    {
        switch (p)
        {
            case TargetPreset::streaming:  return -14.0f;
            case TargetPreset::appleMusic: return -16.0f;
            case TargetPreset::club:       return -9.0f;
            case TargetPreset::custom:     return std::clamp (customLufs, minTargetLufs, maxTargetLufs);
        }

        return -14.0f;
    }

    struct TargetStatus
    {
        bool  hasLoudness = false;    // false until there is an integrated loudness
        float loudnessOffLu = 0.0f;   // integrated minus target: + = too loud, - = too quiet
        bool  onTarget = false;       // within +-onTargetToleranceLu
        bool  hasTruePeak = false;
        float truePeakOverDb = 0.0f;  // true peak minus ceiling: + = over the ceiling
        bool  overCeiling = false;
    };

    inline TargetStatus checkTarget (float integratedLufs, float truePeakMaxDbtp,
                                     float targetLufs, float ceilingDbtp) noexcept
    {
        TargetStatus s;
        s.hasLoudness = integratedLufs > -69.95f;

        if (s.hasLoudness)
        {
            s.loudnessOffLu = integratedLufs - targetLufs;
            s.onTarget = std::abs (s.loudnessOffLu) <= onTargetToleranceLu;
        }

        s.hasTruePeak = truePeakMaxDbtp > -99.5f;

        if (s.hasTruePeak)
        {
            s.truePeakOverDb = truePeakMaxDbtp - ceilingDbtp;
            s.overCeiling = s.truePeakOverDb > 0.0f;
        }

        return s;
    }

    //==============================================================================
    // Coverage check
    //
    // Loudness values become energies (10^(LUFS/10)); the energies of tracks that
    // don't share material roughly add up to the energy of the mix. Whatever the
    // reporting tracks can't explain is "unaccounted for". Approximate: shared
    // sounds (the same part on two tracks) add up to more, opposite phase to less,
    // and effects on the master change the total.
    constexpr float coverageMinMasterLufs = -50.0f;   // below this, don't judge
    constexpr float coverageWarnFraction  = 0.25f;    // warn when this much is unaccounted for

    struct TrackContribution
    {
        float shortTermLufs = -100.0f;
        bool  isBus = false;     // submix/folder track: already contains other tracks
        bool  active = true;     // false when stale, bypassed or getting no audio
    };

    struct Coverage
    {
        bool  valid = false;          // false when the mix is (nearly) silent
        float unaccounted = 0.0f;     // 0..1: share of the mix's energy not explained by the tracks
        int   tracksCounted = 0;
        int   busesLeftOut = 0;
    };

    inline double lufsToEnergy (float lufs) noexcept
    {
        return lufs > -99.5f ? std::pow (10.0, (double) lufs / 10.0) : 0.0;
    }

    template <typename Iterator>
    Coverage computeCoverage (float masterShortTermLufs, Iterator first, Iterator last) noexcept
    {
        Coverage c;
        double sum = 0.0;

        for (auto it = first; it != last; ++it)
        {
            const TrackContribution& t = *it;

            if (t.isBus)        { ++c.busesLeftOut; continue; }   // avoid counting the same audio twice
            if (! t.active)     continue;

            sum += lufsToEnergy (t.shortTermLufs);
            ++c.tracksCounted;
        }

        if (masterShortTermLufs < coverageMinMasterLufs)
            return c;

        c.valid = true;
        c.unaccounted = (float) std::clamp (1.0 - sum / lufsToEnergy (masterShortTermLufs), 0.0, 1.0);
        return c;
    }

    inline bool shouldWarnAboutCoverage (const Coverage& c) noexcept
    {
        return c.valid && c.unaccounted >= coverageWarnFraction;
    }
}
