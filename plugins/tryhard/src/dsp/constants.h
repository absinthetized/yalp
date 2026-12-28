// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 yalp authors
//
// constants.h — single home for the M1 DSP constants (TS §3.6, §3.8, §5).
// Values are duplicated nowhere else; each one is tied to the contract
// section that fixes it.

#pragma once

namespace tryhard::dsp
{
// Parameter smoothing: every continuous control glides over 20 ms
// (TS §5). Gain-like smoothers use the wider 1e-6 snap epsilon so neutral
// 0 dB settings land on exact 1.0 (bit-exact bypass); the default 1e-7
// covers general-purpose smoothers (release time, link).
inline constexpr double kSmoothingMs = 20.0;
inline constexpr double kDefaultSnapEps = 1.0e-7;
inline constexpr double kGainSnapEps = 1.0e-6;

// Peak limiter lookahead: 1.5 ms preview window (FR-4, TS §3.6).
inline constexpr double kLookaheadMs = 1.5;

// Meter detectors: 300 ms dB release, −60 dB numeric/bar display floor
// (FR-26/27, TS §3.8).
inline constexpr double kMeterReleaseMs = 300.0;
inline constexpr double kMeterFloorDb = -60.0;

// Contract defaults (FR-11): ceiling 0 dBFS, release 100 ms, link 100 %,
// Character Smooth (index 2).
inline constexpr double kDefaultCeilingDb = 0.0;
inline constexpr double kDefaultReleaseMs = 100.0;
inline constexpr double kDefaultLinkPercent = 100.0;
inline constexpr int kDefaultCharacterIndex = 2;

// Limiter release character geometry: p for Aggressive, Quick, Smooth,
// Calm (TS §3.6). The release time R is the 63.2 % dB recovery time for
// every position; p shapes the curve.
inline constexpr int kNumCharacters = 4;
inline constexpr double kCharacterP[kNumCharacters]
    = { 1.0, 1.25, 1.5, 2.0 };

// Magnitude guard used before taking log10 of a sample magnitude in the
// limiter detector (TS §3.6) and meter detectors (TS §3.8).
inline constexpr double kMagnitudeGuard = 1.0e-12;
}
