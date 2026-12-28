// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 yalp authors
//
// tests/dsp/limiter_test.cpp — TryHard M1 C4 RED assertions for the Peak
// limiter (TS §3.6, m1-plan "tryhard.limiter").
//
// Owner-reviewed assertions:
//   L1. Lookahead latency L = max(1, lround(0.0015*fs)) at
//       44.1/48/96/192 kHz, mono/stereo; a below-ceiling impulse appears
//       exactly at p + L, nothing before, bit-exact.
//   L2. Ceiling 0/-0.5/-1/-3 dBFS holds on every sample for impulses, DC,
//       sines, square, deterministic noise, ramps and +24 dBFS extremes;
//       steady DC/sine peaks sit at the ceiling; output finite.
//   L3. Unity below ceiling is bit-exact delayed by L and reports worst
//       gain 1.0 (DC, sine, noise, silence, impulse; mono/stereo).
//   L4. Preview attack is linear in dB: DC 0.25 with one 2.0 impulse
//       delivers (k/L)*R at p+k for k=1..L (0 dB before p), exact R at
//       k=L, constant slope R/L; repeated at -3 dBFS; two overlapping
//       impulses follow the max of their ramps; ceiling respected.
//   L5. Release and Character: D(t)=D0*exp(-(t/(R_s*fr))^p) for
//       p=1/1.25/1.5/2 over 0..3R, 63.2 % at t=R for every Character,
//       shape ordering at 0.5R and 2R, R=10/1000 ms endpoints, smaller R
//       recovers faster, release starts after the peak output sample.
//   L6. Release-time change mid-release keeps the anchor and follows the
//       literal smoothed formula (reference comparison); the upward
//       bounce on raising Release is accepted; ceiling holds.
//   L7. Character change mid-release restarts from the current reduction
//       (continuous, no step) and follows the new p curve; both
//       directions continuous; ceiling holds.
//   L8. Link: 0 % independent (R bit-exact delayed), 100 % shares
//       min gain (ramp and release), 50 % blends own/shared in dB within
//       0.01 dB (ramp and release), dense stereo ceiling holds at
//       0/25/50/75/100 %, mono link-inert bit-identical, 0 -> 100 % step
//       smoothed over 20 ms with no step; worstGainOut equals the
//       applied minimum channel gain.
//   L9. Ceiling change immediate: 0 -> -6 dBFS on a -3 dBFS signal at
//       the very next output sample; raising -3 -> 0 dBFS with a -1 dBFS
//       signal (above the old ceiling) recomputes the stored window and
//       releases from the old reduction.
//  L10. Whole vs odd-chunked processing bit-identical, reset/re-prepare
//       restores initial state bit-identically, all-range stress finite
//       and ceiling-safe for all Characters.
//  L11. Short-release snap: after D falls below 1e-6 dB the reduction is
//       exact 0, worst gain 1.0 and output is bit-exact delayed input.

#include <catch2/catch_test_macros.hpp>

#include "constants.h"
#include "limiter.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <limits>
#include <utility>
#include <vector>

using tryhard::dsp::PeakLimiter;
using tryhard::dsp::kCharacterP;
using tryhard::dsp::kLookaheadMs;
using tryhard::dsp::kNumCharacters;

namespace
{
bool bitEqual (float a, float b) noexcept
{
    return std::bit_cast<std::uint32_t> (a) == std::bit_cast<std::uint32_t> (b);
}

bool closeTo (double actual, double expected, double tolerance)
{
    return std::abs (actual - expected) <= tolerance;
}

struct Lcg
{
    std::uint32_t state;

    std::uint32_t next() noexcept
    {
        state = 1664525u * state + 1013904223u;
        return state;
    }

    double unit() noexcept
    {
        return static_cast<double> (next() >> 8) * (1.0 / 16777216.0);
    }

    double bipolar() noexcept
    {
        return unit() * 2.0 - 1.0;
    }
};

double dbToLinear (double db)
{
    return std::pow (10.0, db / 20.0);
}

int expectedLatency (double sampleRate)
{
    return std::max (1, static_cast<int> (std::lround (kLookaheadMs * 0.001 * sampleRate)));
}

void setupLimiter (PeakLimiter& limiter,
                   double sampleRate,
                   int numChannels,
                   double ceilingDb = 0.0,
                   double releaseMs = 100.0,
                   double linkPercent = 100.0,
                   int character = 2)
{
    limiter.prepare (sampleRate, numChannels);
    limiter.setTargets (ceilingDb, releaseMs, linkPercent, character);
    limiter.reset();
}

// Reduction in dB from an output/incoming ratio (both nonzero in the
// tests that call this helper).
double measuredReduction (float output, float input)
{
    const double ratio
        = std::abs (static_cast<double> (output) / static_cast<double> (input));
    return -20.0 * std::log10 (ratio);
}

// Runs the standard release probe: DC 0.25 with a 2.0 impulse at p=200,
// ceiling 0 dBFS, link 100 %. Returns the processed output plus the
// timing anchors (n0 = peak output index, r0 = release start index).
struct ReleaseRun
{
    double sampleRate = 0.0;
    int latency = 0;
    int peakIndex = 0;
    int releaseStart = 0;
    std::vector<float> output;
};

ReleaseRun runReleaseProbe (double sampleRate,
                            int character,
                            double releaseMs,
                            int extraSamples,
                            int releaseStartOffset = 0)
{
    constexpr int p = 200;
    ReleaseRun run;
    run.sampleRate = sampleRate;
    run.latency = expectedLatency (sampleRate);
    run.peakIndex = p + run.latency;
    run.releaseStart = run.peakIndex + 1;

    const int total = run.releaseStart + releaseStartOffset + extraSamples;
    std::vector<float> input (total, 0.25f);
    input[p] = 2.0f;

    PeakLimiter limiter;
    setupLimiter (limiter, sampleRate, 1, 0.0, releaseMs, 100.0, character);
    run.output = input;
    float* channels[1] { run.output.data() };
    limiter.process (channels, 1, total);
    return run;
}

double releaseReduction (const ReleaseRun& run, int t)
{
    const int index = run.releaseStart + t;
    return measuredReduction (run.output[index], 0.25f);
}

void makeDenseStereo (int n,
                      std::vector<float>& left,
                      std::vector<float>& right,
                      double amplitude,
                      std::uint32_t seed)
{
    left.resize (n);
    right.resize (n);
    Lcg leftRng { seed };
    Lcg rightRng { seed ^ 0x9e3779b9u };
    for (int i = 0; i < n; ++i)
    {
        left[i] = static_cast<float> (leftRng.bipolar() * amplitude);
        right[i] = static_cast<float> (rightRng.bipolar() * amplitude);
    }
}

void processChunks (PeakLimiter& limiter,
                    std::vector<float>& left,
                    std::vector<float>& right,
                    std::vector<float>& worst)
{
    const int n = static_cast<int> (left.size());
    const int pattern[] { 1, 2, 3, 7, 13, 31, 64, 127 };
    int pos = 0;
    int index = 0;
    while (pos < n)
    {
        const int chunk = std::min (pattern[index++ % 8], n - pos);
        float* channels[2] { left.data() + pos, right.data() + pos };
        limiter.process (channels, 2, chunk, worst.data() + pos);
        pos += chunk;
    }
}
}

