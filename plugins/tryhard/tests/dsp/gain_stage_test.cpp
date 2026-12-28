// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 yalp authors
//
// tests/dsp/gain_stage_test.cpp — TryHard M1 C2 RED assertions for the
// Global Gain + Side Trim stage (TS §3.2, m1-plan "tryhard.gain").
//
// Owner-reviewed assertions:
//   G1. Global Gain 0 dB after snap passes finite inputs bit-exact (±0,
//       denormals, ±1, ±16, dense values); ±24 dB endpoints scale by
//       10^(±24/20) within 1e-5; +6 dB uses the 10^(6/20) gain law;
//       dense high-gain input stays finite.
//   G2. Global Gain step 0 -> +24 dB follows the 20 ms one-pole law on
//       the output/input ratio; per-sample gain changes are bounded (no
//       step); rapid automation every sample and every block stays
//       finite with bounded per-sample change.
//   G3. Stereo Side Trim ±3 dB matches M=(L+R)/2, S=(L-R)/2, L'=M+kS,
//       R'=M-kS within 1e-5; mono sum L'+R'=2M; 0 dB (k == 1) is bit-exact
//       for dense mismatched channels and for L == R; 20 ms smoothing law.
//   G4. Mono bus: Side Trim is bit-exact inert at 0 dB global gain; with
//       non-zero Global Gain only the global gain applies; the side
//       smoother still tracks its target on mono, so switching to stereo
//       applies the settled side trim immediately.
//   G5. Whole buffer vs odd chunked blocks is bit-identical.

#include <catch2/catch_test_macros.hpp>

#include "constants.h"
#include "gain_stage.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <limits>
#include <utility>
#include <vector>

using tryhard::dsp::GainStage;
using tryhard::dsp::kSmoothingMs;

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
}

TEST_CASE ("gain: global 0 dB bit-exact, endpoints and dense finite", "[gain]")
{
    constexpr double sampleRate = 48000.0;
    GainStage stage;
    stage.prepare (sampleRate);
    stage.setTargets (0.0, 0.0);
    stage.reset();

    // Dense mono buffer: signed zeros, denormals, endpoints, dense values.
    std::vector<float> mono {
        0.0f,
        -0.0f,
        std::numeric_limits<float>::denorm_min(),
        -std::numeric_limits<float>::denorm_min(),
        1.0e-40f,
        -1.0e-40f,
        1.0f,
        -1.0f,
        16.0f,
        -16.0f,
        1.0e-30f
    };
    Lcg rng { 0x12345678u };
    for (int i = 0; i < 245; ++i)
        mono.push_back (static_cast<float> (rng.bipolar() * 20.0));

    const std::vector<float> monoInput = mono;
    float* monoChannels[1] { mono.data() };
    stage.process (monoChannels, 1, static_cast<int> (mono.size()));
    for (std::size_t i = 0; i < mono.size(); ++i)
        CHECK (bitEqual (mono[i], monoInput[i]));

    // Endpoints (±24 dB) and the +6 dB gain law.
    for (const double db : { -24.0, 6.0, 24.0 })
    {
        stage.setTargets (db, 0.0);
        stage.reset();
        std::vector<float> buffer (8, 1.0f);
        float* channels[1] { buffer.data() };
        stage.process (channels, 1, static_cast<int> (buffer.size()));
        const double expected = dbToLinear (db);
        for (const float sample : buffer)
            CHECK (closeTo (sample, expected, 1.0e-5));
    }

    // Dense input at +24 dB stays finite.
    stage.setTargets (24.0, 0.0);
    stage.reset();
    std::vector<float> loud = monoInput;
    float* loudChannels[1] { loud.data() };
    stage.process (loudChannels, 1, static_cast<int> (loud.size()));
    for (const float sample : loud)
        CHECK (std::isfinite (sample));
}

