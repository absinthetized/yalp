// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 yalp authors
//
// tests/dsp/chain_test.cpp — TryHard M1 C6 RED assertions for the fixed
// M1 chain Global Gain + Side Trim → Peak limiter → final clamp → meters
// (TS §3.1, §3.6, §3.8, m1-plan "tryhard.chain").
//
// Owner-reviewed assertions:
//   C1. Latency is L = max(1, lround(0.0015*fs)) at 44.1/48/96/192 kHz
//       mono and stereo; a below-ceiling impulse at p emerges exactly at
//       p + L, nothing else nonzero.
//   C2. Ordering: +6 dB into a -3 dBFS ceiling holds the ceiling; stereo
//       Side Trim runs before the limiter (a side boost engages limiting
//       the unboosted signal did not); final output never exceeds
//       (float)C_lim.
//   C3. Default snapshot (0 dB gain/side, 0 dBFS ceiling, 100 ms, Smooth,
//       link 100 %, Peak) passes a below-ceiling signal bit-exact delayed
//       by L and limits an above-ceiling signal at 0 dBFS (mono/stereo).
//   C4. An oversized block (numSamples > maxBlockSamples) is bit-identical
//       to the same input split at maxBlockSamples.
//   C5. reset(snapshot) snaps targets, clears rings/envelopes and meter
//       state; subsequent processing matches a fresh chain bit-identically.
//   C6. Rapid per-block changes of every parameter stay finite and
//       ceiling-safe for every block and are bit-deterministic on repeat.

#include <catch2/catch_test_macros.hpp>

#include "chain.h"
#include "constants.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <utility>
#include <vector>

using tryhard::dsp::Chain;
using tryhard::dsp::ParamSnapshot;
using tryhard::dsp::kLookaheadMs;
using tryhard::dsp::kMeterFloorDb;