TEST_CASE ("limiter: lookahead latency and delayed impulse", "[limiter]")
{
    CHECK (kLookaheadMs == 1.5);
    for (const double sampleRate : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        const int expected = expectedLatency (sampleRate);
        for (const int channels : { 1, 2 })
        {
            PeakLimiter limiter;
            limiter.prepare (sampleRate, channels);
            CHECK (limiter.latencySamples() == expected);
        }
        CHECK (PeakLimiter::latencyForSampleRate (sampleRate) == expected);
    }
    CHECK (expectedLatency (44100.0) == 66);
    CHECK (expectedLatency (48000.0) == 72);
    CHECK (expectedLatency (96000.0) == 144);
    CHECK (expectedLatency (192000.0) == 288);

    // The formula clamps to at least one sample at very low rates.
    for (const double lowRate : { 0.0, 100.0, 320.0 })
        CHECK (PeakLimiter::latencyForSampleRate (lowRate) == 1);

    constexpr double sampleRate = 48000.0;
    const int latency = expectedLatency (sampleRate);
    constexpr int p = 37;
    const int n = p + latency + 64;
    std::vector<float> input (n, 0.0f);
    input[p] = 0.5f;

    PeakLimiter limiter;
    setupLimiter (limiter, sampleRate, 1);
    std::vector<float> output = input;
    float* channels[1] { output.data() };
    limiter.process (channels, 1, n);

    for (int i = 0; i < n; ++i)
    {
        const float expected = (i >= latency) ? input[i - latency] : 0.0f;
        CHECK (bitEqual (output[i], expected));
    }


    // Stereo uses the same lookahead on both channels.
    std::vector<float> left (n, 0.0f);
    std::vector<float> right (n, 0.0f);
    left[p] = 0.5f;
    right[p] = -0.25f;
    PeakLimiter stereo;
    setupLimiter (stereo, sampleRate, 2);
    float* stereoChannels[2] { left.data(), right.data() };
    stereo.process (stereoChannels, 2, n);
    for (int i = 0; i < n; ++i)
    {
        const float expectedL = (i >= latency) ? ((i - latency == p) ? 0.5f : 0.0f) : 0.0f;
        const float expectedR = (i >= latency) ? ((i - latency == p) ? -0.25f : 0.0f) : 0.0f;
        CHECK (bitEqual (left[i], expectedL));
        CHECK (bitEqual (right[i], expectedR));
    }
}

TEST_CASE ("limiter: ceiling holds for dense signals at all ceilings", "[limiter]")
{
    constexpr double sampleRate = 48000.0;
    constexpr int n = 2048;
    constexpr int signalCount = 8;

    for (const double ceilingDb : { 0.0, -0.5, -1.0, -3.0 })
    {
        const double ceilingLinear = dbToLinear (ceilingDb);
        const float ceilingFloat = static_cast<float> (ceilingLinear);

        for (const int channels : { 1, 2 })
        {
            for (int signal = 0; signal < signalCount; ++signal)
            {
                std::vector<float> left (n, 0.0f);
                std::vector<float> right (n, 0.0f);
                Lcg noiseL { 0x1234abcdU + static_cast<std::uint32_t> (signal) };
                Lcg noiseR { 0x8765dcbaU + static_cast<std::uint32_t> (signal) };
                for (int i = 0; i < n; ++i)
                {
                    double l = 0.0;
                    double r = 0.0;
                    switch (signal)
                    {
                    case 0: // dense impulses
                        if (i == 100) l = 4.0;
                        if (i == 115) l = -3.0;
                        if (i == 130) l = 2.5;
                        r = (i == 100) ? -4.0 : ((i == 145) ? 3.0 : 0.0);
                        break;
                    case 1: // DC step
                        if (i >= 64)
                        {
                            l = 2.0;
                            r = -1.5;
                        }
                        break;
                    case 2: // 997 Hz sine
                        l = 2.0
                            * std::sin (2.0 * 3.14159265358979323846
                                        * 997.0 * i / sampleRate);
                        r = 3.0
                            * std::sin (2.0 * 3.14159265358979323846
                                        * 997.0 * i / sampleRate + 0.7);
                        break;
                    case 3: // fs/4 sine
                        l = 3.0
                            * std::cos (2.0 * 3.14159265358979323846 * 0.25 * i);
                        r = -2.5
                            * std::sin (2.0 * 3.14159265358979323846 * 0.25 * i);
                        break;
                    case 4: // square
                        l = ((i / 17) % 2 == 0) ? 2.0 : -2.0;
                        r = ((i / 23) % 2 == 0) ? -3.0 : 3.0;
                        break;
                    case 5: // deterministic noise
                        l = noiseL.bipolar() * 4.0;
                        r = noiseR.bipolar() * 4.0;
                        break;
                    case 6: // ramp
                        l = -4.0 + 8.0 * static_cast<double> (i) / (n - 1);
                        r = 4.0 - 8.0 * static_cast<double> (i) / (n - 1);
                        break;
                    default: // +24 dBFS extremes
                        l = ((i % 2) == 0) ? 15.848931924611133 : -15.848931924611133;
                        r = ((i % 2) == 0) ? -15.848931924611133 : 15.848931924611133;
                        break;
                    }
                    left[i] = static_cast<float> (l);
                    right[i] = static_cast<float> (r);
                }

                PeakLimiter limiter;
                setupLimiter (limiter, sampleRate, channels, ceilingDb);
                std::vector<float> worst (n, 0.0f);
                if (channels == 1)
                {
                    float* channelPtrs[1] { left.data() };
                    limiter.process (channelPtrs, 1, n, worst.data());
                    for (int i = 0; i < n; ++i)
                    {
                        CHECK (std::isfinite (left[i]));
                        CHECK (std::abs (left[i]) <= ceilingFloat);
                        CHECK (std::isfinite (worst[i]));
                    }
                }
                else
                {
                    float* channelPtrs[2] { left.data(), right.data() };
                    limiter.process (channelPtrs, 2, n, worst.data());
                    for (int i = 0; i < n; ++i)
                    {
                        CHECK (std::isfinite (left[i]));
                        CHECK (std::isfinite (right[i]));
                        CHECK (std::abs (left[i]) <= ceilingFloat);
                        CHECK (std::abs (right[i]) <= ceilingFloat);
                        CHECK (std::isfinite (worst[i]));
                    }
                }
            }
        }

        // Steady DC and 997 Hz sine peaks sit at the ceiling.
        {
            constexpr int steadyN = 1024;
            std::vector<float> dc (steadyN, 2.0f);
            PeakLimiter limiter;
            setupLimiter (limiter, sampleRate, 1, ceilingDb);
            float* channelPtrs[1] { dc.data() };
            limiter.process (channelPtrs, 1, steadyN);
            for (int i = expectedLatency (sampleRate) + 4; i < steadyN; ++i)
                CHECK (closeTo (std::abs (dc[i]), ceilingLinear, 1.0e-4));
        }
        {
            constexpr int sineN = 4096;
            std::vector<float> sine (sineN);
            for (int i = 0; i < sineN; ++i)
                sine[i] = static_cast<float> (
                    2.0
                    * std::sin (2.0 * 3.14159265358979323846 * 997.0 * i
                                / sampleRate));
            PeakLimiter limiter;
            setupLimiter (limiter, sampleRate, 1, ceilingDb);
            float* channelPtrs[1] { sine.data() };
            limiter.process (channelPtrs, 1, sineN);
            float peak = 0.0f;
            for (int i = sineN / 2; i < sineN; ++i)
                peak = std::max (peak, std::abs (sine[i]));
            CHECK (closeTo (peak, ceilingLinear, 1.0e-4));
        }
    }
}

