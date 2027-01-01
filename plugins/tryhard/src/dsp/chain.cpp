// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 yalp authors
//
// chain.cpp — M1 signal chain wiring (TS §3.1, §3.6, §3.7, §3.8).
//
// Signal order: Global Gain + Side Trim → Peak limiter (lookahead L) →
// final clamp at C_lim → meter detectors on the final post-clamp output.

#include "chain.h"

#include <algorithm>
#include <cmath>

namespace tryhard::dsp
{
void Chain::prepare (const Config& config)
{
    const double sampleRate = config.sampleRate > 0.0 ? config.sampleRate : 48000.0;
    numChannels_ = std::clamp (config.numChannels, 1, 2);
    maxBlockSamples_ = config.maxBlockSamples > 0 ? config.maxBlockSamples : 1;

    worstGain_.assign (static_cast<std::size_t> (maxBlockSamples_), 1.0f);

    gainStage_.prepare (sampleRate);
    limiter_.prepare (sampleRate, numChannels_);
    meters_.prepare (sampleRate, numChannels_);
    truePeakMode_ = false;
}

void Chain::reset (const ParamSnapshot& snapshot) noexcept
{
    // Snap the gain/side targets first, then clear the stage state. The
    // limiter gets its targets before reset() so its Release/Link smoothers
    // snap to the loaded values and its rings/envelopes clear.
    gainStage_.setTargets (snapshot.globalGainDb, snapshot.sideTrimDb);
    gainStage_.reset();

    limiter_.setTargets (snapshot.limCeilingDb,
                         snapshot.limReleaseMs,
                         snapshot.limLinkPercent,
                         snapshot.limCharacter);
    limiter_.reset();

    meters_.reset();
    truePeakMode_ = snapshot.truePeak;
}

void Chain::process (float* const* channels,
                     int numChannels,
                     int numSamples,
                     const ParamSnapshot& snapshot) noexcept
{
    if (channels == nullptr || numSamples <= 0 || numChannels <= 0
        || maxBlockSamples_ <= 0)
        return;

    const int channelCount = std::min (numChannels, numChannels_);
    if (channelCount <= 0)
        return;

    // Targets update once at host-block entry; sub-blocks below share them,
    // so splitting is bit-identical to host-sized processing at the same
    // block size (TS §3.1).
    gainStage_.setTargets (snapshot.globalGainDb, snapshot.sideTrimDb);
    limiter_.setTargets (snapshot.limCeilingDb,
                         snapshot.limReleaseMs,
                         snapshot.limLinkPercent,
                         snapshot.limCharacter);

    // lim_mode is persistent but inert in M1 (True Peak processes as Peak
    // until M4); switching it still clears the output-peak hold.
    const bool modeChanged = snapshot.truePeak != truePeakMode_;
    truePeakMode_ = snapshot.truePeak;

    const float ceilingLinear
        = static_cast<float> (std::pow (10.0, snapshot.limCeilingDb / 20.0));

    float* blockChannels[2] { nullptr, nullptr };
    for (int offset = 0; offset < numSamples; offset += maxBlockSamples_)
    {
        const int chunk = std::min (maxBlockSamples_, numSamples - offset);
        for (int channel = 0; channel < channelCount; ++channel)
            blockChannels[channel] = channels[channel] + offset;

        gainStage_.process (blockChannels, channelCount, chunk);

        limiter_.process (blockChannels,
                          channelCount,
                          chunk,
                          worstGain_.data());

        // Final safety clamp at C_lim for every sample (TS §3.4/§3.6).
        // The limiter already clamps around the same ceiling; this guard
        // makes the chain contract hold even at the boundary.
        for (int channel = 0; channel < channelCount; ++channel)
        {
            float* samples = blockChannels[channel];
            for (int i = 0; i < chunk; ++i)
                samples[i] = std::clamp (samples[i],
                                         -ceilingLinear,
                                         ceilingLinear);
        }

        // Meters inspect the final post-clamp output. A mode-change hold
        // clear applies once, on the first sub-block of the host block.
        meters_.process (blockChannels,
                         channelCount,
                         worstGain_.data(),
                         chunk,
                         offset == 0 && modeChanged);
    }
}
}
