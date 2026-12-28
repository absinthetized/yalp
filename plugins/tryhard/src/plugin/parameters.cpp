// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 yalp authors

#include "plugin/parameters.h"

namespace
{
using Layout = juce::AudioProcessorValueTreeState::ParameterLayout;

// JUCE parameter IDs carry a version hint (the second field of the
// ParameterID). It tells hosts whether an old automation lane still
// matches the same parameter after a session is reloaded. TryHard M0
// starts every parameter at version 1 (TS §5); a future incompatible
// range/meaning change bumps just that parameter's hint.
juce::ParameterID parameterId (const char* id)
{
    return { id, 1 };
}

void addFloat (Layout& layout,
               const char* id,
               const char* name,
               juce::NormalisableRange<float> range,
               float defaultValue,
               const char* label,
               bool automatable)
{
    // Attributes are JUCE's way of attaching display metadata and host
    // capabilities to a parameter. `withAutomatable` decides whether the
    // host may draw an automation lane for it.
    const auto attributes = juce::AudioParameterFloatAttributes()
                                .withLabel (label)
                                .withAutomatable (automatable);

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        parameterId (id), name, range, defaultValue, attributes));
}

void addBool (Layout& layout, const char* id, const char* name, bool defaultValue)
{
    const auto attributes = juce::AudioParameterBoolAttributes()
                                .withAutomatable (false);

    layout.add (std::make_unique<juce::AudioParameterBool> (
        parameterId (id), name, defaultValue, attributes));
}

void addChoice (Layout& layout,
                const char* id,
                const char* name,
                juce::StringArray choices,
                int defaultIndex)
{
    const auto attributes = juce::AudioParameterChoiceAttributes()
                                .withAutomatable (false);

    layout.add (std::make_unique<juce::AudioParameterChoice> (
        parameterId (id), name, std::move (choices), defaultIndex, attributes));
}
}

namespace tryhard
{
juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    // Single source of truth for the TS §5 table: IDs, display names,
    // ranges, defaults, units and automation flags. The APVTS (constructed
    // in TryHardProcessor) turns each entry into an atomic value the audio
    // thread can read lock-free, and gives the host the same list.
    Layout layout;

    // Declaration order follows the TS §5 table (hosts and tests see the
    // same order). FR-21: only the four parameters marked automatable
    // below expose automation lanes; the rest are switches/UI controls.
    addFloat (layout, "global_gain", "Global Gain",
              juce::NormalisableRange<float> (-24.0f, 24.0f, 0.01f),
              0.0f, "dB", true);
    addFloat (layout, "side_trim", "Side Trim",
              juce::NormalisableRange<float> (-3.0f, 3.0f, 0.01f),
              0.0f, "dB", true);
    addFloat (layout, "ws_steepness", "Steepness",
              juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f),
              0.0f, "%", true);
    addBool (layout, "clip_enable", "Clipper", false);
    addChoice (layout, "lim_mode", "Mode",
               { "Peak", "True Peak" }, 0);
    addFloat (layout, "lim_ceiling", "Ceiling",
              juce::NormalisableRange<float> (-3.0f, 0.0f, 0.01f),
              0.0f, "dBFS", false);

    // Release is a logarithmic control: the musical midpoint (100 ms)
    // sits at normalized 0.5, so dragging across the range feels even
    // across 10–1000 ms (TS §5).
    juce::NormalisableRange<float> releaseRange (10.0f, 1000.0f);
    releaseRange.setSkewForCentre (100.0f);
    addFloat (layout, "lim_release", "Release", releaseRange,
              100.0f, "ms", false);

    // Character is a discrete four-position release geometry selector
    // (FR-18); non-automatable like lim_mode (FR-21).
    addChoice (layout, "lim_character", "Character",
               { "Aggressive", "Quick", "Smooth", "Calm" }, 2);

    addFloat (layout, "lim_link", "Link",
              juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f),
              100.0f, "%", true);
    addChoice (layout, "zoom", "Zoom",
               { "75%", "100%", "125%", "150%", "200%" }, 1);

    return layout;
}
}
