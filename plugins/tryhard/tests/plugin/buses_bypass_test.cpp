// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 yalp authors
//
// tests/plugin/buses_bypass_test.cpp — TryHard M0 RED assertions for the
// mono/stereo main bus rule (TS §3.1, FR-22) and bit-exact host bypass
// (TS §3.1, FR-10).

#include <catch2/catch_test_macros.hpp>

#include "plugin/TryHardProcessor.h"

#include <array>
#include <cstdint>
#include <cstring>

namespace
{
juce::AudioProcessor::BusesLayout makeLayout (juce::AudioChannelSet input,
                                              juce::AudioChannelSet output)
{
    juce::AudioProcessor::BusesLayout layout;
    layout.inputBuses.add (input);
    layout.outputBuses.add (output);
    return layout;
}

std::uint32_t bitsOf (float value)
{
    std::uint32_t bits = 0;
    std::memcpy (&bits, &value, sizeof (bits));
    return bits;
}

float floatOf (std::uint32_t bits)
{
    float value = 0.0f;
    std::memcpy (&value, &bits, sizeof (value));
    return value;
}

void checkSamplesUntouched (juce::AudioChannelSet channels, bool useHostBypass)
{
    TryHardProcessor processor;
    // Non-fatal so the sample comparison still runs in the RED scaffold,
    // where the bus-layout stub returns false.
    CHECK (processor.setBusesLayout (makeLayout (channels, channels)));
    processor.prepareToPlay (48000.0, 64);

    constexpr int numSamples = 64;
    const std::array<std::uint32_t, 12> patterns {
        0x00000000u, 0x80000000u, 0x00000001u, 0x80000001u,
        0x3f800000u, 0xbf800000u, 0x7f7fffffu, 0xff7fffffu,
        0x7f800000u, 0xff800000u, 0x7fc00000u, 0x40490fdbu
    };

    const int numChannels = channels.size();
    juce::AudioBuffer<float> buffer (numChannels, numSamples);
    std::array<std::array<std::uint32_t, numSamples>, 2> expected {};
    for (int ch = 0; ch < numChannels; ++ch)
    {
        for (int s = 0; s < numSamples; ++s)
        {
            const auto bits = patterns[static_cast<size_t> (s + ch * 3)
                                       % patterns.size()];
            buffer.setSample (ch, s, floatOf (bits));
            expected[static_cast<size_t> (ch)][static_cast<size_t> (s)] = bits;
        }
    }

    juce::MidiBuffer midi;
    if (useHostBypass)
        processor.processBlockBypassed (buffer, midi);
    else
        processor.processBlock (buffer, midi);

    for (int ch = 0; ch < numChannels; ++ch)
        for (int s = 0; s < numSamples; ++s)
            CHECK (bitsOf (buffer.getSample (ch, s))
                   == expected[static_cast<size_t> (ch)]
                              [static_cast<size_t> (s)]);
}

void checkHostBypass (juce::AudioChannelSet channels)
{
    checkSamplesUntouched (channels, true);
}
}

TEST_CASE ("buses: one main input and output, mono/stereo only", "[buses]")
{
    TryHardProcessor processor;

    CHECK (processor.getBusCount (true) == 1);
    CHECK (processor.getBusCount (false) == 1);
    REQUIRE (processor.getBus (true, 0) != nullptr);
    REQUIRE (processor.getBus (false, 0) != nullptr);

    CHECK (processor.getBus (true, 0)->getName() == "Input");
    CHECK (processor.getBus (false, 0)->getName() == "Output");
    CHECK (processor.getBus (true, 0)->getDefaultLayout()
           == juce::AudioChannelSet::stereo());
    CHECK (processor.getBus (false, 0)->getDefaultLayout()
           == juce::AudioChannelSet::stereo());

    CHECK (processor.isBusesLayoutSupported (
        makeLayout (juce::AudioChannelSet::mono(), juce::AudioChannelSet::mono())));
    CHECK (processor.isBusesLayoutSupported (
        makeLayout (juce::AudioChannelSet::stereo(), juce::AudioChannelSet::stereo())));
    CHECK_FALSE (processor.isBusesLayoutSupported (
        makeLayout (juce::AudioChannelSet::mono(), juce::AudioChannelSet::stereo())));
    CHECK_FALSE (processor.isBusesLayoutSupported (
        makeLayout (juce::AudioChannelSet::stereo(), juce::AudioChannelSet::mono())));
    CHECK_FALSE (processor.isBusesLayoutSupported (
        makeLayout (juce::AudioChannelSet::create5point1(),
                    juce::AudioChannelSet::create5point1())));

    juce::AudioProcessor::BusesLayout emptyLayout;
    CHECK_FALSE (processor.isBusesLayoutSupported (emptyLayout));
    CHECK_FALSE (processor.isBusesLayoutSupported (
        makeLayout (juce::AudioChannelSet::disabled(),
                    juce::AudioChannelSet::stereo())));
    CHECK_FALSE (processor.isBusesLayoutSupported (
        makeLayout (juce::AudioChannelSet::stereo(),
                    juce::AudioChannelSet::disabled())));
}

TEST_CASE ("bypass: no internal bypass control and bit-exact host bypass", "[bypass]")
{
    TryHardProcessor processor;
    CHECK (processor.getBypassParameter() == nullptr);
    for (auto* param : processor.getParameters())
    {
        auto* withId = dynamic_cast<juce::AudioProcessorParameterWithID*> (param);
        REQUIRE (withId != nullptr);
        CHECK_FALSE (withId->paramID.containsIgnoreCase ("bypass"));
    }

    checkHostBypass (juce::AudioChannelSet::mono());
    checkHostBypass (juce::AudioChannelSet::stereo());
}

TEST_CASE ("M0 pass-through: processBlock leaves samples untouched", "[bypass]")
{
    // M0 has no DSP stages; this pins the scaffold until M1 adds them.
    checkSamplesUntouched (juce::AudioChannelSet::mono(), false);
    checkSamplesUntouched (juce::AudioChannelSet::stereo(), false);
}
