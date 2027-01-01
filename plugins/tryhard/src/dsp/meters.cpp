// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 yalp authors
//
// meters.cpp — MeterBank detector arithmetic (TS §3.8, FR-25/FR-26/27).

#include "meters.h"

#include <algorithm>
#include <cmath>

namespace tryhard::dsp
{
namespace
{
// Keep the log10 argument finite for silence (TS §3.8).
double meterMagnitude (double magnitude) noexcept
{
    return std::max (magnitude, kMagnitudeGuard);
}
}

void MeterBank::prepare (double sampleRate, int numChannels) noexcept
{
    sampleRate_ = sampleRate > 0.0 ? sampleRate : 48000.0;
    numChannels_ = std::max (1, numChannels);

    // 300 ms one-pole in the dB domain: a = exp(-1 / (tau * fs)).
    const double tauSamples = kMeterReleaseMs * 0.001 * sampleRate_;
    releaseCoefficient_
        = tauSamples > 0.0 ? std::exp (-1.0 / tauSamples) : 0.0;

    reset();
}

void MeterBank::reset() noexcept
{
    gainReductionStateDb_ = 0.0;
    outputPeakBarDb_ = kMeterFloorDb;
    outputPeakHoldLinear_ = 0.0;
    outputHoldResetRequested_.store (false, std::memory_order_relaxed);

    gainReductionPublished_.store (0.0f, std::memory_order_relaxed);
    outputPeakBarPublished_.store (static_cast<float> (kMeterFloorDb),
                                   std::memory_order_relaxed);
    outputPeakHoldPublished_.store (static_cast<float> (kMeterFloorDb),
                                    std::memory_order_relaxed);
}

void MeterBank::process (float* const* outputChannels,
                         int numChannels,
                         const float* worstGain,
                         int numSamples,
                         bool limiterModeChanged) noexcept
{
    if (numSamples < 0)
        numSamples = 0;

    // Reset requests are consumed once at the block boundary, before the
    // new block's samples enter the hold.
    const bool resetHold
        = limiterModeChanged
          || outputHoldResetRequested_.exchange (false,
                                                 std::memory_order_acq_rel);
    if (resetHold)
        outputPeakHoldLinear_ = 0.0;

    const int channels
        = outputChannels != nullptr ? std::min (numChannels, numChannels_) : 0;

    for (int i = 0; i < numSamples; ++i)
    {
        // GR meter: worst-channel applied linear gain (already after
        // stereo link), converted to dB of reduction (>= 0).
        const double gain
            = worstGain != nullptr ? static_cast<double> (worstGain[i]) : 1.0;
        const double gr = std::max (
            0.0, -20.0 * std::log10 (meterMagnitude (gain)));
        if (gr >= gainReductionStateDb_)
            gainReductionStateDb_ = gr;
        else
            gainReductionStateDb_
                = gr + (gainReductionStateDb_ - gr) * releaseCoefficient_;
        if (gainReductionStateDb_ < 1.0e-6)
            gainReductionStateDb_ = 0.0;

        // Output peak: per-sample max over channels of the post-clamp
        // output. The bar attacks instantly and releases toward each
        // sample's own dB peak (per-sample target law, block-size
        // invariant); the numeric hold keeps the linear maximum.
        double peak = 0.0;
        for (int channel = 0; channel < channels; ++channel)
        {
            if (outputChannels[channel] == nullptr)
                continue;
            peak = std::max (
                peak,
                std::abs (static_cast<double> (outputChannels[channel][i])));
        }
        const double sampleDb = 20.0 * std::log10 (meterMagnitude (peak));
        if (sampleDb >= outputPeakBarDb_)
            outputPeakBarDb_ = sampleDb;
        else
            outputPeakBarDb_
                = sampleDb
                  + (outputPeakBarDb_ - sampleDb) * releaseCoefficient_;

        outputPeakHoldLinear_ = std::max (outputPeakHoldLinear_, peak);
    }

    // Publish the block's readouts for the UI thread.
    const double holdDb
        = 20.0 * std::log10 (meterMagnitude (outputPeakHoldLinear_));
    gainReductionPublished_.store (static_cast<float> (gainReductionStateDb_),
                                   std::memory_order_relaxed);
    outputPeakBarPublished_.store (
        static_cast<float> (std::max (kMeterFloorDb, outputPeakBarDb_)),
        std::memory_order_relaxed);
    outputPeakHoldPublished_.store (
        static_cast<float> (std::max (kMeterFloorDb, holdDb)),
        std::memory_order_relaxed);
}

void MeterBank::requestOutputHoldReset() noexcept
{
    outputHoldResetRequested_.store (true, std::memory_order_release);
}
}
