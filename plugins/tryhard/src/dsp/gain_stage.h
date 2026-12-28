// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 yalp authors
//
// gain_stage.h — Global Gain and Side Trim stage (TS §3.2, FR-12..FR-14).
//
// RED stub for M1 C2: API only; the real smoothing, M/S matrix and mono
// branch land in C3.

#pragma once

#include "smoother.h"

namespace tryhard::dsp
{
class GainStage
{
public:
    // Allocates nothing; prepares the two 20 ms smoothers at `sampleRate`
    // and parks both at neutral (gain 1.0, side scale 1.0). Call setTargets
    // then reset() to start at a session's values.
    void prepare (double sampleRate) noexcept;

    // Updates the smoothing targets from the dB controls: linear global
    // gain g = 10^(globalGainDb/20), side scale k = 10^(sideTrimDb/20).
    void setTargets (double globalGainDb, double sideTrimDb) noexcept;

    // Snaps both smoothers to their current targets (state load/reset).
    void reset() noexcept;

    // In-place processing. `channels` holds `numChannels` pointers (1 =
    // mono bus, 2 = stereo bus), each `numSamples` long. Mono advances the
    // side smoother but never applies the M/S matrix.
    void process (float* const* channels,
                  int numChannels,
                  int numSamples) noexcept;

private:
    OnePoleSmoother gain_;
    OnePoleSmoother side_;
};
}