TEST_CASE ("limiter: unity below ceiling is bit-exact delayed", "[limiter]")
{
    constexpr double sampleRate = 48000.0;
    const int latency = expectedLatency (sampleRate);
    const int n = 512;

    for (const double ceilingDb : { 0.0, -3.0 })
    {
        const float safe = static_cast<float> (
            dbToLinear (ceilingDb) * dbToLinear (-0.1));
        std::vector<std::vector<float>> signals;
        {
            std::vector<float> dc (n, safe);
            signals.push_back (std::move (dc));
        }
        {
            std::vector<float> sine (n);
            for (int i = 0; i < n; ++i)
                sine[i] = static_cast<float> (
                    safe
                    * std::sin (2.0 * 3.14159265358979323846 * 997.0 * i
                                / sampleRate));
            signals.push_back (std::move (sine));
        }
        {
            std::vector<float> noise (n);
            Lcg rng { 0x55aa1234u };
            for (int i = 0; i < n; ++i)
                noise[i] = static_cast<float> (rng.bipolar() * safe);
            signals.push_back (std::move (noise));
        }
        {
            std::vector<float> silence (n, 0.0f);
            signals.push_back (std::move (silence));
        }
        {
            std::vector<float> impulse (n, 0.0f);
            impulse[n / 3] = safe;
            signals.push_back (std::move (impulse));
        }

        for (const auto& input : signals)
        {
            PeakLimiter limiter;
            setupLimiter (limiter, sampleRate, 1, ceilingDb);
            std::vector<float> output = input;
            std::vector<float> worst (n, -1.0f);
            float* channels[1] { output.data() };
            limiter.process (channels, 1, n, worst.data());
            for (int i = 0; i < n; ++i)
            {
                const float expected = (i >= latency) ? input[i - latency] : 0.0f;
                CHECK (bitEqual (output[i], expected));
                CHECK (worst[i] == 1.0f);
            }

            // Stereo: both channels below ceiling pass through bit-exact.
            std::vector<float> left = input;
            std::vector<float> right (n);
            Lcg rng { 0x0f1e2d3cu };
            for (int i = 0; i < n; ++i)
                right[i] = static_cast<float> (rng.bipolar() * safe);
            const std::vector<float> rightInput = right;
            PeakLimiter stereo;
            setupLimiter (stereo, sampleRate, 2, ceilingDb);
            std::vector<float> stereoWorst (n, -1.0f);
            float* stereoChannels[2] { left.data(), right.data() };
            stereo.process (stereoChannels, 2, n, stereoWorst.data());
            for (int i = 0; i < n; ++i)
            {
                const float expectedL = (i >= latency) ? input[i - latency] : 0.0f;
                const float expectedR
                    = (i >= latency) ? rightInput[i - latency] : 0.0f;
                CHECK (bitEqual (left[i], expectedL));
                CHECK (bitEqual (right[i], expectedR));
                CHECK (stereoWorst[i] == 1.0f);
            }
        }
    }
}

TEST_CASE ("limiter: preview attack ramps linearly in dB and lands exactly", "[limiter]")
{
    constexpr double sampleRate = 48000.0;
    const int latency = expectedLatency (sampleRate);
    constexpr int p = 200;
    const int n = p + 2 * latency + 32;

    for (const double ceilingDb : { 0.0, -3.0 })
    {
        const double ceilingLinear = dbToLinear (ceilingDb);
        const double required = 20.0 * std::log10 (2.0 / ceilingLinear);
        std::vector<float> input (n, 0.25f);
        input[p] = 2.0f;

        PeakLimiter limiter;
        setupLimiter (limiter, sampleRate, 1, ceilingDb);
        std::vector<float> output = input;
        std::vector<float> worst (n, 0.0f);
        float* channels[1] { output.data() };
        limiter.process (channels, 1, n, worst.data());

        // Before the preview begins (and at p itself, ramp weight 0), the
        // below-ceiling DC emerges bit-exact delayed.
        for (int index = latency; index <= p; ++index)
        {
            CHECK (bitEqual (output[index], input[index - latency]));
            CHECK (worst[index] == 1.0f);
        }

        std::vector<double> reductionAtStep (latency + 1, 0.0);
        for (int k = 1; k <= latency; ++k)
        {
            const int index = p + k;
            const float delayedInput = (index >= latency) ? input[index - latency] : 0.0f;
            const double measured = measuredReduction (output[index], delayedInput);
            const double expected = (static_cast<double> (k) / latency) * required;
            CHECK (closeTo (measured, expected, 1.0e-4));
            // worstGainOut reports the applied gain for the GR meter.
            const double appliedGain
                = static_cast<double> (output[index])
                  / static_cast<double> (delayedInput);
            CHECK (closeTo (worst[index], appliedGain, 1.0e-5));
            reductionAtStep[k] = measured;
        }
        CHECK (reductionAtStep[1] > 0.0);
        CHECK (closeTo (reductionAtStep[latency],
                        reductionAtStep[latency - 1] + required / latency,
                        1.0e-4));
        CHECK (closeTo (reductionAtStep[latency], required, 1.0e-4));
        CHECK (std::abs (output[p + latency]) <= static_cast<float> (ceilingLinear));
    }

    // Two overlapping impulses of different depths: the envelope is the
    // max of their preview ramps.
    {
        constexpr int second = 20;
        std::vector<float> input (n, 0.25f);
        input[p] = 1.5f;
        input[p + second] = 3.0f;
        const double required1 = 20.0 * std::log10 (1.5);
        const double required2 = 20.0 * std::log10 (3.0);

        PeakLimiter limiter;
        setupLimiter (limiter, sampleRate, 1, 0.0);
        std::vector<float> output = input;
        float* channels[1] { output.data() };
        limiter.process (channels, 1, n);

        // The second impulse is deeper, so its ramp dominates the first
        // one's deadline and keeps the envelope on the max of the ramps
        // through the second deadline.
        for (int k = 0; k <= second + latency; ++k)
        {
            const int index = p + k;
            const float delayedInput = input[index - latency];
            const double measured = measuredReduction (output[index], delayedInput);
            double expected = 0.0;
            if (k <= latency)
                expected = std::max (expected,
                                     (static_cast<double> (k) / latency) * required1);
            const int m2 = k - second;
            if (m2 >= 0 && m2 <= latency)
                expected = std::max (expected,
                                     (static_cast<double> (m2) / latency) * required2);
            CHECK (closeTo (measured, expected, 1.0e-4));
        }
        for (int i = 0; i < n; ++i)
            CHECK (std::abs (output[i]) <= 1.0f);
    }
}

