// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 yalp authors
//
// limiter.cpp — Peak limiter arithmetic (TS §3.6). Plain C++ only; the
// JUCE shell (parameters, meters, final clamp wiring) lives in the plugin.

#include "limiter.h"

#include "constants.h"

#include <algorithm>
#include <cmath>

namespace tryhard::dsp
{
namespace
{
// Required reduction in dB for one input sample magnitude: 0 at or below
// the ceiling, positive above it. The magnitude guard keeps log10 finite
// for silence (TS §3.6).
double requiredReduction (double sample, double ceilingLinear) noexcept
{
    const double magnitude = std::max (std::abs (sample), kMagnitudeGuard);
    const double needed = 20.0 * std::log10 (magnitude / ceilingLinear);
    return needed > 0.0 ? needed : 0.0;
}

// Stereo Link blend in dB: GR_eff = GR_own + ell * (GR_shared - GR_own),
// converted back to a linear gain. Exact fast paths keep link 0 %, link
// 100 % and the channel that already has the shared gain bit-exact.
double blendGain (double own, double shared, double link) noexcept
{
    if (link <= 0.0 || own == shared)
        return own;
    if (link >= 1.0)
        return shared;

    const double ownDb = 20.0 * std::log10 (own);
    const double sharedDb = 20.0 * std::log10 (shared);
    return std::pow (10.0, (ownDb + link * (sharedDb - ownDb)) / 20.0);
}
}

int PeakLimiter::latencyForSampleRate (double sampleRate) noexcept
{
    const long rounded = std::lround (kLookaheadMs * 0.001 * sampleRate);
    return rounded > 1 ? static_cast<int> (rounded) : 1;
}

void PeakLimiter::prepare (double sampleRate, int numChannels)
{
    sampleRate_ = sampleRate > 0.0 ? sampleRate : 48000.0;
    numChannels_ = std::max (1, numChannels);
    latencySamples_ = latencyForSampleRate (sampleRate_);

    const int ringSize = latencySamples_ + 1;
    inputRing_.assign (numChannels_,
                       std::vector<float> (static_cast<std::size_t> (ringSize),
                                           0.0f));
    reductionRing_.assign (numChannels_,
                           std::vector<double> (
                               static_cast<std::size_t> (ringSize), 0.0));
    reduction_.assign (numChannels_, 0.0);
    anchorD0_.assign (numChannels_, 0.0);
    releaseStart_.assign (numChannels_, 0);
    releaseActive_.assign (numChannels_, 0);
    frameIndex_ = 0;

    // Prepare snaps each smoother to its existing target; the targets
    // themselves persist across prepare (a host may call prepare again).
    releaseSmoother_.prepare (sampleRate_, kSmoothingMs, kDefaultSnapEps);
    linkSmoother_.prepare (sampleRate_, kSmoothingMs, kGainSnapEps);
    releaseSmoother_.snapTo (targetReleaseS_);
    linkSmoother_.snapTo (targetLink_);
}

void PeakLimiter::reset() noexcept
{
    for (auto& ring : inputRing_)
        std::fill (ring.begin(), ring.end(), 0.0f);
    for (auto& ring : reductionRing_)
        std::fill (ring.begin(), ring.end(), 0.0);
    std::fill (reduction_.begin(), reduction_.end(), 0.0);
    std::fill (anchorD0_.begin(), anchorD0_.end(), 0.0);
    std::fill (releaseStart_.begin(), releaseStart_.end(), 0);
    std::fill (releaseActive_.begin(), releaseActive_.end(), 0);
    frameIndex_ = 0;
    releaseSmoother_.snapTo (targetReleaseS_);
    linkSmoother_.snapTo (targetLink_);
}

void PeakLimiter::setTargets (double ceilingDb,
                              double releaseMs,
                              double linkPercent,
                              int characterIndex) noexcept
{
    // Ceiling is not smoothed (TS §3.6): C_lim applies immediately. If it
    // changed, every stored sample's required reduction is recomputed so
    // the window reflects the new ceiling rather than stale values.
    // The plugin parameter range is -3..0 dBFS; the DSP takes the value
    // as given so tests and future stages can drive other ceilings.
    const double newCeiling = std::pow (10.0, ceilingDb / 20.0);
    if (newCeiling != ceilingLinear_)
    {
        ceilingLinear_ = newCeiling;
        for (std::size_t channel = 0; channel < reductionRing_.size(); ++channel)
        {
            auto& ring = reductionRing_[channel];
            const auto& input = inputRing_[channel];
            for (std::size_t slot = 0; slot < ring.size(); ++slot)
                ring[slot]
                    = requiredReduction (static_cast<double> (input[slot]),
                                         ceilingLinear_);
        }
    }

    targetReleaseS_ = std::clamp (releaseMs, 10.0, 1000.0) * 0.001;
    releaseSmoother_.setTarget (targetReleaseS_);

    targetLink_ = std::clamp (linkPercent, 0.0, 100.0) * 0.01;
    linkSmoother_.setTarget (targetLink_);

    const int index = std::clamp (characterIndex, 0, kNumCharacters - 1);
    if (index != characterIndex_)
    {
        characterIndex_ = index;
        const double newP = kCharacterP[index];
        if (newP != characterP_)
        {
            // Character change restarts an active release segment from
            // the current reduction, so the value is continuous (TS §3.6).
            for (int channel = 0; channel < numChannels_; ++channel)
            {
                if (releaseActive_[channel] != 0)
                {
                    anchorD0_[channel] = reduction_[channel];
                    releaseStart_[channel] = frameIndex_;
                }
            }
            characterP_ = newP;
        }
    }
}

void PeakLimiter::process (float* const* channels,
                           int numChannels,
                           int numSamples,
                           float* worstGainOut) noexcept
{
    if (channels == nullptr || numSamples <= 0 || numChannels <= 0)
        return;

    numChannels = std::min (numChannels, numChannels_);
    if (numChannels <= 0)
        return;

    const int ringSize = latencySamples_ + 1;
    const int latency = latencySamples_;
    const double inverseLatency = 1.0 / static_cast<double> (latency);
    const float ceilingFloat = static_cast<float> (ceilingLinear_);

    for (int i = 0; i < numSamples; ++i)
    {
        // Parameter smoothers advance once per frame (not per channel):
        // Release time in seconds and Link as a 0..1 fraction.
        const double releaseS = releaseSmoother_.next();
        const double link = linkSmoother_.next();

        const int writePos = static_cast<int> (frameIndex_
                                               % static_cast<long long> (ringSize));

        // Store the incoming sample and its required reduction, then build
        // the preview envelope A from the L ramps currently in the ring.
        double preview[2] { 0.0, 0.0 };
        for (int channel = 0; channel < numChannels; ++channel)
        {
            const float sample = channels[channel][i];
            inputRing_[channel][writePos] = sample;
            reductionRing_[channel][writePos]
                = requiredReduction (static_cast<double> (sample),
                                     ceilingLinear_);

            double envelope = 0.0;
            for (int m = 1; m <= latency; ++m)
            {
                int position = writePos - m;
                if (position < 0)
                    position += ringSize;
                const double ramp = (static_cast<double> (m) * inverseLatency)
                                    * reductionRing_[channel][position];
                if (ramp > envelope)
                    envelope = ramp;
            }
            preview[channel] = envelope;
        }

        // Combine the preview envelope with the dB-domain release curve
        // and snap negligible reduction to exact unity.
        double safeGain[2] { 1.0, 1.0 };
        for (int channel = 0; channel < numChannels; ++channel)
        {
            const double previous = reduction_[channel];
            double current = 0.0;

            if (preview[channel] >= previous)
            {
                // Attack: follow the preview ramps exactly.
                current = preview[channel];
                releaseActive_[channel] = 0;
            }
            else
            {
                if (releaseActive_[channel] == 0)
                {
                    // Release starts at the peak output sample itself
                    // with t = 0, so the next sample holds the anchor.
                    releaseActive_[channel] = 1;
                    anchorD0_[channel] = previous;
                    releaseStart_[channel] = frameIndex_;
                }
                const double t
                    = static_cast<double> (frameIndex_ - releaseStart_[channel]);
                const double scaled = t / (releaseS * sampleRate_);
                const double released
                    = anchorD0_[channel]
                      * std::exp (-std::pow (scaled, characterP_));
                if (preview[channel] >= released)
                {
                    current = preview[channel];
                    releaseActive_[channel] = 0;
                }
                else
                {
                    current = released;
                }
            }

            if (current < 1.0e-6)
            {
                current = 0.0;
                releaseActive_[channel] = 0;
            }

            reduction_[channel] = current;
            safeGain[channel] = (current == 0.0)
                                    ? 1.0
                                    : std::pow (10.0, -current / 20.0);
        }

        // Stereo link blends each channel's gain toward the worse channel
        // gain in dB (TS §3.6). Mono is always independent.
        double effectiveGain[2] { 1.0, 1.0 };
        if (numChannels == 2)
        {
            const double shared = std::min (safeGain[0], safeGain[1]);
            effectiveGain[0] = blendGain (safeGain[0], shared, link);
            effectiveGain[1] = blendGain (safeGain[1], shared, link);
        }
        else
        {
            effectiveGain[0] = safeGain[0];
        }

        double worst = effectiveGain[0];
        for (int channel = 1; channel < numChannels; ++channel)
            worst = std::min (worst, effectiveGain[channel]);
        if (worstGainOut != nullptr)
            worstGainOut[i] = static_cast<float> (worst);

        // The sample emerging now is x[n-L], the oldest entry in the
        // L+1 ring (one slot after the slot just written).
        int readPos = writePos + 1;
        if (readPos >= ringSize)
            readPos = 0;
        for (int channel = 0; channel < numChannels; ++channel)
        {
            const double delayed
                = static_cast<double> (inputRing_[channel][readPos]);
            float output = static_cast<float> (delayed
                                               * effectiveGain[channel]);
            // Safety clamp for float rounding around the exact ceiling.
            output = std::clamp (output, -ceilingFloat, ceilingFloat);
            channels[channel][i] = output;
        }

        ++frameIndex_;
    }
}
}
