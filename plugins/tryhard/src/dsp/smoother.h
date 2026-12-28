// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 yalp authors
//
// smoother.h — header-only per-sample one-pole smoother (TS §5, FR-21).
//
// RED stub for M1 C2: the API is fixed by the owner-reviewed assertions,
// but the glide law and snap are not implemented yet (GREEN lands the real
// recursion). `next()` jumps straight to the target, so every law/bounds
// assertion in tests/dsp/smoother_test.cpp fails as expected.

#pragma once

#include "constants.h"

namespace tryhard::dsp
{
class OnePoleSmoother
{
public:
    // Configures the one-pole for `sampleRate` with time constant `timeMs`
    // (default 20 ms) and snap epsilon `snapEps`. Re-preparing snaps the
    // current value to the existing target (prepare/load reset contract).
    void prepare (double sampleRate,
                  double timeMs = kSmoothingMs,
                  double snapEps = kDefaultSnapEps) noexcept;

    // Sets current == target == value immediately (no glide), e.g. after a
    // session load or on prepare.
    void snapTo (double value) noexcept;

    // Moves the target; the current value keeps gliding from where it is.
    void setTarget (double value) noexcept;

    // Advances one sample and returns the new current value. Once within
    // snapEps of the target it returns the exact target and stays there.
    double next() noexcept;

    double current() const noexcept { return current_; }
    double target() const noexcept { return target_; }

    // True once current is exactly at the target (after snap or snap-hit).
    bool settled() const noexcept { return current_ == target_; }

private:
    double current_ = 0.0;
    double target_ = 0.0;
    double coefficient_ = 0.0;
    double snapEps_ = kDefaultSnapEps;
};

inline void OnePoleSmoother::prepare (double sampleRate,
                                      double timeMs,
                                      double snapEps) noexcept
{
    // RED stub: ignore the derived time constant; remember the epsilon.
    (void) sampleRate;
    (void) timeMs;
    coefficient_ = 0.0;
    snapEps_ = snapEps;
}

inline void OnePoleSmoother::snapTo (double value) noexcept
{
    current_ = value;
    target_ = value;
}

inline void OnePoleSmoother::setTarget (double value) noexcept
{
    target_ = value;
}

inline double OnePoleSmoother::next() noexcept
{
    // RED stub: no one-pole recursion — jump to the target in one sample.
    (void) coefficient_;
    (void) snapEps_;
    current_ = target_;
    return current_;
}
}
