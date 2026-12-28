// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 yalp authors
//
// tests/dsp/smoother_test.cpp — TryHard M1 C2 RED assertions for the
// 20 ms one-pole smoother (TS §5, m1-plan "tryhard.smoother").
//
// Owner-reviewed assertions:
//   S1. snapTo(v) returns v exactly; a target step follows
//       target + (start - target) * exp(-n / tau) at n = 1, tau, 2 tau;
//       63.2 % of the step at 20 ms.
//   S2. Bounded monotone steps toward the target for both directions;
//       retarget mid-glide is continuous (one bounded step from the
//       previous value, no discontinuity); dense target sweeps stay finite.
//   S3. Exact snap to the target within the epsilon and stays there;
//       default epsilon is 1e-7; the gain 1e-6 epsilon reaches exact 1.0
//       from below and above; tau is derived from the sample rate at
//       44.1/48/96/192 kHz.

#include <catch2/catch_test_macros.hpp>

#include "constants.h"
#include "smoother.h"

#include <cmath>
#include <cstdint>

using tryhard::dsp::OnePoleSmoother;
using tryhard::dsp::kDefaultSnapEps;
using tryhard::dsp::kGainSnapEps;
using tryhard::dsp::kSmoothingMs;

namespace
{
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

    // Uniform in [0, 1) using the top 24 bits.
    double unit() noexcept
    {
        return static_cast<double> (next() >> 8) * (1.0 / 16777216.0);
    }
};
}

TEST_CASE ("smoother: exact snap start and 20 ms one-pole law", "[smoother]")
{
    constexpr double sampleRate = 48000.0;
    constexpr double tau = kSmoothingMs * 0.001 * sampleRate; // 960 samples

    OnePoleSmoother smoother;
    smoother.prepare (sampleRate, kSmoothingMs);
    smoother.snapTo (0.25);
    REQUIRE (smoother.current() == 0.25);
    REQUIRE (smoother.target() == 0.25);
    REQUIRE (smoother.settled());
    REQUIRE (smoother.next() == 0.25);

    const double start = 0.25;
    const double target = 1.25;
    smoother.setTarget (target);
    CHECK_FALSE (smoother.settled());

    const int nMax = static_cast<int> (2.0 * tau);
    for (int n = 1; n <= nMax; ++n)
    {
        const double y = smoother.next();
        if (n == 1 || n == static_cast<int> (tau)
            || n == static_cast<int> (2.0 * tau))
        {
            const double expected
                = target + (start - target) * std::exp (-static_cast<double> (n) / tau);
            CHECK (closeTo (y, expected, 1.0e-6));
            CHECK (closeTo (smoother.current(), y, 0.0));
        }
    }
}

TEST_CASE ("smoother: bounded monotone glide, retarget and dense sweeps", "[smoother]")
{
    constexpr double sampleRate = 48000.0;
    constexpr double tau = kSmoothingMs * 0.001 * sampleRate;
    const double a = std::exp (-1.0 / tau);

    // Upward step.
    {
        OnePoleSmoother smoother;
        smoother.prepare (sampleRate, kSmoothingMs);
        smoother.snapTo (-2.0);
        smoother.setTarget (4.0);

        const double maxStep = (4.0 - (-2.0)) * (1.0 - a);
        double previous = smoother.current();
        for (int n = 0; n < 4000; ++n)
        {
            const double y = smoother.next();
            CHECK (std::isfinite (y));
            CHECK (y >= previous - 1.0e-12);
            CHECK (y <= 4.0 + 1.0e-12);
            CHECK (y - previous <= maxStep + 1.0e-9);
            previous = y;
        }
    }

    // Downward step.
    {
        OnePoleSmoother smoother;
        smoother.prepare (sampleRate, kSmoothingMs);
        smoother.snapTo (4.0);
        smoother.setTarget (-2.0);

        const double maxStep = (4.0 - (-2.0)) * (1.0 - a);
        double previous = smoother.current();
        for (int n = 0; n < 4000; ++n)
        {
            const double y = smoother.next();
            CHECK (std::isfinite (y));
            CHECK (y <= previous + 1.0e-12);
            CHECK (y >= -2.0 - 1.0e-12);
            CHECK (previous - y <= maxStep + 1.0e-9);
            previous = y;
        }
    }

    // Parameter jump mid-glide retargets without a discontinuity: the next
    // sample moves one bounded step toward the new target from wherever
    // the smoother had reached.
    {
        OnePoleSmoother smoother;
        smoother.prepare (sampleRate, kSmoothingMs);
        smoother.snapTo (0.0);
        smoother.setTarget (10.0);
        for (int n = 0; n < 100; ++n)
            (void) smoother.next();

        const double before = smoother.current();
        smoother.setTarget (-5.0);
        const double after = smoother.next();
        const double maxStep = std::abs (before - (-5.0)) * (1.0 - a);
        CHECK (after < before);
        CHECK (after > -5.0);
        CHECK (std::abs (after - before) <= maxStep + 1.0e-9);

        double previous = after;
        for (int n = 0; n < 100; ++n)
        {
            const double y = smoother.next();
            CHECK (y <= previous + 1.0e-12);
            CHECK (y >= -5.0 - 1.0e-12);
            previous = y;
        }
    }

    // Dense pseudo-random target sweeps over the full parameter range.
    {
        OnePoleSmoother smoother;
        smoother.prepare (sampleRate, kSmoothingMs);
        smoother.snapTo (0.0);
        Lcg rng { 0x5eed1234u };
        for (int n = 0; n < 20000; ++n)
        {
            const double target = -24.0 + 48.0 * rng.unit();
            smoother.setTarget (target);
            const double y = smoother.next();
            CHECK (std::isfinite (y));
            CHECK (y >= -24.0 - 1.0e-12);
            CHECK (y <= 24.0 + 1.0e-12);
        }
    }
}

