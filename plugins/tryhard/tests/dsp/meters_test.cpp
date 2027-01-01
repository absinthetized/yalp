// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 yalp authors
//
// tests/dsp/meters_test.cpp — TryHard M1 C6 RED assertions for the GR and
// output-peak meter detectors and their lock-free readout transport
// (TS §3.8, m1-plan "tryhard.meters").
//
// Owner-reviewed assertions:
//   M1. GR meter reports -20log10(min_ch g_eff) (>= 0), attacks
//       instantly (the block's worst reduction is visible immediately),
//       releases with a 300 ms dB one-pole (e^-1 after 300 ms), is exact
//       0 without reduction, snaps to exact 0 below 1e-6 dB, works on a
//       mono bank, and leaves audio bit-identical.
//   M2. Output peak bar attacks instantly to the post-clamp sample peak
//       and releases with a 300 ms dB one-pole; the numeric hold equals
//       the maximum post-clamp |y| since reset (monotone while held); a
//       reset request is consumed once at the next block start; a
//       limiter-mode change clears the hold; prepare/reset clears gr,
//       bar and hold; silence and sub-floor peaks read exactly -60 dB;
//       stereo uses the per-sample max over channels.
//   M3. Atomic readouts: the transport is compile-time lock-free (atomic
//       static_asserts); this runtime test is a smoke/no-corruption
//       check (reader thread + bit-identical single-threaded output).
//   M4. Per-sample ballistics are block-size invariant: whole vs split
//       chunks with varying peaks and gains match each other and an
//       in-test reference of the documented per-sample recursions.

#include <catch2/catch_test_macros.hpp>

#include "constants.h"
#include "meters.h"

#include <algorithm>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstdint>
#include <thread>
#include <vector>

using tryhard::dsp::MeterBank;
using tryhard::dsp::kMeterFloorDb;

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

double dbToLinear (double db)
{
    return std::pow (10.0, db / 20.0);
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

std::vector<float> constant (int n, float value)
{
    return std::vector<float> (static_cast<std::size_t> (n), value);
}

// Runs one meter block on mono duplicates of `left`/`right` (or just
// `left` for mono) with the supplied per-sample worst gains.
void runBlock (MeterBank& bank,
               std::vector<float>& left,
               std::vector<float>& right,
               const std::vector<float>& worst,
               int numChannels,
               bool limiterModeChanged = false)
{
    float* channels[2] { left.data(), right.data() };
    bank.process (channels, numChannels, worst.data(),
                  static_cast<int> (worst.size()), limiterModeChanged);
}
}

