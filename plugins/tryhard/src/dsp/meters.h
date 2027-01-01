// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 yalp authors
//
// meters.h — GR and output-peak meter detectors + lock-free readouts
// (TS §3.8, FR-25/FR-26/FR-27).
//
// The detectors run on the audio thread: instant attack, 300 ms dB-domain
// one-pole release, numeric hold as the maximum post-clamp output peak
// since reset. The UI thread reads only the lock-free atomic snapshots
// published at the end of each block.

#pragma once

#include "constants.h"

#include <atomic>

namespace tryhard::dsp
{
class MeterBank
{
public:
    // Configures detector ballistics for `sampleRate`. Clears all state.
    void prepare (double sampleRate, int numChannels) noexcept;

    // Clears detector state and published readouts (bar/hold floor).
    void reset() noexcept;

    // Processes one block of post-clamp output samples plus the limiter's
    // per-sample worst applied linear gain (min_ch g_eff). The hold-reset
    // request is consumed at block start; `limiterModeChanged` clears the
    // output-peak hold too. Readouts are published at the end of the call.
    void process (float* const* outputChannels,
                  int numChannels,
                  const float* worstGain,
                  int numSamples,
                  bool limiterModeChanged = false) noexcept;

    // UI-thread request: clears the output-peak hold at the next block.
    void requestOutputHoldReset() noexcept;

    float gainReductionDb() const noexcept
    {
        return gainReductionPublished_.load (std::memory_order_relaxed);
    }

    float outputPeakBarDb() const noexcept
    {
        return outputPeakBarPublished_.load (std::memory_order_relaxed);
    }

    float outputPeakHoldDb() const noexcept
    {
        return outputPeakHoldPublished_.load (std::memory_order_relaxed);
    }

private:
    double sampleRate_ = 48000.0;
    int numChannels_ = 1;
    double releaseCoefficient_ = 0.0;

    // Audio-thread detector state (never touched by the UI thread).
    double gainReductionStateDb_ = 0.0;
    double outputPeakBarDb_ = kMeterFloorDb;
    double outputPeakHoldLinear_ = 0.0;

    // Lock-free readout snapshots (TS §3.8).
    std::atomic<float> gainReductionPublished_ { 0.0f };
    std::atomic<float> outputPeakBarPublished_ {
        static_cast<float> (kMeterFloorDb)
    };
    std::atomic<float> outputPeakHoldPublished_ {
        static_cast<float> (kMeterFloorDb)
    };
    std::atomic<bool> outputHoldResetRequested_ { false };
};
}