TEST_CASE ("smoother: exact snap, epsilon defaults and sample-rate tau", "[smoother]")
{
    CHECK (kSmoothingMs == 20.0);
    CHECK (kDefaultSnapEps == 1.0e-7);
    CHECK (kGainSnapEps == 1.0e-6);

    // Re-preparing snaps the current value to the existing target
    // (prepare/load reset contract).
    {
        OnePoleSmoother smoother;
        smoother.prepare (48000.0, kSmoothingMs);
        smoother.snapTo (0.0);
        smoother.setTarget (1.0);
        for (int n = 0; n < 100; ++n)
            (void) smoother.next();
        CHECK (smoother.current() < 1.0);

        smoother.prepare (48000.0, kSmoothingMs);
        CHECK (smoother.target() == 1.0);
        CHECK (smoother.current() == 1.0);
        CHECK (smoother.settled());
        CHECK (smoother.next() == 1.0);
    }

    // Generic snap: once within the epsilon, next() returns the exact
    // target and stays there.
    {
        OnePoleSmoother smoother;
        smoother.prepare (48000.0, kSmoothingMs, 1.0e-7);
        smoother.snapTo (0.0);
        smoother.setTarget (1.0);

        bool snapped = false;
        for (int n = 0; n < 30000 && ! snapped; ++n)
            snapped = (smoother.next() == 1.0);

        CHECK (snapped);
        CHECK (smoother.current() == 1.0);
        CHECK (smoother.settled());
        for (int n = 0; n < 10; ++n)
            CHECK (smoother.next() == 1.0);
    }

    // Default epsilon is 1e-7 (not 1e-6): with tau = 1000 samples the
    // residual after 15500 samples is ~1.86e-7 (still gliding), while the
    // 1e-7 snap hits after ~16119 samples.
    {
        OnePoleSmoother smoother;
        smoother.prepare (1000.0, 1000.0);
        smoother.snapTo (0.0);
        smoother.setTarget (1.0);

        double y = 0.0;
        for (int n = 0; n < 15500; ++n)
            y = smoother.next();
        CHECK (y != 1.0);
        CHECK (y < 1.0);

        bool snapped = false;
        for (int n = 0; n < 1000 && ! snapped; ++n)
            snapped = (smoother.next() == 1.0);
        CHECK (snapped);
        CHECK (smoother.current() == 1.0);
    }

    // Gain smoother path: the gain snap epsilon reaches exact 1.0 from
    // below and above.
    {
        OnePoleSmoother fromBelow;
        fromBelow.prepare (48000.0, kSmoothingMs, kGainSnapEps);
        fromBelow.snapTo (1.0 - 5.0e-7);
        fromBelow.setTarget (1.0);
        CHECK (fromBelow.next() == 1.0);

        OnePoleSmoother fromAbove;
        fromAbove.prepare (48000.0, kSmoothingMs, kGainSnapEps);
        fromAbove.snapTo (1.0 + 5.0e-7);
        fromAbove.setTarget (1.0);
        CHECK (fromAbove.next() == 1.0);

        OnePoleSmoother up;
        up.prepare (48000.0, kSmoothingMs, kGainSnapEps);
        up.snapTo (0.99);
        up.setTarget (1.0);
        bool upSnapped = false;
        for (int n = 0; n < 30000 && ! upSnapped; ++n)
            upSnapped = (up.next() == 1.0);
        CHECK (upSnapped);

        OnePoleSmoother down;
        down.prepare (48000.0, kSmoothingMs, kGainSnapEps);
        down.snapTo (1.01);
        down.setTarget (1.0);
        bool downSnapped = false;
        for (int n = 0; n < 30000 && ! downSnapped; ++n)
            downSnapped = (down.next() == 1.0);
        CHECK (downSnapped);
    }

    // tau is derived from the sample rate: after 20 ms the step is 63.2 %
    // at every rate, and the smoother eventually reaches exact identity.
    for (const double sampleRate : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        const int tauSamples
            = static_cast<int> (std::llround (kSmoothingMs * 0.001 * sampleRate));
        OnePoleSmoother smoother;
        smoother.prepare (sampleRate, kSmoothingMs, 1.0e-7);
        smoother.snapTo (0.0);
        smoother.setTarget (1.0);

        double y = 0.0;
        for (int n = 1; n <= tauSamples; ++n)
            y = smoother.next();
        CHECK (closeTo (y, 1.0 - std::exp (-1.0), 1.0e-4));

        bool snapped = false;
        for (int n = 1; n <= 17 * tauSamples && ! snapped; ++n)
            snapped = (smoother.next() == 1.0);
        CHECK (snapped);
    }
}