TEST_CASE ("meters: GR meter worst-channel value, instant attack, 300 ms dB release and snap", "[meters]")
{
    // Pin the contract constants so a change to constants.h fails here.
    CHECK (tryhard::dsp::kMeterReleaseMs == 300.0);
    CHECK (tryhard::dsp::kMeterFloorDb == -60.0);

    constexpr double sampleRate = 48000.0;
    const double attackDb = -20.0 * std::log10 (0.5); // 6.0206 dB
    const double tau = 300.0 * 0.001 * sampleRate;

    MeterBank bank;
    bank.prepare (sampleRate, 2);
    bank.reset();

    CHECK (closeTo (bank.gainReductionDb(), 0.0, 1.0e-9));
    CHECK (closeTo (bank.outputPeakBarDb(), kMeterFloorDb, 1.0e-9));
    CHECK (closeTo (bank.outputPeakHoldDb(), kMeterFloorDb, 1.0e-9));

    // Instant attack: a single 0.25-gain sample is visible right after
    // the block that contains it.
    {
        MeterBank single;
        single.prepare (sampleRate, 2);
        single.reset();
        std::vector<float> left = constant (1, 0.0f);
        std::vector<float> right = constant (1, 0.0f);
        std::vector<float> worst = constant (1, 0.25f);
        runBlock (single, left, right, worst, 2);
        CHECK (closeTo (single.gainReductionDb(), -20.0 * std::log10 (0.25), 1.0e-3));
    }

    // A block holding a constant 0.5 gain reports its 6.0206 dB worst
    // reduction immediately.
    constexpr int attackLength = 64;
    std::vector<float> left = constant (attackLength, 0.0f);
    std::vector<float> right = constant (attackLength, 0.0f);
    std::vector<float> worst = constant (attackLength, 0.5f);
    runBlock (bank, left, right, worst, 2);
    CHECK (closeTo (bank.gainReductionDb(), attackDb, 1.0e-3));

    // Release one-pole in dB: 0.15 s -> e^-0.5, after 0.3 s -> e^-1.
    const int halfRelease = static_cast<int> (tau * 0.5);
    left = constant (halfRelease, 0.0f);
    right = constant (halfRelease, 0.0f);
    worst = constant (halfRelease, 1.0f);
    runBlock (bank, left, right, worst, 2);
    CHECK (closeTo (bank.gainReductionDb(), attackDb * std::exp (-0.5), 1.0e-3));

    left = constant (halfRelease, 0.0f);
    right = constant (halfRelease, 0.0f);
    worst = constant (halfRelease, 1.0f);
    runBlock (bank, left, right, worst, 2);
    CHECK (closeTo (bank.gainReductionDb(), attackDb * std::exp (-1.0), 1.0e-3));

    // No reduction reads exact 0 dB.
    {
        MeterBank clean;
        clean.prepare (sampleRate, 2);
        clean.reset();
        std::vector<float> silent = constant (32, 0.0f);
        std::vector<float> unity = constant (32, 1.0f);
        runBlock (clean, silent, silent, unity, 2);
        CHECK (clean.gainReductionDb() == 0.0f);
    }

    // Snap to exact 0 below 1e-6 dB: start at 0.001 dB and release past
    // tau * ln(0.001 / 1e-6) ~= 99472 samples.
    {
        MeterBank snap;
        snap.prepare (sampleRate, 2);
        snap.reset();
        std::vector<float> silent = constant (1, 0.0f);
        std::vector<float> tiny = constant (1, static_cast<float> (dbToLinear (-0.001)));
        runBlock (snap, silent, silent, tiny, 2);
        CHECK (closeTo (snap.gainReductionDb(), 0.001, 1.0e-5));

        constexpr int releaseSamples = 100000;
        constexpr int chunk = 512;
        int remaining = releaseSamples;
        while (remaining > 0)
        {
            const int len = std::min (chunk, remaining);
            std::vector<float> outL = constant (len, 0.0f);
            std::vector<float> outR = constant (len, 0.0f);
            std::vector<float> unity = constant (len, 1.0f);
            runBlock (snap, outL, outR, unity, 2);
            remaining -= len;
        }
        CHECK (snap.gainReductionDb() == 0.0f);

        std::vector<float> outL = constant (64, 0.0f);
        std::vector<float> outR = constant (64, 0.0f);
        std::vector<float> unity = constant (64, 1.0f);
        runBlock (snap, outL, outR, unity, 2);
        CHECK (snap.gainReductionDb() == 0.0f);
    }

    // Mono bank: single channel follows the same law.
    {
        MeterBank mono;
        mono.prepare (sampleRate, 1);
        mono.reset();
        std::vector<float> out = constant (1, 0.0f);
        std::vector<float> worstMono = constant (1, 0.5f);
        float* channels[1] { out.data() };
        mono.process (channels, 1, worstMono.data(), 1);
        CHECK (closeTo (mono.gainReductionDb(), attackDb, 1.0e-3));
    }

    // Meter processing never alters the audio it inspects.
    {
        MeterBank untouched;
        untouched.prepare (sampleRate, 2);
        untouched.reset();
        Lcg rng { 0x51a7c0deu };
        constexpr int n = 128;
        std::vector<float> inL (n);
        std::vector<float> inR (n);
        for (int i = 0; i < n; ++i)
        {
            inL[static_cast<std::size_t> (i)] = static_cast<float> (rng.bipolar());
            inR[static_cast<std::size_t> (i)] = static_cast<float> (1.5 * rng.bipolar());
        }
        const std::vector<float> refL = inL;
        const std::vector<float> refR = inR;
        std::vector<float> worst = constant (n, 0.5f);
        runBlock (untouched, inL, inR, worst, 2);
        bool exact = true;
        for (int i = 0; i < n; ++i)
        {
            if (! bitEqual (inL[static_cast<std::size_t> (i)],
                            refL[static_cast<std::size_t> (i)])
                || ! bitEqual (inR[static_cast<std::size_t> (i)],
                               refR[static_cast<std::size_t> (i)]))
                exact = false;
        }
        CHECK (exact);
    }
}