TEST_CASE ("limiter: release curve and Character geometry", "[limiter]")
{
    // Pin the geometry table itself, not just self-consistency with it.
    CHECK (kNumCharacters == 4);
    CHECK (kCharacterP[0] == 1.0);
    CHECK (kCharacterP[1] == 1.25);
    CHECK (kCharacterP[2] == 1.5);
    CHECK (kCharacterP[3] == 2.0);

    constexpr double sampleRate = 48000.0;
    constexpr double releaseMs = 100.0;
    const double releaseSeconds = releaseMs * 0.001;
    const int releaseSamples = static_cast<int> (releaseSeconds * sampleRate);
    const double d0 = 20.0 * std::log10 (2.0);
    const int extra = 3 * releaseSamples + 4;

    double halfRelease[4] {};
    double twoReleases[4] {};

    for (int character = 0; character < 4; ++character)
    {
        const ReleaseRun run
            = runReleaseProbe (sampleRate, character, releaseMs, extra);
        CHECK (closeTo (measuredReduction (run.output[run.peakIndex], 2.0f),
                        d0, 1.0e-4));

        double maxError = 0.0;
        for (int t = 0; t <= 3 * releaseSamples; ++t)
        {
            const double expected
                = d0
                  * std::exp (-std::pow (
                      static_cast<double> (t) / (releaseSeconds * sampleRate),
                      kCharacterP[character]));
            const double measured = releaseReduction (run, t);
            maxError = std::max (maxError, std::abs (measured - expected));
        }
        CHECK (maxError < 1.0e-4);

        const double atRelease
            = releaseReduction (run, releaseSamples);
        CHECK (closeTo (atRelease, d0 * std::exp (-1.0), 1.0e-4));
        CHECK (closeTo (releaseReduction (run, 0), d0, 1.0e-4));

        halfRelease[character] = releaseReduction (run, releaseSamples / 2);
        twoReleases[character] = releaseReduction (run, 2 * releaseSamples);
    }

    // Slower onset for larger p at 0.5 R, faster settle at 2 R.
    for (int character = 1; character < 4; ++character)
    {
        CHECK (halfRelease[character] > halfRelease[character - 1]);
        CHECK (twoReleases[character] < twoReleases[character - 1]);
    }
}

TEST_CASE ("limiter: release endpoints and monotonicity in Release time", "[limiter]")
{
    constexpr double sampleRate = 48000.0;
    const double d0 = 20.0 * std::log10 (2.0);

    for (int character = 0; character < 4; ++character)
    {
        for (const double releaseMs : { 10.0, 1000.0 })
        {
            const double releaseSeconds = releaseMs * 0.001;
            const int releaseSamples = static_cast<int> (releaseSeconds * sampleRate);
            const int extra = 3 * releaseSamples + 4;
            const ReleaseRun run
                = runReleaseProbe (sampleRate, character, releaseMs, extra);
            double maxError = 0.0;
            for (int t = 0; t <= 3 * releaseSamples; ++t)
            {
                const double expected
                    = d0
                      * std::exp (-std::pow (
                          static_cast<double> (t) / (releaseSeconds * sampleRate),
                          kCharacterP[character]));
                const double measured = releaseReduction (run, t);
                maxError = std::max (maxError, std::abs (measured - expected));
            }
            CHECK (maxError < 1.0e-4);
            CHECK (closeTo (releaseReduction (run, releaseSamples),
                            d0 * std::exp (-1.0), 1.0e-4));
        }
    }

    // Fixed elapsed time (1000 samples): shorter Release recovers faster.
    double remaining[3] {};
    const double releases[3] { 10.0, 100.0, 1000.0 };
    for (int index = 0; index < 3; ++index)
    {
        const ReleaseRun run
            = runReleaseProbe (sampleRate, 2, releases[index], 1010);
        remaining[index] = releaseReduction (run, 1000);
    }
    CHECK (remaining[0] < remaining[1]);
    CHECK (remaining[1] < remaining[2]);
}

TEST_CASE ("limiter: Release-time change mid-release follows the anchored smoothed formula", "[limiter]")
{
    constexpr double sampleRate = 48000.0;
    const int latency = expectedLatency (sampleRate);
    constexpr int p = 200;
    const int peakIndex = p + latency;
    const int releaseStart = peakIndex + 1;
    const int changeAt = releaseStart + 200;
    const int total = changeAt + 6000 + 104;
    const double shapeP = kCharacterP[2]; // Smooth
    const double oldReleaseS = 0.010;
    const double newReleaseS = 1.000;
    const double anchorD0 = 20.0 * std::log10 (2.0);
    const double smoothA = std::exp (-1.0 / (0.020 * sampleRate));

    std::vector<float> input (total, 0.25f);
    input[p] = 2.0f;
    std::vector<float> output = input;
    std::vector<float> worst (total, 0.0f);

    PeakLimiter limiter;
    setupLimiter (limiter, sampleRate, 1, 0.0, 10.0, 100.0, 2);

    float* firstChannels[1] { output.data() };
    limiter.process (firstChannels, 1, changeAt, worst.data());
    limiter.setTargets (0.0, 1000.0, 100.0, 2);
    float* restChannels[1] { output.data() + changeAt };
    limiter.process (restChannels, 1, total - changeAt, worst.data() + changeAt);

    // Reference of the documented rule: anchored D0 and t, with R_s
    // gliding to the new target with the 20 ms one-pole coefficient.
    // Before the change the old constant value holds.
    auto expectedReductionAt = [&] (int index)
    {
        if (index <= changeAt)
        {
            const int t = index - releaseStart;
            return anchorD0
                   * std::exp (-std::pow (
                       static_cast<double> (t) / (oldReleaseS * sampleRate),
                       shapeP));
        }
        const int elapsed = index - changeAt;
        double releaseS = oldReleaseS;
        for (int i = 0; i <= elapsed; ++i)
            releaseS = newReleaseS + (releaseS - newReleaseS) * smoothA;
        const double t = static_cast<double> (index - releaseStart);
        return anchorD0
               * std::exp (-std::pow (t / (releaseS * sampleRate), shapeP));
    };

    double maxError = 0.0;
    for (int index = releaseStart; index < total; ++index)
    {
        const double expected = expectedReductionAt (index);
        if (expected < 1.0e-4)
            continue;
        const double measured = measuredReduction (output[index], 0.25f);
        maxError = std::max (maxError, std::abs (measured - expected));
    }
    CHECK (maxError < 1.0e-4);

    // Accepted behavior: raising Release mid-release pulls reduction back
    // up toward the anchor over the first few milliseconds of the glide.
    CHECK (measuredReduction (output[changeAt + 100], 0.25f)
           > measuredReduction (output[changeAt], 0.25f));

    for (int index = 0; index < total; ++index)
    {
        CHECK (std::isfinite (output[index]));
        CHECK (std::abs (output[index]) <= 1.0f);
        CHECK (std::isfinite (worst[index]));
    }
}

