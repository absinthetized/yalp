// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 yalp authors
//
// Test framework placeholder (M0 per m0-plan): proves Catch2 is wired and
// the sanitizer lane executes test binaries. DSP tests arrive with the
// later milestones (tests/dsp/*, TS §7).
#include <catch2/catch_test_macros.hpp>

#include <cmath>

TEST_CASE ("framework: arithmetic sanity", "[framework]")
{
    REQUIRE (1 + 1 == 2);
}

TEST_CASE ("framework: deterministic float compare", "[framework]")
{
    // DSP assertions use tolerance-based compares (TS §7); this only
    // proves Catch2 sees the classic float accumulation error.
    const float a = 0.1f + 0.2f;
    CHECK (std::abs (a - 0.3f) < 1.0e-6f);
}