TEST_CASE ("meters: output peak bar attack/release, numeric hold, resets, floor and stereo max", "[meters]")
{
    constexpr double sampleRate = 48000.0;
    const double tau = 300.0 * 0.001 * sampleRate;

    MeterBank bank;
    bank.prepare (sampleRate, 2);
    bank.reset();

    // Silence reads the exact -60 dB floor, and a sub-floor peak is floored.
    {
        std::vector<float> left = constant (64, 0.0f);
        std::vector<float> right = constant (64, 0.0f);
        std::vector<float> unity = constant (64, 1.0f);
        runBlock (bank, left, right, unity, 2);
        CHECK (bank.outputPeakBarDb() == -60.0f);
        CHECK (bank.outputPeakHoldDb() == -60.0f);

        left = constant (64, 1.0e-4f);
        right = constant (64, 1.0e-4f);
        runBlock (bank, left, right, unity, 2);
        CHECK (bank.outputPeakBarDb() == static_cast<float> (kMeterFloorDb));
        CHECK (bank.outputPeakHoldDb() == static_cast<float> (kMeterFloorDb));
    }

    // Instant bar attack: a constant 0.5 block reads 20log10(0.5).
    bank.reset();
    {
        std::vector<float> left = constant (64, 0.5f);
        std::vector<float> right = constant (64, 0.5f);
        std::vector<float> unity = constant (64, 1.0f);
        runBlock (bank, left, right, unity, 2);
        const double peakDb = 20.0 * std::log10 (0.5);
        CHECK (closeTo (bank.outputPeakBarDb(), peakDb, 1.0e-3));
        CHECK (closeTo (bank.outputPeakHoldDb(), peakDb, 1.0e-3));
    }

    // 300 ms dB release toward 0.25: target + (start - target) * e^-1.
    {
        std::vector<float> left = constant (static_cast<int> (tau), 0.25f);
        std::vector<float> right = constant (static_cast<int> (tau), 0.25f);
        std::vector<float> unity = constant (static_cast<int> (tau), 1.0f);
        runBlock (bank, left, right, unity, 2);
        const double startDb = 20.0 * std::log10 (0.5);
        const double targetDb = 20.0 * std::log10 (0.25);
        const double expected = targetDb + (startDb - targetDb) * std::exp (-1.0);
        CHECK (closeTo (bank.outputPeakBarDb(), expected, 1.0e-3));
    }

    // Hold is the maximum since reset and only grows while held.
    {
        std::vector<float> left = constant (64, 0.25f);
        std::vector<float> right = constant (64, 0.25f);
        std::vector<float> unity = constant (64, 1.0f);
        runBlock (bank, left, right, unity, 2);
        CHECK (closeTo (bank.outputPeakHoldDb(), 20.0 * std::log10 (0.5), 1.0e-3));

        left = constant (64, 0.9f);
        right = constant (64, 0.9f);
        runBlock (bank, left, right, unity, 2);
        CHECK (closeTo (bank.outputPeakHoldDb(), 20.0 * std::log10 (0.9), 1.0e-3));
    }

    // Reset request: still visible before the next block, consumed once at
    // the next block start, then the hold tracks only the new block.
    bank.requestOutputHoldReset();
    CHECK (closeTo (bank.outputPeakHoldDb(), 20.0 * std::log10 (0.9), 1.0e-3));
    {
        std::vector<float> left = constant (64, 0.2f);
        std::vector<float> right = constant (64, 0.2f);
        std::vector<float> unity = constant (64, 1.0f);
        runBlock (bank, left, right, unity, 2);
        CHECK (closeTo (bank.outputPeakHoldDb(), 20.0 * std::log10 (0.2), 1.0e-3));

        left = constant (64, 0.1f);
        right = constant (64, 0.1f);
        runBlock (bank, left, right, unity, 2);
        CHECK (closeTo (bank.outputPeakHoldDb(), 20.0 * std::log10 (0.2), 1.0e-3));
    }

    // Mode switch clears the hold too.
    {
        std::vector<float> left = constant (64, 0.15f);
        std::vector<float> right = constant (64, 0.15f);
        std::vector<float> unity = constant (64, 1.0f);
        runBlock (bank, left, right, unity, 2, true);
        CHECK (closeTo (bank.outputPeakHoldDb(), 20.0 * std::log10 (0.15), 1.0e-3));

        left = constant (64, 0.12f);
        right = constant (64, 0.12f);
        runBlock (bank, left, right, unity, 2);
        CHECK (closeTo (bank.outputPeakHoldDb(), 20.0 * std::log10 (0.15), 1.0e-3));
    }

    // prepare/reset clears gain reduction, bar and hold.
    {
        std::vector<float> reduced = constant (64, 0.5f);
        std::vector<float> left = constant (64, 0.8f);
        std::vector<float> right = constant (64, 0.8f);
        runBlock (bank, left, right, reduced, 2);
        CHECK (bank.gainReductionDb() > 0.0f);
        CHECK (bank.outputPeakHoldDb() > static_cast<float> (kMeterFloorDb));
        bank.reset();
        CHECK (bank.gainReductionDb() == 0.0f);
        CHECK (bank.outputPeakBarDb() == static_cast<float> (kMeterFloorDb));
        CHECK (bank.outputPeakHoldDb() == static_cast<float> (kMeterFloorDb));

        runBlock (bank, left, right, reduced, 2);
        CHECK (bank.gainReductionDb() > 0.0f);
        CHECK (bank.outputPeakHoldDb() > static_cast<float> (kMeterFloorDb));
        bank.prepare (sampleRate, 2);
        CHECK (bank.gainReductionDb() == 0.0f);
        CHECK (bank.outputPeakBarDb() == static_cast<float> (kMeterFloorDb));
        CHECK (bank.outputPeakHoldDb() == static_cast<float> (kMeterFloorDb));
    }

    // Stereo peak is the per-sample max over channels for both bar and hold.
    {
        MeterBank stereo;
        stereo.prepare (sampleRate, 2);
        stereo.reset();
        std::vector<float> left = constant (64, 0.3f);
        std::vector<float> right = constant (64, 0.6f);
        std::vector<float> unity = constant (64, 1.0f);
        runBlock (stereo, left, right, unity, 2);
        CHECK (closeTo (stereo.outputPeakBarDb(), 20.0 * std::log10 (0.6), 1.0e-3));
        CHECK (closeTo (stereo.outputPeakHoldDb(), 20.0 * std::log10 (0.6), 1.0e-3));

        left = constant (64, 0.7f);
        right = constant (64, 0.1f);
        runBlock (stereo, left, right, unity, 2);
        CHECK (closeTo (stereo.outputPeakBarDb(), 20.0 * std::log10 (0.7), 1.0e-3));
        CHECK (closeTo (stereo.outputPeakHoldDb(), 20.0 * std::log10 (0.7), 1.0e-3));
    }
}