TEST_CASE ("limiter: reduction snaps to exact unity below 1e-6 dB", "[limiter]")
{
    constexpr double sampleRate = 48000.0;
    const int latency = expectedLatency (sampleRate);
    constexpr int p = 200;
    const int releaseStart = p + latency + 1;
    const double releaseS = 0.010; // 10 ms: fast enough for a short tail
    const double anchorD0 = 20.0 * std::log10 (2.0);
    const double tail = 20.0 * releaseS * sampleRate;
    const int total = releaseStart + static_cast<int> (tail) + 100;

    for (int character = 0; character < 4; ++character)
    {
        const double shapeP = kCharacterP[character];
        std::vector<float> input (total, 0.25f);
        input[p] = 2.0f;
        std::vector<float> output = input;
        std::vector<float> worst (total, 0.0f);

        PeakLimiter limiter;
        setupLimiter (limiter, sampleRate, 1, 0.0, 10.0, 100.0, character);
        float* channels[1] { output.data() };
        limiter.process (channels, 1, total, worst.data());

        CHECK (closeTo (measuredReduction (output[releaseStart], 0.25f),
                        anchorD0, 1.0e-4));

        int predictedSnapT = 0;
        for (int t = 1; t < total; ++t)
        {
            const double d
                = anchorD0
                  * std::exp (-std::pow (
                      static_cast<double> (t) / (releaseS * sampleRate),
                      shapeP));
            if (d < 1.0e-6)
            {
                predictedSnapT = t;
                break;
            }
        }
        REQUIRE (predictedSnapT > 0);

        int firstUnity = -1;
        for (int index = releaseStart; index < total; ++index)
        {
            if (bitEqual (output[index], 0.25f))
            {
                firstUnity = index;
                break;
            }
        }
        REQUIRE (firstUnity >= 0);
        CHECK (std::abs (firstUnity - (releaseStart + predictedSnapT)) <= 2);
        for (int index = releaseStart; index < firstUnity; ++index)
            CHECK (measuredReduction (output[index], 0.25f) > 0.0);

        for (int index = firstUnity; index < total; ++index)
        {
            CHECK (bitEqual (output[index], 0.25f));
            CHECK (worst[index] == 1.0f);
        }
    }
}

TEST_CASE ("limiter: Character change mid-release is continuous", "[limiter]")
{
    constexpr double sampleRate = 48000.0;
    const int latency = expectedLatency (sampleRate);
    constexpr int p = 200;
    const int releaseStart = p + latency + 1;
    const int switchOffset = 500;
    const int switchAt = releaseStart + switchOffset;
    const int total = switchAt + 600;
    const double releaseSamples = 100.0 * 0.001 * sampleRate;

    for (const auto& [fromCharacter, toCharacter] : { std::pair { 0, 3 },
                                                      std::pair { 3, 0 } })
    {
        std::vector<float> input (total, 0.25f);
        input[p] = 2.0f;
        std::vector<float> output = input;

        PeakLimiter limiter;
        setupLimiter (limiter, sampleRate, 1, 0.0, 100.0,
                      100.0, fromCharacter);
        float* firstChannels[1] { output.data() };
        limiter.process (firstChannels, 1, switchAt);

        const double anchor = measuredReduction (output[switchAt - 1], 0.25f);
        limiter.setTargets (0.0, 100.0, 100.0, toCharacter);
        float* restChannels[1] { output.data() + switchAt };
        limiter.process (restChannels, 1, total - switchAt);

        const double switched = measuredReduction (output[switchAt], 0.25f);
        CHECK (std::abs (switched - anchor) <= 1.0e-9);

        const double newP = kCharacterP[toCharacter];
        for (int k = 0; k <= 500; ++k)
        {
            const double expected
                = anchor
                  * std::exp (-std::pow (
                      static_cast<double> (k) / releaseSamples, newP));
            const double measured
                = measuredReduction (output[switchAt + k], 0.25f);
            CHECK (closeTo (measured, expected, 1.0e-4));
        }
        for (const float sample : output)
        {
            CHECK (std::isfinite (sample));
            CHECK (std::abs (sample) <= 1.0f);
        }
    }
}