namespace
{
bool bitEqual (float a, float b) noexcept
{
    return std::bit_cast<std::uint32_t> (a) == std::bit_cast<std::uint32_t> (b);
}

double dbToLinear (double db)
{
    return std::pow (10.0, db / 20.0);
}

int expectedLatency (double sampleRate)
{
    return std::max (1, static_cast<int> (std::lround (kLookaheadMs * 0.001 * sampleRate)));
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

Chain::Config makeConfig (double sampleRate, int numChannels, int maxBlockSamples)
{
    Chain::Config config;
    config.sampleRate = sampleRate;
    config.numChannels = numChannels;
    config.maxBlockSamples = maxBlockSamples;
    return config;
}

void processWhole (Chain& chain,
                   std::vector<std::vector<float>>& channels,
                   int numChannels,
                   const ParamSnapshot& snapshot)
{
    float* pointers[2] { channels[0].data(),
                         numChannels > 1 ? channels[1].data() : nullptr };
    chain.process (pointers, numChannels,
                   static_cast<int> (channels[0].size()), snapshot);
}

bool allFiniteAndBounded (const std::vector<std::vector<float>>& channels,
                          int numChannels,
                          double ceilingDb)
{
    const float ceiling = static_cast<float> (dbToLinear (ceilingDb));
    for (int c = 0; c < numChannels; ++c)
        for (const float sample : channels[static_cast<std::size_t> (c)])
            if (! std::isfinite (sample) || std::abs (sample) > ceiling)
                return false;
    return true;
}

bool allBitEqual (const std::vector<std::vector<float>>& a,
                  const std::vector<std::vector<float>>& b,
                  int numChannels)
{
    if (a[0].size() != b[0].size())
        return false;
    for (int c = 0; c < numChannels; ++c)
        for (std::size_t i = 0; i < a[static_cast<std::size_t> (c)].size(); ++i)
            if (! bitEqual (a[static_cast<std::size_t> (c)][i],
                            b[static_cast<std::size_t> (c)][i]))
                return false;
    return true;
}
}

TEST_CASE ("chain: latency L at 44.1/48/96/192 kHz mono and stereo, impulse at p + L", "[chain]")
{
    for (const double sampleRate : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        const int latency = expectedLatency (sampleRate);
        for (const int numChannels : { 1, 2 })
        {
            Chain chain;
            chain.prepare (makeConfig (sampleRate, numChannels, 512));
            const ParamSnapshot snapshot;
            chain.reset (snapshot);
            CHECK (chain.latencySamples() == latency);

            constexpr int position = 10;
            const int total = position + latency + 20;
            std::vector<std::vector<float>> data (
                static_cast<std::size_t> (numChannels),
                std::vector<float> (static_cast<std::size_t> (total), 0.0f));
            for (int c = 0; c < numChannels; ++c)
                data[static_cast<std::size_t> (c)]
                    [static_cast<std::size_t> (position)] = 0.5f;

            processWhole (chain, data, numChannels, snapshot);

            bool exact = true;
            for (int c = 0; c < numChannels; ++c)
                for (int i = 0; i < total; ++i)
                {
                    const float expected
                        = (i == position + latency) ? 0.5f : 0.0f;
                    if (! bitEqual (data[static_cast<std::size_t> (c)]
                                        [static_cast<std::size_t> (i)],
                                    expected))
                        exact = false;
                }
            CHECK (exact);
        }
    }
}

TEST_CASE ("chain: Global Gain and Side Trim precede the limiter, ceiling holds", "[chain]")
{
    constexpr double sampleRate = 48000.0;
    const int latency = expectedLatency (sampleRate);

    // +6 dB into a -3 dBFS ceiling: steady DC sits at the ceiling.
    {
        constexpr double ceilingDb = -3.0;
        const double ceiling = dbToLinear (ceilingDb);
        const float ceilingFloat = static_cast<float> (ceiling);

        ParamSnapshot snapshot;
        snapshot.globalGainDb = 6.0;
        snapshot.limCeilingDb = ceilingDb;

        Chain chain;
        chain.prepare (makeConfig (sampleRate, 1, 512));
        chain.reset (snapshot);

        constexpr int total = 600;
        std::vector<std::vector<float>> data (
            1, std::vector<float> (total, 0.5f));
        processWhole (chain, data, 1, snapshot);

        bool bounded = true;
        double maxDiff = 0.0;
        for (int i = 0; i < total; ++i)
        {
            const double y = static_cast<double> (data[0][static_cast<std::size_t> (i)]);
            if (! std::isfinite (y) || std::abs (data[0][static_cast<std::size_t> (i)]) > ceilingFloat)
                bounded = false;
            if (i >= latency)
                maxDiff = std::max (maxDiff, std::abs (std::abs (y) - ceiling));
        }
        CHECK (bounded);
        CHECK (maxDiff <= 1.0e-5);
    }

    // +6 dB on a below-ceiling DC scales it: output/input ratio is the law.
    {
        ParamSnapshot snapshot;
        snapshot.globalGainDb = 6.0;
        snapshot.limCeilingDb = 0.0;

        Chain chain;
        chain.prepare (makeConfig (sampleRate, 1, 512));
        chain.reset (snapshot);

        constexpr int total = 400;
        std::vector<std::vector<float>> data (
            1, std::vector<float> (total, 0.2f));
        processWhole (chain, data, 1, snapshot);

        const double gain = dbToLinear (6.0);
        bool zeros = true;
        double maxDiff = 0.0;
        for (int i = 0; i < total; ++i)
        {
            if (i < latency && data[0][static_cast<std::size_t> (i)] != 0.0f)
                zeros = false;
            if (i >= latency)
                maxDiff = std::max (
                    maxDiff,
                    std::abs (static_cast<double> (data[0][static_cast<std::size_t> (i)])
                              - 0.2 * gain));
        }
        CHECK (zeros);
        CHECK (maxDiff <= 1.0e-5);
    }

    // Stereo: a +3 dB side boost pushes L above a -1 dBFS ceiling while
    // the unboosted signal was below it; Side Trim therefore runs before
    // the limiter, and with link 100 % R shares the worse gain.
    {
        constexpr double ceilingDb = -1.0;
        const double ceiling = dbToLinear (ceilingDb);
        const float ceilingFloat = static_cast<float> (ceiling);
        const double sideK = dbToLinear (3.0);
        const double mid = 0.5 * (0.8 + 0.2);
        const double side = 0.5 * (0.8 - 0.2);
        const double leftTrimmed = mid + sideK * side;
        const double rightTrimmed = mid - sideK * side;
        const double sharedGain = ceiling / leftTrimmed;

        ParamSnapshot snapshot;
        snapshot.sideTrimDb = 3.0;
        snapshot.limCeilingDb = ceilingDb;
        snapshot.limLinkPercent = 100.0;

        Chain chain;
        chain.prepare (makeConfig (sampleRate, 2, 512));
        chain.reset (snapshot);

        constexpr int total = 600;
        std::vector<std::vector<float>> data {
            std::vector<float> (total, 0.8f),
            std::vector<float> (total, 0.2f)
        };
        processWhole (chain, data, 2, snapshot);

        bool bounded = true;
        double maxLeftDiff = 0.0;
        double maxRightDiff = 0.0;
        for (int i = 0; i < total; ++i)
        {
            const float yl = data[0][static_cast<std::size_t> (i)];
            const float yr = data[1][static_cast<std::size_t> (i)];
            if (! std::isfinite (yl) || ! std::isfinite (yr)
                || std::abs (yl) > ceilingFloat || std::abs (yr) > ceilingFloat)
                bounded = false;
            if (i >= latency)
            {
                maxLeftDiff = std::max (
                    maxLeftDiff,
                    std::abs (static_cast<double> (yl) - ceiling));
                maxRightDiff = std::max (
                    maxRightDiff,
                    std::abs (static_cast<double> (yr) - rightTrimmed * sharedGain));
            }
        }
        CHECK (bounded);
        CHECK (maxLeftDiff <= 1.0e-4);
        CHECK (maxRightDiff <= 1.0e-4);

        // Without side trim the same input stays below the ceiling and
        // passes bit-exact delayed; the limiter was only engaged by the
        // pre-limiter side boost above.
        ParamSnapshot flat;
        flat.sideTrimDb = 0.0;
        flat.limCeilingDb = ceilingDb;
        Chain plain;
        plain.prepare (makeConfig (sampleRate, 2, 512));
        plain.reset (flat);
        std::vector<std::vector<float>> flatData {
            std::vector<float> (total, 0.8f),
            std::vector<float> (total, 0.2f)
        };
        processWhole (plain, flatData, 2, flat);
        bool exact = true;
        for (int i = 0; i < total; ++i)
        {
            const float expectedL = i >= latency ? 0.8f : 0.0f;
            const float expectedR = i >= latency ? 0.2f : 0.0f;
            if (! bitEqual (flatData[0][static_cast<std::size_t> (i)], expectedL)
                || ! bitEqual (flatData[1][static_cast<std::size_t> (i)], expectedR))
                exact = false;
        }
        CHECK (exact);
    }
}

TEST_CASE ("chain: default snapshot passes below-ceiling delayed bit-exact and limits above", "[chain]")
{
    constexpr double sampleRate = 48000.0;
    const int latency = expectedLatency (sampleRate);
    const double omega1000 = 2.0 * 3.141592653589793 * 1000.0 / sampleRate;
    const double omega1500 = 2.0 * 3.141592653589793 * 1500.0 / sampleRate;

    for (const int numChannels : { 1, 2 })
    {
        const ParamSnapshot snapshot;

        // Below ceiling: bit-exact delayed by L.
        {
            constexpr int total = 1024;
            std::vector<std::vector<float>> input (
                static_cast<std::size_t> (numChannels),
                std::vector<float> (total));
            for (int i = 0; i < total; ++i)
            {
                input[0][static_cast<std::size_t> (i)]
                    = static_cast<float> (0.4 * std::sin (omega1000 * i));
                if (numChannels > 1)
                    input[1][static_cast<std::size_t> (i)]
                        = static_cast<float> (0.3 * std::sin (omega1500 * i + 0.4));
            }
            std::vector<std::vector<float>> output = input;

            Chain chain;
            chain.prepare (makeConfig (sampleRate, numChannels, 512));
            chain.reset (snapshot);
            processWhole (chain, output, numChannels, snapshot);

            bool exact = true;
            for (int c = 0; c < numChannels; ++c)
                for (int i = 0; i < total; ++i)
                {
                    const float expected
                        = i >= latency
                              ? input[static_cast<std::size_t> (c)]
                                     [static_cast<std::size_t> (i - latency)]
                              : 0.0f;
                    if (! bitEqual (output[static_cast<std::size_t> (c)]
                                         [static_cast<std::size_t> (i)],
                                    expected))
                        exact = false;
                }
            CHECK (exact);
        }

        // Above ceiling: limited at 0 dBFS.
        {
            constexpr int total = 600;
            std::vector<std::vector<float>> data (
                static_cast<std::size_t> (numChannels),
                std::vector<float> (total, 2.0f));

            Chain chain;
            chain.prepare (makeConfig (sampleRate, numChannels, 512));
            chain.reset (snapshot);
            processWhole (chain, data, numChannels, snapshot);

            bool bounded = true;
            double maxDiff = 0.0;
            for (int c = 0; c < numChannels; ++c)
                for (int i = 0; i < total; ++i)
                {
                    const float y = data[static_cast<std::size_t> (c)]
                                        [static_cast<std::size_t> (i)];
                    if (! std::isfinite (y) || std::abs (y) > 1.0f)
                        bounded = false;
                    if (i >= latency)
                        maxDiff = std::max (
                            maxDiff,
                            std::abs (static_cast<double> (y) - 1.0));
                }
            CHECK (bounded);
            CHECK (maxDiff <= 1.0e-5);
        }
    }
}

TEST_CASE ("chain: oversized block matches split processing bit-identically", "[chain]")
{
    constexpr double sampleRate = 48000.0;
    constexpr int maxBlock = 64;
    constexpr int total = 300;

    ParamSnapshot snapshot;
    snapshot.globalGainDb = 3.0;
    snapshot.sideTrimDb = 1.5;
    snapshot.limCeilingDb = -3.0;
    snapshot.limReleaseMs = 100.0;
    snapshot.limCharacter = 2;
    snapshot.limLinkPercent = 100.0;

    Lcg rngL { 0x13579bdfu };
    Lcg rngR { 0x2468ace0u };
    std::vector<std::vector<float>> input {
        std::vector<float> (total),
        std::vector<float> (total)
    };
    for (int i = 0; i < total; ++i)
    {
        input[0][static_cast<std::size_t> (i)]
            = static_cast<float> (1.2 * rngL.bipolar());
        input[1][static_cast<std::size_t> (i)]
            = static_cast<float> (1.2 * rngR.bipolar());
    }

    std::vector<std::vector<float>> oversized = input;
    Chain whole;
    whole.prepare (makeConfig (sampleRate, 2, maxBlock));
    whole.reset (snapshot);
    processWhole (whole, oversized, 2, snapshot);

    std::vector<std::vector<float>> split = input;
    Chain chunked;
    chunked.prepare (makeConfig (sampleRate, 2, maxBlock));
    chunked.reset (snapshot);
    for (int start = 0; start < total; start += maxBlock)
    {
        const int length = std::min (maxBlock, total - start);
        float* pointers[2] {
            split[0].data() + start,
            split[1].data() + start
        };
        chunked.process (pointers, 2, length, snapshot);
    }

    CHECK (allBitEqual (oversized, split, 2));
    CHECK (allFiniteAndBounded (oversized, 2, snapshot.limCeilingDb));
}

TEST_CASE ("chain: reset snaps targets, clears rings and meter state, matches a fresh chain", "[chain]")
{
    constexpr double sampleRate = 48000.0;
    const int latency = expectedLatency (sampleRate);
    constexpr int total = 600;

    ParamSnapshot dirtySnapshot;
    dirtySnapshot.globalGainDb = 0.0;
    dirtySnapshot.limCeilingDb = -3.0;

    Chain chain;
    chain.prepare (makeConfig (sampleRate, 1, 512));
    chain.reset (dirtySnapshot);

    // Dirty the rings, smoother history and meter detectors.
    std::vector<std::vector<float>> dirty {
        std::vector<float> (total, 1.5f)
    };
    processWhole (chain, dirty, 1, dirtySnapshot);
    CHECK (chain.gainReductionDb() > 0.0f);

    ParamSnapshot freshSnapshot;
    freshSnapshot.globalGainDb = 6.0;
    freshSnapshot.limCeilingDb = 0.0;
    chain.reset (freshSnapshot);
    CHECK (chain.gainReductionDb() == 0.0f);
    CHECK (chain.outputPeakBarDb() == static_cast<float> (kMeterFloorDb));
    CHECK (chain.outputPeakHoldDb() == static_cast<float> (kMeterFloorDb));

    std::vector<std::vector<float>> input {
        std::vector<float> (total, 0.1f)
    };
    std::vector<std::vector<float>> afterReset = input;
    processWhole (chain, afterReset, 1, freshSnapshot);

    // Reset snapped the +6 dB gain: the first emerging sample (index L)
    // is already at the full target with no glide.
    const double gain = dbToLinear (6.0);
    bool zeros = true;
    double maxDiff = 0.0;
    for (int i = 0; i < total; ++i)
    {
        const float y = afterReset[0][static_cast<std::size_t> (i)];
        if (i < latency && y != 0.0f)
            zeros = false;
        if (i >= latency)
            maxDiff = std::max (
                maxDiff,
                std::abs (static_cast<double> (y) - 0.1 * gain));
    }
    CHECK (zeros);
    CHECK (maxDiff <= 1.0e-5);

    Chain reference;
    reference.prepare (makeConfig (sampleRate, 1, 512));
    reference.reset (freshSnapshot);
    std::vector<std::vector<float>> referenceInput = input;
    processWhole (reference, referenceInput, 1, freshSnapshot);
    CHECK (allBitEqual (afterReset, referenceInput, 1));
}

TEST_CASE ("chain: rapid per-block parameter sweeps stay finite, ceiling-safe and deterministic", "[chain]")
{
    constexpr double sampleRate = 48000.0;
    constexpr int maxBlock = 64;
    constexpr int numBlocks = 160;

    for (const int numChannels : { 1, 2 })
    {
        std::vector<std::vector<float>> outputs[2];
        for (int run = 0; run < 2; ++run)
        {
            Lcg inputRng { 0x0f1e2d3cu };
            Lcg paramRng { 0x9e3779b9u };

            Chain chain;
            chain.prepare (makeConfig (sampleRate, numChannels, maxBlock));
            ParamSnapshot snapshot;
            chain.reset (snapshot);

            std::vector<std::vector<float>> collected (
                static_cast<std::size_t> (numChannels),
                std::vector<float> (static_cast<std::size_t> (numBlocks * maxBlock)));
            bool safe = true;

            for (int block = 0; block < numBlocks; ++block)
            {
                snapshot.globalGainDb = -24.0 + 48.0 * paramRng.unit();
                snapshot.sideTrimDb = -3.0 + 6.0 * paramRng.unit();
                const int ceilingChoice
                    = static_cast<int> (paramRng.next() % 4u);
                snapshot.limCeilingDb = -static_cast<double> (ceilingChoice);
                const int releaseChoice
                    = static_cast<int> (paramRng.next() % 3u);
                snapshot.limReleaseMs
                    = releaseChoice == 0 ? 10.0
                      : releaseChoice == 1 ? 100.0
                                           : 1000.0;
                snapshot.limLinkPercent = 100.0 * paramRng.unit();
                snapshot.limCharacter
                    = static_cast<int> (paramRng.next() % 4u);
                snapshot.truePeak = (paramRng.next() & 1u) != 0u;
                snapshot.clipEnable = (paramRng.next() & 1u) != 0u;
                snapshot.wsSteepnessPercent = 100.0 * paramRng.unit();

                std::vector<std::vector<float>> blockData (
                    static_cast<std::size_t> (numChannels),
                    std::vector<float> (maxBlock));
                for (int c = 0; c < numChannels; ++c)
                    for (int i = 0; i < maxBlock; ++i)
                        blockData[static_cast<std::size_t> (c)]
                                 [static_cast<std::size_t> (i)]
                            = static_cast<float> (1.5 * inputRng.bipolar());

                processWhole (chain, blockData, numChannels, snapshot);

                if (! allFiniteAndBounded (blockData, numChannels,
                                           snapshot.limCeilingDb))
                    safe = false;

                const int offset = block * maxBlock;
                for (int c = 0; c < numChannels; ++c)
                    for (int i = 0; i < maxBlock; ++i)
                        collected[static_cast<std::size_t> (c)]
                                 [static_cast<std::size_t> (offset + i)]
                            = blockData[static_cast<std::size_t> (c)]
                                       [static_cast<std::size_t> (i)];
            }
            CHECK (safe);
            outputs[run] = std::move (collected);
        }
        CHECK (allBitEqual (outputs[0], outputs[1], numChannels));
    }
}