TEST_CASE ("meters: atomic readouts are lock-free from a reader thread and never change audio", "[meters]")
{
    // Lock-free transport is a compile-time contract (TS §3.8): the
    // readout slots must be lock-free atomics. The runtime part below is
    // a smoke/no-corruption check (no blocking, bit-identical audio).
    static_assert (std::atomic<float>::is_always_lock_free,
                   "meter readouts must be lock-free");
    static_assert (std::atomic<bool>::is_always_lock_free,
                   "meter reset flag must be lock-free");

    constexpr double sampleRate = 48000.0;
    constexpr int numBlocks = 200;
    constexpr int blockSize = 256;

    Lcg rng { 0x7a31c0deu };
    std::vector<std::vector<float>> inputsL (numBlocks,
                                             std::vector<float> (blockSize));
    std::vector<std::vector<float>> inputsR (numBlocks,
                                             std::vector<float> (blockSize));
    std::vector<std::vector<float>> worsts (numBlocks,
                                            std::vector<float> (blockSize));
    double maxAbs = 0.0;
    for (int b = 0; b < numBlocks; ++b)
        for (int i = 0; i < blockSize; ++i)
        {
            const std::size_t bi = static_cast<std::size_t> (b);
            const std::size_t ii = static_cast<std::size_t> (i);
            inputsL[bi][ii] = static_cast<float> (0.9 * rng.bipolar());
            inputsR[bi][ii] = static_cast<float> (0.8 * rng.bipolar());
            worsts[bi][ii]
                = static_cast<float> (0.1 + 0.9 * rng.unit());
            maxAbs = std::max (maxAbs,
                               std::abs (static_cast<double> (inputsL[bi][ii])));
            maxAbs = std::max (maxAbs,
                               std::abs (static_cast<double> (inputsR[bi][ii])));
        }

    // Single-threaded reference run.
    MeterBank reference;
    reference.prepare (sampleRate, 2);
    reference.reset();
    std::vector<std::vector<float>> refL (numBlocks);
    std::vector<std::vector<float>> refR (numBlocks);
    for (int b = 0; b < numBlocks; ++b)
    {
        std::vector<float> left = inputsL[static_cast<std::size_t> (b)];
        std::vector<float> right = inputsR[static_cast<std::size_t> (b)];
        runBlock (reference, left, right, worsts[static_cast<std::size_t> (b)], 2);
        refL[static_cast<std::size_t> (b)] = left;
        refR[static_cast<std::size_t> (b)] = right;
    }

    // Same run while a second thread reads the atomics continuously.
    MeterBank threaded;
    threaded.prepare (sampleRate, 2);
    threaded.reset();
    std::atomic<bool> stop { false };
    std::atomic<long long> reads { 0 };
    std::thread reader ([&threaded, &stop, &reads]
    {
        while (! stop.load (std::memory_order_relaxed))
        {
            (void) threaded.gainReductionDb();
            (void) threaded.outputPeakBarDb();
            (void) threaded.outputPeakHoldDb();
            reads.fetch_add (1, std::memory_order_relaxed);
        }
    });
    while (reads.load (std::memory_order_relaxed) == 0)
        std::this_thread::yield();

    bool allEqual = true;
    for (int b = 0; b < numBlocks; ++b)
    {
        const std::size_t bi = static_cast<std::size_t> (b);
        std::vector<float> left = inputsL[bi];
        std::vector<float> right = inputsR[bi];
        runBlock (threaded, left, right, worsts[bi], 2);
        for (int i = 0; i < blockSize; ++i)
        {
            const std::size_t ii = static_cast<std::size_t> (i);
            if (! bitEqual (left[ii], refL[bi][ii])
                || ! bitEqual (right[ii], refR[bi][ii]))
                allEqual = false;
        }
    }
    stop.store (true, std::memory_order_relaxed);
    reader.join();

    CHECK (reads.load() > 0);
    CHECK (allEqual);
    CHECK (closeTo (threaded.gainReductionDb(), reference.gainReductionDb(), 1.0e-9));
    CHECK (closeTo (threaded.outputPeakBarDb(), reference.outputPeakBarDb(), 1.0e-9));
    CHECK (closeTo (threaded.outputPeakHoldDb(), reference.outputPeakHoldDb(), 1.0e-9));
    // Reader-thread reads observe the published hold (non-vacuous: the
    // maximum peak over the processed blocks, not the reset floor).
    CHECK (closeTo (threaded.outputPeakHoldDb(),
                    20.0 * std::log10 (maxAbs),
                    0.05));
}

