// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 yalp authors
//
// GainStage RED stub for M1 C2: compiles and links, passes audio through
// untouched, but implements none of the Global Gain, Side Trim or
// smoothing contract (C3 GREEN replaces this file's bodies).

#include "gain_stage.h"

#include "constants.h"

namespace tryhard::dsp
{
void GainStage::prepare (double sampleRate) noexcept
{
    gain_.prepare (sampleRate, kSmoothingMs, kGainSnapEps);
    side_.prepare (sampleRate, kSmoothingMs, kGainSnapEps);
    gain_.snapTo (1.0);
    side_.snapTo (1.0);
}

void GainStage::setTargets (double globalGainDb, double sideTrimDb) noexcept
{
    (void) globalGainDb;
    (void) sideTrimDb;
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
    // RED stub: identity pass-through (nothing to do in place).
    (void) channels;
    (void) numChannels;
    (void) numSamples;
}
}
