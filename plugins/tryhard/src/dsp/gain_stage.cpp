// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 yalp authors
//
// GainStage: Global Gain then Side Trim, both 20 ms smoothed (TS §3.2,
// FR-12..FR-14). The side smoother advances even on a mono bus so that a
// later switch to stereo starts from the tracked trim value; the M/S
// matrix itself is never applied to mono.

#include "gain_stage.h"

#include "constants.h"

#include <cmath>

namespace tryhard::dsp
{
void GainStage::prepare (double sampleRate) noexcept
{
    gain_.prepare (sampleRate, kSmoothingMs, kGainSnapEps);
    side_.prepare (sampleRate, kSmoothingMs, kGainSnapEps);
    // A fresh prepare starts neutral (0 dB / 0 dB); reset(snapshot) in the
    // chain then snaps to the session's targets.
    gain_.snapTo (1.0);
    side_.snapTo (1.0);
}

void GainStage::setTargets (double globalGainDb, double sideTrimDb) noexcept
{
    // Snap near-unity linear targets to exact 1.0: JUCE's parameter
    // conversion can leave a ~1e-8 residue on an exact 0 dB setting, and
    // neutral must be a bit-exact bypass (constants.h kGainSnapEps).
    auto linearTarget
        = [] (double db)
    {
        const double value = std::pow (10.0, db / 20.0);
        return std::abs (value - 1.0) <= kGainSnapEps ? 1.0 : value;
    };

    gain_.setTarget (linearTarget (globalGainDb));
    side_.setTarget (linearTarget (sideTrimDb));
}

void GainStage::reset() noexcept
{
    gain_.snapTo (gain_.target());
    side_.snapTo (side_.target());
}

void GainStage::process (float* const* channels,
                         int numChannels,
                         int numSamples) noexcept
{
    if (channels == nullptr || numChannels <= 0 || numSamples <= 0)
        return;

    if (numChannels == 1)
    {
        float* channel = channels[0];
        for (int i = 0; i < numSamples; ++i)
        {
            const double g = gain_.next();
            // The side smoother keeps tracking its target on mono; the
            // matrix is never applied (FR-13).
            (void) side_.next();

            if (g != 1.0)
                channel[i] = static_cast<float> (
                    static_cast<double> (channel[i]) * g);
        }
        return;
    }

    float* left = channels[0];
    float* right = channels[1];
    for (int i = 0; i < numSamples; ++i)
    {
        const double g = gain_.next();
        const double k = side_.next();

        if (g == 1.0 && k == 1.0)
            continue; // neutral: leave both samples bit-exact

        const double scaledL = static_cast<double> (left[i]) * g;
        const double scaledR = static_cast<double> (right[i]) * g;

        if (k == 1.0)
        {
            left[i] = static_cast<float> (scaledL);
            right[i] = static_cast<float> (scaledR);
            continue;
        }

        // Stereo M/S matrix, double arithmetic: M=(L+R)/2, S=(L-R)/2,
        // L'=M+k*S, R'=M-k*S with k = 10^(sideTrimDb/20).
        const double mid = (scaledL + scaledR) * 0.5;
        const double side = (scaledL - scaledR) * 0.5;
        left[i] = static_cast<float> (mid + k * side);
        right[i] = static_cast<float> (mid - k * side);
    }
}
}
