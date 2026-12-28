// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 yalp authors
//
// limiter.h — Peak limiter (TS §3.6, FR-18/FR-19).
//
// RED stub for M1 C4: the API is fixed by the owner-reviewed assertions;
// the lookahead rings, preview attack, Character release, stereo link and
// ceiling enforcement land in C5.

#pragma once

namespace tryhard::dsp
{
class PeakLimiter
{
public:
    // Allocates the per-channel lookahead rings for `sampleRate` and
    // `numChannels` (1 = mono, 2 = stereo). No allocation in process().
    void prepare (double sampleRate, int numChannels) noexcept;

    // Clears delay/reduction rings and envelope/release state, and snaps
    // the smoothed Release and Link values to their current targets.
    void reset() noexcept;

    // Updates the block's targets. Ceiling changes are immediate (the
    // stored lookahead window is recomputed from the input ring with the
    // new ceiling); Release time and Link glide over 20 ms; Character is
    // discrete (0..3 = Aggressive/Quick/Smooth/Calm) and restarts an
    // active release segment from the current reduction.
    void setTargets (double ceilingDb,
                     double releaseMs,
                     double linkPercent,
                     int characterIndex) noexcept;

    // In-place processing of `numSamples` frames. `channels` holds
    // `numChannels` pointers. When `worstGainOut` is non-null it receives
    // one value per frame: the worst (minimum) applied linear gain across
    // channels after stereo link, for the GR meter.
    void process (float* const* channels,
                  int numChannels,
                  int numSamples,
                  float* worstGainOut = nullptr) noexcept;

    // Lookahead latency in base-rate samples for the prepared rate.
    int latencySamples() const noexcept { return latencySamples_; }

    // L = max(1, lround(1.5 ms * sampleRate)) (TS §3.6, FR-4).
    static int latencyForSampleRate (double sampleRate) noexcept;

private:
    int latencySamples_ = 0;
};
}
