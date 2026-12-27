// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 yalp authors
//
// parameters.h — TryHard's single parameter-ID table and APVTS layout.
//
// The full table lands with the GREEN commit of TryHard M0; this RED
// scaffold declares the layout entry point the processor and tests use.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace tryhard
{
// Builds the APVTS parameter layout from the single TS §5 table
// (IDs, ranges, defaults, units, automation flags, choice labels).
juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
}
