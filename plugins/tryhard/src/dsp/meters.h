// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 yalp authors
//
// meters.h — GR and output-peak meter detectors + lock-free readouts
// (TS §3.8, FR-25/FR-26/FR-27).
//
// RED stub for M1 C6: API only; the real detectors and atomics land in C7.

#pragma once

#include <atomic>

namespace tryhard::dsp
{
class MeterBank
{
public:
    // Configures detector ballistics for `sampleRate`. Clears all state.
    void prepare (double sampleRate, int numChannels) noexcept;

    // Clears detector state and published readouts (bar/hold floor).
    void reset() noexcept;

    // Processes one block of post-clamp output samples plus the limiter's
    // per-sample worst applied linear gain (min_ch g_eff). The hold-reset
    // request is consumed at block start; `limiterModeChanged` clears the
    // output-peak hold too. Readouts are published at the end of the call.
    void process (float* const* outputChannels,
                  int numChannels,
                  const float* worstGain,
                  int numSamples,
                  bool limiterModeChanged = false) noexcept;

    // UI-thread request: clears the output-peak hold at the next block.
    void requestOutputHoldReset() noexcept;

    float gainReductionDb() const noexcept;
    float outputPeakBarDb() const noexcept;
    float outputPeakHoldDb() const noexcept;

private:
    // RED stub: no detector state yet.
    double sampleRate_ = 48000.0;
    int numChannels_ = 1;
};
}
