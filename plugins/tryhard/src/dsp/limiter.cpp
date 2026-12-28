// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 yalp authors
//
// PeakLimiter RED stub for M1 C4: compiles and links, passes audio through
// untouched with zero latency, but implements none of the lookahead,
// preview-ramp attack, release, link or ceiling contract (C5 GREEN
// replaces this file's bodies).

#include "limiter.h"

namespace tryhard::dsp
{
void PeakLimiter::prepare (double sampleRate, int numChannels) noexcept
{
    // RED stub: no rings allocated and no derived lookahead.
    (void) sampleRate;
    (void) numChannels;
    latencySamples_ = 0;
}

void PeakLimiter::reset() noexcept
{
    // RED stub: no state to clear.
}

void PeakLimiter::setTargets (double ceilingDb,
                              double releaseMs,
                              double linkPercent,
                              int characterIndex) noexcept
{
    (void) ceilingDb;
    (void) releaseMs;
    (void) linkPercent;
    (void) characterIndex;
}

void PeakLimiter::process (float* const* channels,
                           int numChannels,
                           int numSamples,
                           float* worstGainOut) noexcept
{
    // RED stub: identity pass-through at unity worst gain.
    (void) channels;
    (void) numChannels;
    if (worstGainOut != nullptr)
        for (int i = 0; i < numSamples; ++i)
            worstGainOut[i] = 1.0f;
}

int PeakLimiter::latencyForSampleRate (double sampleRate) noexcept
{
    // RED stub: no lookahead latency yet.
    (void) sampleRate;
    return 0;
}
}
