// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 yalp authors
//
// state.h — TryHard session state codec (version 1).
//
// State is the APVTS value tree plus a `stateVersion` property. Version 1
// contains parameters only (including zoom) — no DSP/meter state (TS §4,
// §5). The codec is JUCE-side because APVTS serializes a juce::ValueTree.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace tryhard::state
{
inline constexpr int kVersion = 1;
inline constexpr const char* kTreeType = "STATE";

// Takes the caller's tree copy (typically apvts.copyState()), stamps
// `stateVersion = kVersion` on it, and returns JUCE's XML-to-binary
// session blob.
juce::MemoryBlock encode (juce::ValueTree tree);

// Parses a session blob, requires the STATE root and stateVersion == 1.
// Returns false for malformed blobs, wrong root tags, missing or unknown
// versions — the caller must then keep its current state untouched.
bool decode (const void* data, int sizeInBytes, juce::ValueTree& out);
}
