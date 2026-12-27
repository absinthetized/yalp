// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 yalp authors
//
// parameters.h — TryHard's single parameter-ID table and APVTS layout.
//
// The processor owns the resulting AudioProcessorValueTreeState; tests
// and the editor look parameters up by the IDs defined in parameters.cpp.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace tryhard
{
// Builds the APVTS parameter layout from the single TS §5 table
// (IDs, ranges, defaults, units, automation flags, choice labels).
juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
}
