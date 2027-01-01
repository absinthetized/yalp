// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 yalp authors
//
// chain.h — M1 DSP chain: Global Gain + Side Trim → Peak limiter → final
// clamp → meters (TS §3.1, §3.6, §3.7, §3.8).
//
// RED stub for M1 C6: API only; the real stage wiring, C_lim clamp and
// meter integration land in C7.

#pragma once

#include "constants.h"

#include <vector>

namespace tryhard::dsp
{
// Plain per-block parameter snapshot read from the atomic APVTS values.
// Fields not used by the M1 DSP stages (wsSteepnessPercent, clipEnable,
// truePeak) still travel in the snapshot so M1 wiring tests can prove
// they leave the audio unchanged until their milestones.
struct ParamSnapshot
{
    double globalGainDb = 0.0;
    double sideTrimDb = 0.0;
    double wsSteepnessPercent = 0.0;
    bool clipEnable = false;
    bool truePeak = false; // lim_mode: false Peak, true True Peak (M1 Peak path)
    double limCeilingDb = kDefaultCeilingDb;
    double limReleaseMs = kDefaultReleaseMs;
    int limCharacter = kDefaultCharacterIndex;
    double limLinkPercent = kDefaultLinkPercent;
};

class Chain
{
public:
    struct Config
    {
        double sampleRate = 48000.0;
        int numChannels = 2;
        int maxBlockSamples = 512;
    };

    // Allocates the stage scratch for the config and clears state.
    void prepare (const Config& config);

    // Snaps stage smoothers to the snapshot targets, clears rings/envelopes
    // and meter state (prepare/state-load path).
    void reset (const ParamSnapshot& snapshot) noexcept;

    // Processes `numSamples` in place, splitting into sub-blocks of at most
    // maxBlockSamples. Updates targets from the snapshot at block entry.
    void process (float* const* channels,
                  int numChannels,
                  int numSamples,
                  const ParamSnapshot& snapshot) noexcept;

    int latencySamples() const noexcept { return 0; }
    float gainReductionDb() const noexcept { return 0.0f; }
    float outputPeakBarDb() const noexcept { return -60.0f; }
    float outputPeakHoldDb() const noexcept { return -60.0f; }
    void requestOutputHoldReset() noexcept {}

private:
    int maxBlockSamples_ = 1;
};
}