TEST_CASE ("limiter: stereo link is min gain blended in dB and smoothed", "[limiter]")
{
    constexpr double sampleRate = 48000.0;
    const int latency = expectedLatency (sampleRate);
    constexpr int p = 200;
    const int n = p + latency + 200;
    std::vector<float> inputLeft (n, 0.25f);
    inputLeft[p] = 2.0f;
    std::vector<float> inputRight (n, 0.25f);

    auto runLink = [&] (double linkPercent,
                        std::vector<float>& outLeft,
                        std::vector<float>& outRight,
                        std::vector<float>& worst)
    {
        PeakLimiter limiter;
        setupLimiter (limiter, sampleRate, 2, 0.0, 100.0, linkPercent, 2);
        outLeft = inputLeft;
        outRight = inputRight;
        worst.assign (n, 0.0f);
        float* channels[2] { outLeft.data(), outRight.data() };
        limiter.process (channels, 2, n, worst.data());
    };

    std::vector<float> left0;
    std::vector<float> right0;
    std::vector<float> worst0;
    runLink (0.0, left0, right0, worst0);

    // Link 0 %: right is independent and bit-exact delayed.
    for (int i = 0; i < n; ++i)
    {
        const float expected = (i >= latency) ? inputRight[i - latency] : 0.0f;
        CHECK (bitEqual (right0[i], expected));
        if (i < latency)
            CHECK (worst0[i] == 1.0f);
    }
    const int peakIndex = p + latency;
    const double ownGainLeft
        = static_cast<double> (left0[peakIndex]) / 2.0;
    CHECK (ownGainLeft < 0.99);
    CHECK (std::abs (left0[peakIndex]) <= 1.0f);
    CHECK (closeTo (std::abs (left0[peakIndex]), 1.0, 1.0e-4));

    // worstGainOut is min channel applied gain (link 0 %).
    for (int i = latency; i < n; ++i)
    {
        const double inL = inputLeft[i - latency];
        const double inR = inputRight[i - latency];
        const double gL = static_cast<double> (left0[i]) / inL;
        const double gR = static_cast<double> (right0[i]) / inR;
        CHECK (closeTo (worst0[i], std::min (gL, gR), 1.0e-5));
    }

    // Link 100 %: on every sample (preview ramp, release, steady) both
    // channels get min(g_safe) = the left gain.
    std::vector<float> left100;
    std::vector<float> right100;
    std::vector<float> worst100;
    runLink (100.0, left100, right100, worst100);
    const double gainLeft100
        = static_cast<double> (left100[peakIndex]) / 2.0;
    const double gainRight100
        = static_cast<double> (right100[peakIndex]) / 0.25;
    CHECK (closeTo (gainLeft100, gainRight100, 1.0e-6));
    CHECK (closeTo (gainRight100, ownGainLeft, 1.0e-6));
    CHECK (gainRight100 < 0.99);
    for (int i = 0; i < n; ++i)
    {
        CHECK (std::abs (left100[i]) <= 1.0f);
        CHECK (std::abs (right100[i]) <= 1.0f);
    }
    for (int i = latency; i < n; ++i)
    {
        const double inL = inputLeft[i - latency];
        const double inR = inputRight[i - latency];
        const double gL = static_cast<double> (left100[i]) / inL;
        const double gR = static_cast<double> (right100[i]) / inR;
        const double ownL = static_cast<double> (left0[i]) / inL;
        CHECK (closeTo (gL, gR, 1.0e-6));
        CHECK (closeTo (gR, ownL, 1.0e-6));
        CHECK (closeTo (worst100[i], std::min (gL, gR), 1.0e-5));
    }

    // Link 50 %: effective GR = own + 0.5 * (shared - own) in dB on
    // every sample, including the whole preview ramp and release.
    std::vector<float> left50;
    std::vector<float> right50;
    std::vector<float> worst50;
    runLink (50.0, left50, right50, worst50);
    for (int i = latency; i < n; ++i)
    {
        const double inL = inputLeft[i - latency];
        const double inR = inputRight[i - latency];
        const double ownL = static_cast<double> (left0[i]) / inL;
        const double ownR = static_cast<double> (right0[i]) / inR;
        const double shared = std::min (ownL, ownR);
        const double ownGrL = 20.0 * std::log10 (ownL);
        const double ownGrR = 20.0 * std::log10 (ownR);
        const double sharedGr = 20.0 * std::log10 (shared);
        const double expectedGrL = ownGrL + 0.5 * (sharedGr - ownGrL);
        const double expectedGrR = ownGrR + 0.5 * (sharedGr - ownGrR);
        const double measuredGrL
            = 20.0 * std::log10 (static_cast<double> (left50[i]) / inL);
        const double measuredGrR
            = 20.0 * std::log10 (static_cast<double> (right50[i]) / inR);
        CHECK (closeTo (measuredGrL, expectedGrL, 0.01));
        CHECK (closeTo (measuredGrR, expectedGrR, 0.01));
        const double gL = static_cast<double> (left50[i]) / inL;
        const double gR = static_cast<double> (right50[i]) / inR;
        CHECK (closeTo (worst50[i], std::min (gL, gR), 1.0e-5));
    }

    // Ceiling holds for every link value on dense stereo material.
    {
        std::vector<float> denseLeft;
        std::vector<float> denseRight;
        makeDenseStereo (1000, denseLeft, denseRight, 3.0, 0x11223344u);
        for (const double link : { 0.0, 25.0, 50.0, 75.0, 100.0 })
        {
            PeakLimiter limiter;
            setupLimiter (limiter, sampleRate, 2, 0.0, 100.0, link, 2);
            std::vector<float> outLeft = denseLeft;
            std::vector<float> outRight = denseRight;
            float* channels[2] { outLeft.data(), outRight.data() };
            limiter.process (channels, 2, static_cast<int> (outLeft.size()));
            for (std::size_t i = 0; i < outLeft.size(); ++i)
            {
                CHECK (std::isfinite (outLeft[i]));
                CHECK (std::isfinite (outRight[i]));
                CHECK (std::abs (outLeft[i]) <= 1.0f);
                CHECK (std::abs (outRight[i]) <= 1.0f);
            }
        }
    }

    // Mono: link has no effect, bit-identical output.
    {
        constexpr int monoN = 512;
        std::vector<float> monoInput (monoN, 0.0f);
        Lcg rng { 0xabcdef01u };
        for (int i = 0; i < monoN; ++i)
            monoInput[i] = static_cast<float> (rng.bipolar() * 2.0);
        monoInput[100] = 3.0f;
        std::vector<float> monoWorst0 (monoN);
        std::vector<float> monoWorst100 (monoN);
        std::vector<float> mono0 = monoInput;
        std::vector<float> mono100 = monoInput;
        PeakLimiter lim0;
        setupLimiter (lim0, sampleRate, 1, 0.0, 100.0, 0.0, 2);
        float* channels0[1] { mono0.data() };
        lim0.process (channels0, 1, monoN, monoWorst0.data());
        PeakLimiter lim100;
        setupLimiter (lim100, sampleRate, 1, 0.0, 100.0, 100.0, 2);
        float* channels100[1] { mono100.data() };
        lim100.process (channels100, 1, monoN, monoWorst100.data());
        for (int i = 0; i < monoN; ++i)
        {
            CHECK (bitEqual (mono0[i], mono100[i]));
            CHECK (bitEqual (monoWorst0[i], monoWorst100[i]));
        }
    }

    // Link step 0 -> 100 % is smoothed over 20 ms (no step).
    {
        constexpr int warm = 500;
        constexpr int after = 8000;
        const int total = warm + after;
        std::vector<float> left (total, 2.0f);
        std::vector<float> right (total, 0.25f);
        PeakLimiter limiter;
        setupLimiter (limiter, sampleRate, 2, 0.0, 100.0, 0.0, 2);
        float* firstChannels[2] { left.data(), right.data() };
        limiter.process (firstChannels, 2, warm);

        const double gainLeftBefore = static_cast<double> (left[warm - 1]) / 2.0;
        const double gainRightBefore
            = static_cast<double> (right[warm - 1]) / 0.25;
        CHECK (closeTo (gainRightBefore, 1.0, 1.0e-6));

        limiter.setTargets (0.0, 100.0, 100.0, 2);
        float* restChannels[2] { left.data() + warm, right.data() + warm };
        limiter.process (restChannels, 2, after);

        const double gainRightFirst
            = static_cast<double> (right[warm]) / 0.25;
        CHECK (std::abs (gainRightFirst - gainRightBefore) < 0.002);
        CHECK (gainRightFirst < gainRightBefore);

        double previousGain = gainRightBefore;
        double maxStep = 0.0;
        for (int index = warm; index < total; ++index)
        {
            const double gain = static_cast<double> (right[index]) / 0.25;
            CHECK (std::isfinite (gain));
            CHECK (gain <= previousGain + 1.0e-7);
            maxStep = std::max (maxStep, previousGain - gain);
            CHECK (std::abs (left[index]) <= 1.0f);
            previousGain = gain;
        }
        CHECK (maxStep <= 0.002);

        const double sharedGr = 20.0 * std::log10 (gainLeftBefore);
        auto expectedGrAt = [] (double ell, double shared)
        {
            return ell * shared;
        };
        const double ellOneTau = 1.0 - std::exp (-1.0);
        const double ellFiveTau = 1.0 - std::exp (-5.0);
        const double expectedOne = expectedGrAt (ellOneTau, sharedGr);
        const double expectedFive = expectedGrAt (ellFiveTau, sharedGr);
        const double measuredOne
            = 20.0 * std::log10 (static_cast<double> (right[warm + 959]) / 0.25);
        const double measuredFive
            = 20.0 * std::log10 (static_cast<double> (right[warm + 4799]) / 0.25);
        CHECK (closeTo (measuredOne, expectedOne, 0.05));
        CHECK (closeTo (measuredFive, expectedFive, 0.05));
    }
}