TEST_CASE ("gain: 20 ms gain smoothing law and rapid automation", "[gain]")
{
    CHECK (kSmoothingMs == 20.0);
    constexpr double sampleRate = 48000.0;
    const double tau = kSmoothingMs * 0.001 * sampleRate; // 960 samples
    const double a = std::exp (-1.0 / tau);
    const double target = dbToLinear (24.0);
    const int n = static_cast<int> (3.0 * tau) + 10;

    GainStage stage;
    stage.prepare (sampleRate);
    stage.setTargets (0.0, 0.0);
    stage.reset();

    std::vector<float> buffer (n, 1.0f);
    float* channels[1] { buffer.data() };
    stage.setTargets (24.0, 0.0);
    stage.process (channels, 1, n);

    const auto expectedAt = [ & ] (int k)
    {
        return target + (1.0 - target) * std::exp (-static_cast<double> (k) / tau);
    };

    for (const int k : { 1, 960, 1920 })
        CHECK (closeTo (buffer[k - 1], expectedAt (k), 1.0e-5));

    // 63.2 % of the step at 20 ms.
    CHECK (closeTo ((buffer[959] - 1.0) / (target - 1.0),
                    1.0 - std::exp (-1.0),
                    1.0e-3));

    // Per-sample gain change bounded by the one-pole first-step size.
    const double maxStep = (target - 1.0) * (1.0 - a);
    double previous = 1.0;
    for (const float sample : buffer)
    {
        const double delta = static_cast<double> (sample) - previous;
        CHECK (delta >= -1.0e-6);
        CHECK (delta <= maxStep + 1.0e-4);
        previous = sample;
    }

    // Rapid automation: a target change every sample over the full range,
    // and a target change every block.
    const double gMax = dbToLinear (24.0);
    const double gMin = dbToLinear (-24.0);
    const double deltaBound = (gMax - gMin) * (1.0 - a) + 1.0e-4;

    GainStage rapid;
    rapid.prepare (sampleRate);
    rapid.setTargets (0.0, 0.0);
    rapid.reset();

    std::vector<float> one (1, 1.0f);
    float* oneChannel[1] { one.data() };
    double prev = 1.0;
    for (int i = 0; i < 2000; ++i)
    {
        const double globalDb = (i % 2 == 0) ? 24.0 : -24.0;
        rapid.setTargets (globalDb, 0.0);
        one[0] = 1.0f;
        rapid.process (oneChannel, 1, 1);
        CHECK (std::isfinite (one[0]));
        CHECK (std::abs (static_cast<double> (one[0]) - prev) <= deltaBound);
        prev = one[0];
    }

    rapid.setTargets (0.0, 0.0);
    rapid.reset();
    constexpr int blockSize = 32;
    std::vector<float> block (blockSize, 1.0f);
    float* blockChannel[1] { block.data() };
    prev = 1.0;
    for (int blockIndex = 0; blockIndex < 200; ++blockIndex)
    {
        const double globalDb = (blockIndex % 2 == 0) ? 24.0 : -24.0;
        rapid.setTargets (globalDb, 0.0);
        std::fill (block.begin(), block.end(), 1.0f);
        rapid.process (blockChannel, 1, blockSize);
        for (const float sample : block)
        {
            CHECK (std::isfinite (sample));
            CHECK (std::abs (static_cast<double> (sample) - prev) <= deltaBound);
            prev = sample;
        }
    }

    // Stereo rapid automation: both global gain and side trim targets jump
    // every sample over their full ranges; input L = +1, R = -1 makes the
    // output a pure side product (±g·k), so both smoothers shape it.
    {
        GainStage stereoRapid;
        stereoRapid.prepare (sampleRate);
        stereoRapid.setTargets (0.0, 0.0);
        stereoRapid.reset();
        std::vector<float> left (1, 1.0f);
        std::vector<float> right (1, -1.0f);
        float* channels[2] { left.data(), right.data() };
        Lcg rng { 0xabcdef01u };
        double prevLeft = 1.0;
        double prevRight = -1.0;
        for (int i = 0; i < 2000; ++i)
        {
            const double globalDb = (i % 2 == 0) ? 24.0 : -24.0;
            const double sideDb = ((rng.next() & 1u) != 0u) ? 3.0 : -3.0;
            stereoRapid.setTargets (globalDb, sideDb);
            left[0] = 1.0f;
            right[0] = -1.0f;
            stereoRapid.process (channels, 2, 1);
            CHECK (std::isfinite (left[0]));
            CHECK (std::isfinite (right[0]));
            CHECK (std::abs (static_cast<double> (left[0]) - prevLeft) <= 0.05);
            CHECK (std::abs (static_cast<double> (right[0]) - prevRight) <= 0.05);
            prevLeft = left[0];
            prevRight = right[0];
        }
    }
}

