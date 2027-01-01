// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 yalp authors
//
// chain.h — M1 DSP chain: Global Gain + Side Trim → Peak limiter → final
// clamp → meters (TS §3.1, §3.6, §3.7, §3.8).
//
// The chain owns the M1 stages in signal order. Parameters arrive as one
// plain snapshot per host block; the chain splits oversized blocks into
// sub-blocks of at most maxBlockSamples so the processing order is fixed
// and never allocates after prepare().

#pragma once

#include "constants.h"
#include "gain_stage.h"
#include "limiter.h"
#include "meters.h"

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

    int latencySamples() const noexcept { return limiter_.latencySamples(); }
    float gainReductionDb() const noexcept
    {
        return meters_.gainReductionDb();
    }
    float outputPeakBarDb() const noexcept
    {
        return meters_.outputPeakBarDb();
    }
    float outputPeakHoldDb() const noexcept
    {
        return meters_.outputPeakHoldDb();
    }
    void requestOutputHoldReset() noexcept
    {
        meters_.requestOutputHoldReset();
    }

private:
    PeakLimiter limiter_;
    GainStage gainStage_;
    MeterBank meters_;

    int numChannels_ = 0;
    int maxBlockSamples_ = 1;

    // Per-block scratch for the limiter's worst applied gain (GR meter
    // input), sized in prepare() so process() never allocates.
    std::vector<float> worstGain_;

    // Last lim_mode selection seen by the chain; an edge clears the
    // output-peak hold via the meter bank (FR-27).
    bool truePeakMode_ = false;
};
}
