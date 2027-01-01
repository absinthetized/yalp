// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 yalp authors
//
// chain.cpp — Chain RED stub for M1 C6: compiles and links, leaves audio
// untouched with no latency or metering but implements none of the M1
// signal chain contract (C7 GREEN replaces this file's bodies).

#include "chain.h"

namespace tryhard::dsp
{
void Chain::prepare (const Config& config)
{
    maxBlockSamples_ = config.maxBlockSamples > 0 ? config.maxBlockSamples : 1;
}

void Chain::reset (const ParamSnapshot& snapshot) noexcept
{
    (void) snapshot;
}

void Chain::process (float* const* channels,
                     int numChannels,
                     int numSamples,
                     const ParamSnapshot& snapshot) noexcept
{
    (void) channels;
    (void) numChannels;
    (void) numSamples;
    (void) snapshot;
}
}