TEST_CASE ("gain: stereo side trim matrix, endpoints and smoothing", "[gain]")
{
    constexpr double sampleRate = 48000.0;
    constexpr int n = 256;
    Lcg rng { 0x0badf00du };
    std::vector<float> leftInput (n);
    std::vector<float> rightInput (n);
    for (int i = 0; i < n; ++i)
    {
        leftInput[i] = static_cast<float> (rng.bipolar() * 0.9);
        rightInput[i] = static_cast<float> (rng.bipolar() * 0.9);
    }

    GainStage stage;
    stage.prepare (sampleRate);

    for (const double sideDb : { 3.0, -3.0 })
    {
        stage.setTargets (0.0, sideDb);
        stage.reset();
        std::vector<float> left = leftInput;
        std::vector<float> right = rightInput;
        float* channels[2] { left.data(), right.data() };
        stage.process (channels, 2, n);

        const double k = dbToLinear (sideDb);
        for (int i = 0; i < n; ++i)
        {
            const double mid
                = (static_cast<double> (leftInput[i]) + rightInput[i]) * 0.5;
            const double side
                = (static_cast<double> (leftInput[i]) - rightInput[i]) * 0.5;
            const double expectedLeft = mid + k * side;
            const double expectedRight = mid - k * side;
            CHECK (closeTo (left[i], expectedLeft, 1.0e-5));
            CHECK (closeTo (right[i], expectedRight, 1.0e-5));
            CHECK (closeTo (static_cast<double> (left[i]) + right[i],
                            2.0 * mid,
                            2.0e-5));
        }
    }

    // 0 dB side trim (k == 1) bit-exact on dense mismatched channels.
    stage.setTargets (0.0, 0.0);
    stage.reset();
    {
        std::vector<float> left = leftInput;
        std::vector<float> right = rightInput;
        float* channels[2] { left.data(), right.data() };
        stage.process (channels, 2, n);
        for (int i = 0; i < n; ++i)
        {
            CHECK (bitEqual (left[i], leftInput[i]));
            CHECK (bitEqual (right[i], rightInput[i]));
        }
    }

    // Side trim step 0 -> +3 dB follows the 20 ms one-pole law. Use L=0,
    // R=1: R' = 0.5 * (1 + k), so k[n] = 2 * R'[n] - 1.
    stage.setTargets (0.0, 0.0);
    stage.reset();
    const double tau = kSmoothingMs * 0.001 * sampleRate;
    const int m = static_cast<int> (3.0 * tau) + 10;
    std::vector<float> leftZero (m, 0.0f);
    std::vector<float> rightOne (m, 1.0f);
    float* smoothChannels[2] { leftZero.data(), rightOne.data() };
    stage.setTargets (0.0, 3.0);
    stage.process (smoothChannels, 2, m);

    const double kTarget = dbToLinear (3.0);
    const auto expectedK = [ & ] (int sampleIndex)
    {
        return kTarget
             + (1.0 - kTarget) * std::exp (-static_cast<double> (sampleIndex) / tau);
    };
    for (const int k : { 1, 960, 1920 })
    {
        const double expected = expectedK (k);
        const double measured = 2.0 * static_cast<double> (rightOne[k - 1]) - 1.0;
        CHECK (closeTo (measured, expected, 1.0e-5));
        CHECK (closeTo (leftZero[k - 1], 0.5 * (1.0 - expected), 1.0e-5));
    }
}

