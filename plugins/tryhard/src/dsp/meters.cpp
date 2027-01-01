// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 yalp authors
//
// meters.cpp — MeterBank RED stub for M1 C6: compiles and links, reports
// silence/unity but implements none of the detector or lock-free
// readout contract (C7 GREEN replaces these bodies).

#include "meters.h"

namespace tryhard::dsp
{
void MeterBank::prepare (double sampleRate, int numChannels) noexcept
{
    sampleRate_ = sampleRate;
    numChannels_ = numChannels;
    (void) sampleRate_;
    (void) numChannels_;
}

void MeterBank::reset() noexcept
{
}

void MeterBank::process (float* const* outputChannels,
                         int numChannels,
                         const float* worstGain,
                         int numSamples,
                         bool limiterModeChanged) noexcept
{
    (void) outputChannels;
    (void) numChannels;
    (void) worstGain;
    (void) numSamples;
    (void) limiterModeChanged;
}

void MeterBank::requestOutputHoldReset() noexcept
{
}

float MeterBank::gainReductionDb() const noexcept
{
    return 0.0f;
}

float MeterBank::outputPeakBarDb() const noexcept
{
    return -60.0f;
}

float MeterBank::outputPeakHoldDb() const noexcept
{
    return -60.0f;
}
}
