// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 yalp authors
//
// limiter.h — Peak limiter (TS §3.6, FR-18/FR-19).
//
// Chain of operations per sample: write the input into the lookahead ring,
// compute its required reduction in dB, derive the preview envelope from
// the stored ramps, combine that with the dB-domain release envelope, blend
// the per-channel gains for stereo Link, then apply the gain to the sample
// emerging from the ring (delayed by L samples) and clamp to the ceiling.
// All memory is allocated in prepare(); process() does not allocate.

#pragma once

#include "smoother.h"

#include <vector>

namespace tryhard::dsp
{
class PeakLimiter
{
public:
    // Allocates the per-channel lookahead rings for `sampleRate` and
    // `numChannels` (1 = mono, 2 = stereo) and clears all state. No
    // allocation happens in process().
    void prepare (double sampleRate, int numChannels);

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
    double sampleRate_ = 48000.0;
    int numChannels_ = 0;
    int latencySamples_ = 0;

    // Current linear ceiling C_lim and the target values that the two
    // smoothers glide toward (snapped on prepare/reset).
    double ceilingLinear_ = 1.0;
    double targetReleaseS_ = kDefaultReleaseMs * 0.001;
    double targetLink_ = kDefaultLinkPercent * 0.01;
    int characterIndex_ = kDefaultCharacterIndex;
    double characterP_ = kCharacterP[kDefaultCharacterIndex];

    OnePoleSmoother releaseSmoother_;
    OnePoleSmoother linkSmoother_;

    // Ring length is L + 1 so it holds the delayed sample x[n-L] plus the
    // L preview samples that still have a future deadline.
    std::vector<std::vector<float>> inputRing_;
    std::vector<std::vector<double>> reductionRing_;

    // Per-channel envelope state (dB) and release segment state.
    std::vector<double> reduction_;
    std::vector<double> anchorD0_;
    std::vector<long long> releaseStart_;
    std::vector<unsigned char> releaseActive_;

    // Sample counter since prepare/reset; drives the release time t and
    // the ring write position.
    long long frameIndex_ = 0;
};
}