TEST_CASE ("gain: side trim mono inert and smoother tracks", "[gain]")
{
    constexpr double sampleRate = 48000.0;
    constexpr int n = 128;
    Lcg rng { 0x31415926u };
    std::vector<float> monoInput (n);
    for (int i = 0; i < n; ++i)
        monoInput[i] = static_cast<float> (rng.bipolar() * 0.9);

    // Mono, 0 dB global, +3 dB side trim: bit-exact pass-through.
    {
        GainStage stage;
        stage.prepare (sampleRate);
        stage.setTargets (0.0, 3.0);
        stage.reset();
        std::vector<float> mono = monoInput;
        float* channels[1] { mono.data() };
        stage.process (channels, 1, n);
        for (int i = 0; i < n; ++i)
            CHECK (bitEqual (mono[i], monoInput[i]));
    }

    // Mono, +6 dB global, +3 dB side trim: only global gain applies
    // (bit-identical to the same run with side trim at 0 dB).
    {
        GainStage withSide;
        GainStage noSide;
        withSide.prepare (sampleRate);
        noSide.prepare (sampleRate);
        withSide.setTargets (6.0, 3.0);
        noSide.setTargets (6.0, 0.0);
        withSide.reset();
        noSide.reset();

        std::vector<float> a = monoInput;
        std::vector<float> b = monoInput;
        float* channelsA[1] { a.data() };
        float* channelsB[1] { b.data() };
        withSide.process (channelsA, 1, n);
        noSide.process (channelsB, 1, n);

        const double gain = dbToLinear (6.0);
        for (int i = 0; i < n; ++i)
        {
            CHECK (bitEqual (a[i], b[i]));
            CHECK (closeTo (a[i], static_cast<double> (monoInput[i]) * gain, 1.0e-5));
        }
    }

    // Side smoother advances on a mono bus: settle +3 dB during a long
    // mono run, then switch to stereo and the matrix applies at once.
    {
        GainStage stage;
        stage.prepare (sampleRate);
        stage.setTargets (0.0, 0.0);
        stage.reset();
        stage.setTargets (0.0, 3.0);
        const int warmup = 20000;
        std::vector<float> ones (warmup, 1.0f);
        float* monoChannels[1] { ones.data() };
        stage.process (monoChannels, 1, warmup);

        const std::vector<float> leftIn { 1.0f, 0.5f, -0.25f, 0.3f };
        std::vector<float> left = leftIn;
        std::vector<float> right (leftIn.size(), 0.0f);
        float* stereoChannels[2] { left.data(), right.data() };
        stage.process (stereoChannels, 2, static_cast<int> (left.size()));

        const double k = dbToLinear (3.0);
        for (std::size_t i = 0; i < leftIn.size(); ++i)
        {
            const double mid = static_cast<double> (leftIn[i]) * 0.5;
            const double side = static_cast<double> (leftIn[i]) * 0.5;
            CHECK (closeTo (left[i], mid + k * side, 1.0e-5));
            CHECK (closeTo (right[i], mid - k * side, 1.0e-5));
        }
    }
}

TEST_CASE ("gain: glide settles to exact bit-exact identity", "[gain]")
{
    constexpr double sampleRate = 48000.0;
    // 14000 samples at 48 kHz sits between the 1e-6 snap time (~13258)
    // and the 1e-7 snap time (~15466), so a wrong epsilon cannot pass.
    constexpr int settleSamples = 14000;

    GainStage stage;
    stage.prepare (sampleRate);
    stage.setTargets (6.0, 3.0);
    stage.reset();
    stage.setTargets (0.0, 0.0);

    std::vector<float> warmLeft (settleSamples, 0.25f);
    std::vector<float> warmRight (settleSamples, -0.125f);
    float* warmChannels[2] { warmLeft.data(), warmRight.data() };
    stage.process (warmChannels, 2, settleSamples);

    // Dense stereo input must now pass bit-exact without any reset().
    constexpr int n = 257;
    Lcg rng { 0x2468ace0u };
    std::vector<float> left (n);
    std::vector<float> right (n);
    for (int i = 0; i < n; ++i)
    {
        left[i] = static_cast<float> (rng.bipolar() * 0.9);
        right[i] = static_cast<float> (rng.bipolar() * 0.9);
    }
    const std::vector<float> leftInput = left;
    const std::vector<float> rightInput = right;
    float* channels[2] { left.data(), right.data() };
    stage.process (channels, 2, n);
    for (int i = 0; i < n; ++i)
    {
        CHECK (bitEqual (left[i], leftInput[i]));
        CHECK (bitEqual (right[i], rightInput[i]));
    }
}