TEST_CASE ("limiter: ceiling change takes effect on the next output sample", "[limiter]")
{
    constexpr double sampleRate = 48000.0;
    const int latency = expectedLatency (sampleRate);
    const float minusThree = static_cast<float> (dbToLinear (-3.0));
    constexpr int n = 800;

    // Ceiling steps 0 -> -6 dBFS with a -3 dBFS DC signal: the stored
    // window is recomputed and the very next emerging sample is limited.
    {
        std::vector<float> input (n, minusThree);
        PeakLimiter limiter;
        setupLimiter (limiter, sampleRate, 1, 0.0, 100.0, 100.0, 2);
        std::vector<float> output = input;
        std::vector<float> worst (n, 0.0f);
        constexpr int warm = 400;
        float* firstChannels[1] { output.data() };
        limiter.process (firstChannels, 1, warm, worst.data());
        for (int i = latency; i < warm; ++i)
            CHECK (bitEqual (output[i], minusThree));

        limiter.setTargets (-6.0, 100.0, 100.0, 2);
        const double newCeiling = dbToLinear (-6.0);
        const float newCeilingFloat = static_cast<float> (newCeiling);
        float* nextChannel[1] { output.data() + warm };
        limiter.process (nextChannel, 1, 1, worst.data() + warm);
        CHECK (std::abs (output[warm]) <= newCeilingFloat);
        CHECK (closeTo (std::abs (output[warm]), newCeiling, 1.0e-4));

        float* restChannels[1] { output.data() + warm + 1 };
        limiter.process (restChannels, 1, n - warm - 1,
                         worst.data() + warm + 1);
        for (int i = warm; i < n; ++i)
        {
            CHECK (std::isfinite (output[i]));
            CHECK (std::abs (output[i]) <= newCeilingFloat);
            CHECK (closeTo (std::abs (output[i]), newCeiling, 1.0e-4));
        }
    }

    // Raising the ceiling -3 -> 0 dBFS with a -1 dBFS DC signal (above
    // the old ceiling): the stored window reductions are recomputed with
    // the new ceiling, so the previous 2 dB reduction releases from the
    // old value instead of staying stuck at 2 dB.
    {
        constexpr double oldCeilingDb = -3.0;
        constexpr double releaseMs = 10.0;
        const double releaseS = releaseMs * 0.001;
        const double shapeP = kCharacterP[2]; // Smooth
        const float minusOne = static_cast<float> (dbToLinear (-1.0));
        const double oldD0 = -1.0 - oldCeilingDb; // 2 dB reduction
        constexpr int warm = 400;
        constexpr int inspect = 4000;
        const int total = warm + inspect;

        std::vector<float> input (total, minusOne);
        PeakLimiter limiter;
        setupLimiter (limiter, sampleRate, 1, oldCeilingDb, releaseMs, 100.0, 2);
        std::vector<float> output = input;
        std::vector<float> worst (total, 0.0f);
        float* firstChannels[1] { output.data() };
        limiter.process (firstChannels, 1, warm, worst.data());
        for (int i = latency; i < warm; ++i)
        {
            CHECK (closeTo (measuredReduction (output[i], minusOne), oldD0,
                            1.0e-4));
            CHECK (closeTo (worst[i], dbToLinear (-oldD0), 1.0e-5));
        }

        limiter.setTargets (0.0, releaseMs, 100.0, 2);
        float* restChannels[1] { output.data() + warm };
        limiter.process (restChannels, 1, inspect, worst.data() + warm);

        // First sample after the raise keeps the old reduction (release
        // starts from the anchor); it does not jump to 0 dB.
        CHECK (closeTo (measuredReduction (output[warm], minusOne), oldD0,
                        1.0e-4));

        int predictedSnapT = inspect + 1;
        for (int t = 1; t < inspect; ++t)
        {
            const double d
                = oldD0
                  * std::exp (-std::pow (
                      static_cast<double> (t) / (releaseS * sampleRate),
                      shapeP));
            if (d < 1.0e-6)
            {
                predictedSnapT = t;
                break;
            }
        }
        REQUIRE (predictedSnapT <= inspect);

        double maxError = 0.0;
        for (int t = 0; t < predictedSnapT; ++t)
        {
            const double expected
                = oldD0
                  * std::exp (-std::pow (
                      static_cast<double> (t) / (releaseS * sampleRate),
                      shapeP));
            if (expected < 1.0e-4)
                continue;
            const double measured
                = measuredReduction (output[warm + t], minusOne);
            maxError = std::max (maxError, std::abs (measured - expected));
            const double appliedGain
                = static_cast<double> (output[warm + t])
                  / static_cast<double> (minusOne);
            CHECK (closeTo (worst[warm + t], appliedGain, 1.0e-5));
        }
        CHECK (maxError < 1.0e-4);

        // The signal rises above the old -3 dBFS ceiling as it releases.
        const int aboveOld = warm + 2 * static_cast<int> (releaseS * sampleRate);
        CHECK (std::abs (output[aboveOld]) > dbToLinear (oldCeilingDb));
        // Eventually reaches exact unity and stays there.
        for (int index = total - 10; index < total; ++index)
        {
            CHECK (bitEqual (output[index], minusOne));
            CHECK (worst[index] == 1.0f);
        }
        for (int index = warm; index < total; ++index)
        {
            CHECK (std::isfinite (output[index]));
            CHECK (std::abs (output[index]) <= 1.0f);
        }
    }
}