TEST_CASE ("meters: per-sample ballistics are chunk-size invariant with varying peaks and gains", "[meters]")
{
    constexpr double sampleRate = 48000.0;
    const double tau = 300.0 * 0.001 * sampleRate;
    const double a = std::exp (-1.0 / tau);

    // One block with in-block changes of both the sample peak (channel
    // max crosses between channels) and the worst gain, so releases run
    // inside the block and a per-block approximation would be visible.
    constexpr int total = 4800;
    std::vector<float> left (total), right (total), worst (total);
    for (int i = 0; i < total; ++i)
    {
        const std::size_t index = static_cast<std::size_t> (i);
        if (i < 100)
        {
            left[index] = 0.8f;
            right[index] = -0.5f;
            worst[index] = 0.5f;
        }
        else if (i < 200)
        {
            left[index] = 0.1f;
            right[index] = 0.6f;
            worst[index] = 0.25f;
        }
        else
        {
            left[index] = 0.2f;
            right[index] = 0.02f;
            worst[index] = 1.0f;
        }
    }

    // Reference of the documented per-sample recursions (TS §3.8 /
    // m1-plan MeterBank contract).
    double grState = 0.0;
    double barState = -60.0;
    double holdLinear = 0.0;
    for (int i = 0; i < total; ++i)
    {
        const std::size_t index = static_cast<std::size_t> (i);
        const double gain = std::max (static_cast<double> (worst[index]), 1.0e-12);
        const double gr = std::max (0.0, -20.0 * std::log10 (gain));
        if (gr >= grState)
            grState = gr;
        else
            grState = gr + (grState - gr) * a;
        if (grState < 1.0e-6)
            grState = 0.0;

        const double peak = std::max (std::abs (static_cast<double> (left[index])),
                                      std::abs (static_cast<double> (right[index])));
        const double sampleDb = 20.0 * std::log10 (std::max (peak, 1.0e-12));
        if (sampleDb >= barState)
            barState = sampleDb;
        else
            barState = sampleDb + (barState - sampleDb) * a;
        holdLinear = std::max (holdLinear, peak);
    }
    const double expectedGr = grState;
    const double expectedBar = std::max (-60.0, barState);
    const double expectedHold
        = std::max (-60.0, 20.0 * std::log10 (std::max (holdLinear, 1.0e-12)));

    // Whole block in one call.
    MeterBank whole;
    whole.prepare (sampleRate, 2);
    whole.reset();
    {
        std::vector<float> l = left;
        std::vector<float> r = right;
        runBlock (whole, l, r, worst, 2);
    }

    // Same samples in odd chunks.
    MeterBank chunked;
    chunked.prepare (sampleRate, 2);
    chunked.reset();
    {
        std::vector<float> l = left;
        std::vector<float> r = right;
        constexpr int chunk = 37;
        for (int start = 0; start < total; start += chunk)
        {
            const int length = std::min (chunk, total - start);
            float* channels[2] { l.data() + start, r.data() + start };
            chunked.process (channels, 2, worst.data() + start, length);
        }
    }

    CHECK (closeTo (whole.gainReductionDb(), expectedGr, 1.0e-3));
    CHECK (closeTo (whole.outputPeakBarDb(), expectedBar, 1.0e-3));
    CHECK (closeTo (whole.outputPeakHoldDb(), expectedHold, 1.0e-3));

    CHECK (closeTo (chunked.gainReductionDb(), whole.gainReductionDb(), 1.0e-4));
    CHECK (closeTo (chunked.outputPeakBarDb(), whole.outputPeakBarDb(), 1.0e-4));
    CHECK (closeTo (chunked.outputPeakHoldDb(), whole.outputPeakHoldDb(), 1.0e-4));
}
