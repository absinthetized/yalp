// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 yalp authors
//
// smoother.h — header-only per-sample one-pole smoother (TS §5, FR-21).
//
// Recursion per sample: y[n] = target + (y[n-1] - target) * a, where
// a = exp(-1 / (timeMs * 0.001 * sampleRate)). When the new value is
// within snapEps of the target, the smoother stores and returns the exact
// target, so neutral settings land bit-exact (1.0 for gain-like values,
// 0.0 for reductions).

#pragma once

#include "constants.h"

#include <cmath>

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
    const double samples = timeMs * 0.001 * sampleRate;
    coefficient_ = (samples > 0.0) ? std::exp (-1.0 / samples) : 0.0;
    snapEps_ = snapEps;
    // Prepare/load reset: the target stays, the audible state starts there.
    current_ = target_;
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
    if (current_ == target_)
        return current_;

    const double nextValue = target_ + (current_ - target_) * coefficient_;
    if (std::abs (nextValue - target_) <= snapEps_)
        current_ = target_;
    else
        current_ = nextValue;
    return current_;
}
}