TEST_CASE ("gain: smoothing tau derived from sample rate", "[gain]")
{
    CHECK (kSmoothingMs == 20.0);
    for (const double sampleRate : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        const double tau = kSmoothingMs * 0.001 * sampleRate;
        const int tauSamples = static_cast<int> (std::llround (tau));
        const int n = 2 * tauSamples + 10;

        GainStage stage;
        stage.prepare (sampleRate);
        stage.setTargets (0.0, 0.0);
        stage.reset();
        std::vector<float> buffer (n, 1.0f);
        float* channels[1] { buffer.data() };
        stage.setTargets (6.0, 0.0);
        stage.process (channels, 1, n);

        const double target = dbToLinear (6.0);
        for (const int k : { tauSamples, 2 * tauSamples })
        {
            const double expected
                = target
                  + (1.0 - target)
                        * std::exp (-static_cast<double> (k) / tau);
            CHECK (closeTo (buffer[k - 1], expected, 1.0e-5));
        }
    }
}

TEST_CASE ("gain: chunk invariance", "[gain]")
{
    constexpr double sampleRate = 48000.0;
    constexpr int n = 4099;
    Lcg rng { 0x98765432u };
    std::vector<float> leftInput (n);
    std::vector<float> rightInput (n);
    for (int i = 0; i < n; ++i)
    {
        leftInput[i] = static_cast<float> (rng.bipolar() * 0.8);
        rightInput[i] = static_cast<float> (rng.bipolar() * 0.8);
    }

    // Both runs start snapped at (-6 dB, +1.5 dB trim) and immediately glide
    // toward (+12 dB, -3 dB trim) across the whole buffer.
    std::vector<float> wholeLeft = leftInput;
    std::vector<float> wholeRight = rightInput;
    {
        GainStage stage;
        stage.prepare (sampleRate);
        stage.setTargets (-6.0, 1.5);
        stage.reset();
        stage.setTargets (12.0, -3.0);
        float* channels[2] { wholeLeft.data(), wholeRight.data() };
        stage.process (channels, 2, n);
    }

    std::vector<float> chunkLeft = leftInput;
    std::vector<float> chunkRight = rightInput;
    {
        GainStage stage;
        stage.prepare (sampleRate);
        stage.setTargets (-6.0, 1.5);
        stage.reset();
        stage.setTargets (12.0, -3.0);
        static constexpr std::array<int, 10> pattern {
            1, 3, 7, 13, 64, 257, 2, 17, 511, 5
        };
        int position = 0;
        int chunkIndex = 0;
        while (position < n)
        {
            const int remaining = n - position;
            const int wanted = pattern[static_cast<std::size_t> (chunkIndex)
                                       % pattern.size()];
            const int length = (wanted < remaining) ? wanted : remaining;
            float* channels[2] { chunkLeft.data() + position,
                                 chunkRight.data() + position };
            stage.process (channels, 2, length);
            position += length;
            ++chunkIndex;
        }
    }

    for (int i = 0; i < n; ++i)
    {
        CHECK (bitEqual (chunkLeft[i], wholeLeft[i]));
        CHECK (bitEqual (chunkRight[i], wholeRight[i]));
    }

    // The glided tail must actually be processed (not a vacuous identity
    // pass-through): compare the last sample with the 20 ms one-pole law.
    const double tau = kSmoothingMs * 0.001 * sampleRate;
    const double remaining = std::exp (-static_cast<double> (n) / tau);
    const double gLast
        = dbToLinear (12.0) + (dbToLinear (-6.0) - dbToLinear (12.0)) * remaining;
    const double kLast
        = dbToLinear (-3.0) + (dbToLinear (1.5) - dbToLinear (-3.0)) * remaining;
    const double mid
        = (static_cast<double> (leftInput[n - 1]) + rightInput[n - 1]) * 0.5;
    const double side
        = (static_cast<double> (leftInput[n - 1]) - rightInput[n - 1]) * 0.5;
    CHECK (closeTo (wholeLeft[n - 1], gLast * (mid + kLast * side), 1.0e-4));
    CHECK (closeTo (wholeRight[n - 1], gLast * (mid - kLast * side), 1.0e-4));
    CHECK_FALSE (bitEqual (wholeLeft[n - 1], leftInput[n - 1]));
    CHECK_FALSE (bitEqual (wholeRight[n - 1], rightInput[n - 1]));
}