TEST_CASE ("limiter: chunk invariance, reset and all-range stress", "[limiter]")
{
    constexpr double sampleRate = 48000.0;
    constexpr int n = 1200;
    std::vector<float> inputLeft;
    std::vector<float> inputRight;
    makeDenseStereo (n, inputLeft, inputRight, 3.0, 0x2468ace0u);
    inputLeft[250] = 12.0f;
    inputRight[251] = -15.0f;

    // Whole buffer vs odd chunked processing, bit-identical.
    std::vector<float> wholeLeft = inputLeft;
    std::vector<float> wholeRight = inputRight;
    std::vector<float> wholeWorst (n, 0.0f);
    PeakLimiter whole;
    setupLimiter (whole, sampleRate, 2, -1.0, 250.0, 50.0, 1);
    float* wholeChannels[2] { wholeLeft.data(), wholeRight.data() };
    whole.process (wholeChannels, 2, n, wholeWorst.data());

    std::vector<float> chunkLeft = inputLeft;
    std::vector<float> chunkRight = inputRight;
    std::vector<float> chunkWorst (n, 0.0f);
    PeakLimiter chunked;
    setupLimiter (chunked, sampleRate, 2, -1.0, 250.0, 50.0, 1);
    processChunks (chunked, chunkLeft, chunkRight, chunkWorst);
    for (int i = 0; i < n; ++i)
    {
        CHECK (bitEqual (wholeLeft[i], chunkLeft[i]));
        CHECK (bitEqual (wholeRight[i], chunkRight[i]));
        CHECK (bitEqual (wholeWorst[i], chunkWorst[i]));
    }

    // reset() clears state and snaps smoothers: same input -> same output.
    {
        std::vector<float> warmLeft = inputLeft;
        std::vector<float> warmRight = inputRight;
        PeakLimiter limiter;
        setupLimiter (limiter, sampleRate, 2, -1.0, 250.0, 50.0, 1);
        float* warmChannels[2] { warmLeft.data(), warmRight.data() };
        limiter.process (warmChannels, 2, n);
        limiter.reset();

        std::vector<float> resetLeft = inputLeft;
        std::vector<float> resetRight = inputRight;
        std::vector<float> resetWorst (n, 0.0f);
        float* resetChannels[2] { resetLeft.data(), resetRight.data() };
        limiter.process (resetChannels, 2, n, resetWorst.data());
        for (int i = 0; i < n; ++i)
        {
            CHECK (bitEqual (resetLeft[i], wholeLeft[i]));
            CHECK (bitEqual (resetRight[i], wholeRight[i]));
            CHECK (bitEqual (resetWorst[i], wholeWorst[i]));
        }
    }

    // prepare() also restores initial state after re-setting targets.
    {
        std::vector<float> warmLeft = inputLeft;
        std::vector<float> warmRight = inputRight;
        PeakLimiter limiter;
        setupLimiter (limiter, sampleRate, 2, -1.0, 250.0, 50.0, 1);
        float* warmChannels[2] { warmLeft.data(), warmRight.data() };
        limiter.process (warmChannels, 2, n);
        limiter.prepare (sampleRate, 2);
        limiter.setTargets (-1.0, 250.0, 50.0, 1);
        limiter.reset();

        std::vector<float> preparedLeft = inputLeft;
        std::vector<float> preparedRight = inputRight;
        std::vector<float> preparedWorst (n, 0.0f);
        float* preparedChannels[2] { preparedLeft.data(), preparedRight.data() };
        limiter.process (preparedChannels, 2, n, preparedWorst.data());
        for (int i = 0; i < n; ++i)
        {
            CHECK (bitEqual (preparedLeft[i], wholeLeft[i]));
            CHECK (bitEqual (preparedRight[i], wholeRight[i]));
            CHECK (bitEqual (preparedWorst[i], wholeWorst[i]));
        }
    }

    // Stress: parameters change every block over their full ranges and
    // all Characters; output stays finite and ceiling-safe.
    {
        constexpr int stressN = 1600;
        constexpr int block = 37;
        std::vector<float> inputL (stressN);
        std::vector<float> inputR (stressN);
        Lcg rngL { 0x13579bdfu };
        Lcg rngR { 0x2468ace0u };
        for (int i = 0; i < stressN; ++i)
        {
            inputL[i] = static_cast<float> (rngL.bipolar() * 10.0);
            inputR[i] = static_cast<float> (rngR.bipolar() * 10.0);
        }
        inputL[200] = 15.848931924611133f;
        inputL[201] = -15.848931924611133f;
        inputR[201] = 15.848931924611133f;
        inputR[202] = -15.848931924611133f;
        inputL[700] = 0.0f;
        inputR[700] = 0.0f;

        std::vector<float> outputL = inputL;
        std::vector<float> outputR = inputR;
        std::vector<float> worst (stressN, 0.0f);
        PeakLimiter limiter;
        limiter.prepare (sampleRate, 2);
        limiter.setTargets (0.0, 100.0, 100.0, 2);
        limiter.reset();

        const double ceilings[3] { 0.0, -1.5, -3.0 };
        const double releases[3] { 10.0, 100.0, 1000.0 };
        const double links[3] { 0.0, 50.0, 100.0 };
        int pos = 0;
        int blockIndex = 0;
        while (pos < stressN)
        {
            const int count = std::min (block, stressN - pos);
            const double ceilingDb = ceilings[blockIndex % 3];
            limiter.setTargets (ceilingDb,
                                releases[(blockIndex / 3) % 3],
                                links[(blockIndex / 9) % 3],
                                blockIndex % 4);
            float* channels[2] { outputL.data() + pos, outputR.data() + pos };
            limiter.process (channels, 2, count, worst.data() + pos);
            const float ceilingFloat
                = static_cast<float> (dbToLinear (ceilingDb));
            for (int i = pos; i < pos + count; ++i)
            {
                CHECK (std::isfinite (outputL[i]));
                CHECK (std::isfinite (outputR[i]));
                CHECK (std::isfinite (worst[i]));
                CHECK (std::abs (outputL[i]) <= ceilingFloat);
                CHECK (std::abs (outputR[i]) <= ceilingFloat);
            }
            pos += count;
            ++blockIndex;
        }
    }
}
