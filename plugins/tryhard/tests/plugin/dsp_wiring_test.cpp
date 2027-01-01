// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 yalp authors
//
// tests/plugin/dsp_wiring_test.cpp — TryHard M1 C6 RED assertions for the
// JUCE processor/DSP wiring (TS §3.1, §3.6, §3.8, m1-plan "tryhard.wiring").
//
// Owner-reviewed assertions:
//   W1. Latency is max(1, lround(0.0015*fs)) after setBusesLayout and
//       prepareToPlay at 44.1/48/96/192 kHz mono/stereo, plus a
//       representative 48 kHz stereo sweep over Peak/True Peak,
//       clip_enable on/off and ws_steepness 0/100 (M1 always reports L).
//   W2. processBlock applies Global Gain, ceiling and limiter: +6 dB
//       scales a below-ceiling tone; a -3 dBFS ceiling holds on an
//       over-ceiling tone; defaults pass below-ceiling delayed by L
//       bit-exact; True Peak matches Peak bit-exact; clip_enable and
//       ws_steepness are audio-inert; lim_character reaches the limiter
//       (Calm recovers more slowly just after a peak than Aggressive).
//   W3. Bus/layout: mono is Side-Trim inert (bit-identical to 0 dB
//       side trim, parameter retained, isMonoBus true); stereo applies
//       Side Trim and isMonoBus false; layout change + re-prepare updates
//       the flag and clears state; mono sum invariant holds below ceiling.
//   W4. State load: loaded gain applies immediately from sample 0 with
//       delay lines cleared, loaded Character applies, and split-block
//       batching matches a processor prepared with the same state fed
//       whole, bit-identically.
//   W5. Oversized host block equals prepared-size chunking bit-identically
//       and stays ceiling-safe.
//   W6. Meter accessors reflect an over-ceiling block; hold reset is
//       consumed at the next block; lim_mode switch clears hold; host
//       bypass is bit-exact and leaves meters/state unchanged; reading
//       meters does not alter audio.
//   W7. Repeated fresh processing is bit-identical; setStateInformation
//       resets DSP only for accepted blobs (rejected blobs leave state
//       continuous).

#include <catch2/catch_test_macros.hpp>

#include "plugin/TryHardProcessor.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <utility>
#include <vector>

namespace
{
constexpr double kPi = 3.141592653589793;

bool bitEqual (float a, float b) noexcept
{
    return std::bit_cast<std::uint32_t> (a) == std::bit_cast<std::uint32_t> (b);
}

double dbToLinear (double db)
{
    return std::pow (10.0, db / 20.0);
}

int expectedLatency (double sampleRate)
{
    return std::max (1, static_cast<int> (std::lround (0.0015 * sampleRate)));
}

struct Lcg
{
    std::uint32_t state;

    std::uint32_t next() noexcept
    {
        state = 1664525u * state + 1013904223u;
        return state;
    }

    double unit() noexcept
    {
        return static_cast<double> (next() >> 8) * (1.0 / 16777216.0);
    }

    double bipolar() noexcept
    {
        return unit() * 2.0 - 1.0;
    }
};

void setPhysicalValue (TryHardProcessor& processor, const char* id, float value)
{
    auto* param = processor.getApvts().getParameter (id);
    REQUIRE (param != nullptr);
    param->setValueNotifyingHost (param->convertTo0to1 (value));
}

float rawValue (TryHardProcessor& processor, const char* id)
{
    auto* value = processor.getApvts().getRawParameterValue (id);
    REQUIRE (value != nullptr);
    return value->load();
}

juce::AudioProcessor::BusesLayout makeLayout (juce::AudioChannelSet channels)
{
    juce::AudioProcessor::BusesLayout layout;
    layout.inputBuses.add (channels);
    layout.outputBuses.add (channels);
    return layout;
}

void prepareProcessor (TryHardProcessor& processor,
                       juce::AudioChannelSet channels,
                       double sampleRate,
                       int blockSize)
{
    REQUIRE (processor.setBusesLayout (makeLayout (channels)));
    processor.prepareToPlay (sampleRate, blockSize);
}

void processWhole (TryHardProcessor& processor, juce::AudioBuffer<float>& buffer)
{
    juce::MidiBuffer midi;
    processor.processBlock (buffer, midi);
}

void processChunks (TryHardProcessor& processor,
                    juce::AudioBuffer<float>& buffer,
                    int chunkSize)
{
    juce::MidiBuffer midi;
    const int numChannels = buffer.getNumChannels();
    const int total = buffer.getNumSamples();
    for (int start = 0; start < total; start += chunkSize)
    {
        const int length = std::min (chunkSize, total - start);
        juce::AudioBuffer<float> view (buffer.getArrayOfWritePointers(),
                                       numChannels, start, length);
        processor.processBlock (view, midi);
    }
}

bool buffersBitEqual (const juce::AudioBuffer<float>& a,
                      const juce::AudioBuffer<float>& b)
{
    if (a.getNumChannels() != b.getNumChannels()
        || a.getNumSamples() != b.getNumSamples())
        return false;
    for (int c = 0; c < a.getNumChannels(); ++c)
        for (int i = 0; i < a.getNumSamples(); ++i)
            if (! bitEqual (a.getSample (c, i), b.getSample (c, i)))
                return false;
    return true;
}

// Checks output[ch][n] == 0 for n < latency and
// output[ch][n] == input[ch][n - latency] bit-exact afterwards.
bool delayedBitExact (const juce::AudioBuffer<float>& input,
                      const juce::AudioBuffer<float>& output,
                      int latency)
{
    if (input.getNumChannels() != output.getNumChannels()
        || input.getNumSamples() != output.getNumSamples())
        return false;
    for (int c = 0; c < input.getNumChannels(); ++c)
        for (int i = 0; i < input.getNumSamples(); ++i)
        {
            const float expected = i >= latency
                                       ? input.getSample (c, i - latency)
                                       : 0.0f;
            if (! bitEqual (output.getSample (c, i), expected))
                return false;
        }
    return true;
}

double maxAbsLevel (const juce::AudioBuffer<float>& buffer,
                    int startSample,
                    int numSamples)
{
    double maxAbs = 0.0;
    for (int c = 0; c < buffer.getNumChannels(); ++c)
        for (int i = startSample; i < startSample + numSamples; ++i)
            maxAbs = std::max (maxAbs,
                               std::abs (static_cast<double> (
                                   buffer.getSample (c, i))));
    return maxAbs;
}

struct StateSpec
{
    float globalGain = 0.0f;
    float sideTrim = 0.0f;
    float ceiling = 0.0f;
    float character = 2.0f;
};

juce::MemoryBlock makeStateBlob (const StateSpec& spec)
{
    TryHardProcessor donor;
    setPhysicalValue (donor, "global_gain", spec.globalGain);
    setPhysicalValue (donor, "side_trim", spec.sideTrim);
    setPhysicalValue (donor, "lim_ceiling", spec.ceiling);
    setPhysicalValue (donor, "lim_character", spec.character);
    juce::MemoryBlock blob;
    donor.getStateInformation (blob);
    REQUIRE (blob.getSize() > 0);
    return blob;
}
}

TEST_CASE ("wiring: latency is L for every layout, rate and representative control state", "[wiring]")
{
    // Every rate x layout at default controls (latency is geometry).
    for (const double sampleRate : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        const int latency = expectedLatency (sampleRate);
        for (const auto& channels : { juce::AudioChannelSet::mono(),
                                      juce::AudioChannelSet::stereo() })
        {
            TryHardProcessor processor;
            prepareProcessor (processor, channels, sampleRate, 256);
            CHECK (processor.getLatencySamples() == latency);
        }
    }

    // Representative 48 kHz stereo sweep over mode and M1-inert controls.
    const int latency48 = expectedLatency (48000.0);
    for (const float mode : { 0.0f, 1.0f })
    {
        for (const float clip : { 0.0f, 1.0f })
        {
            for (const float steepness : { 0.0f, 100.0f })
            {
                TryHardProcessor processor;
                setPhysicalValue (processor, "lim_mode", mode);
                setPhysicalValue (processor, "clip_enable", clip);
                setPhysicalValue (processor, "ws_steepness", steepness);
                prepareProcessor (processor, juce::AudioChannelSet::stereo(),
                                  48000.0, 256);
                CHECK (processor.getLatencySamples() == latency48);
            }
        }
    }
}

TEST_CASE ("wiring: processBlock runs Global Gain, ceiling and limiter, ignores M1-inert controls", "[wiring]")
{
    constexpr double sampleRate = 48000.0;
    const int latency = expectedLatency (sampleRate);
    const double omega = 2.0 * kPi * 1000.0 / sampleRate;

    // +6 dB scales a below-ceiling tone by 10^(6/20), latency-aligned.
    {
        TryHardProcessor processor;
        setPhysicalValue (processor, "global_gain", 6.0f);
        prepareProcessor (processor, juce::AudioChannelSet::stereo(),
                          sampleRate, 2048);

        constexpr int total = 1024;
        juce::AudioBuffer<float> input (2, total);
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < total; ++i)
                input.setSample (c, i,
                                 static_cast<float> (0.25 * std::sin (omega * i)));
        juce::AudioBuffer<float> output (input);
        processWhole (processor, output);

        const double gain = dbToLinear (6.0);
        bool zeros = true;
        double maxDiff = 0.0;
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < total; ++i)
            {
                if (i < latency
                    && ! bitEqual (output.getSample (c, i), 0.0f))
                    zeros = false;
                if (i >= latency)
                    maxDiff = std::max (
                        maxDiff,
                        std::abs (static_cast<double> (output.getSample (c, i))
                                  - gain * static_cast<double> (
                                        input.getSample (c, i - latency))));
            }
        CHECK (zeros);
        CHECK (maxDiff <= 1.0e-5);
    }

    // -3 dBFS ceiling holds on an over-ceiling tone.
    {
        TryHardProcessor processor;
        setPhysicalValue (processor, "global_gain", 6.0f);
        setPhysicalValue (processor, "lim_ceiling", -3.0f);
        prepareProcessor (processor, juce::AudioChannelSet::stereo(),
                          sampleRate, 2048);

        constexpr int total = 1024;
        juce::AudioBuffer<float> buffer (2, total);
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < total; ++i)
                buffer.setSample (c, i,
                                  static_cast<float> (0.8 * std::sin (omega * i)));
        processWhole (processor, buffer);

        const float ceiling = static_cast<float> (dbToLinear (-3.0));
        bool safe = true;
        double maxAbsOut = 0.0;
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < total; ++i)
            {
                const float y = buffer.getSample (c, i);
                if (! std::isfinite (y) || std::abs (y) > ceiling)
                    safe = false;
                maxAbsOut = std::max (
                    maxAbsOut, std::abs (static_cast<double> (y)));
            }
        CHECK (safe);
        CHECK (maxAbsOut >= 0.99 * static_cast<double> (ceiling));
    }

    // Defaults pass a below-ceiling signal delayed by L bit-exact.
    {
        TryHardProcessor processor;
        prepareProcessor (processor, juce::AudioChannelSet::stereo(),
                          sampleRate, 1024);

        constexpr int total = 1000;
        juce::AudioBuffer<float> input (2, total);
        for (int i = 0; i < total; ++i)
        {
            input.setSample (0, i,
                             static_cast<float> (0.5 * std::sin (omega * i)));
            input.setSample (1, i, static_cast<float> (
                                       0.35 * std::sin (1.5 * omega * i + 0.4)));
        }
        juce::AudioBuffer<float> output (input);
        processWhole (processor, output);
        CHECK (delayedBitExact (input, output, latency));
    }

    // Shared loud stereo noise buffer for the M1-inert comparisons.
    constexpr int loudSize = 1024;
    juce::AudioBuffer<float> loudInput (2, loudSize);
    {
        Lcg rngL { 0x1a2b3c4du };
        Lcg rngR { 0x5e6f7a8bu };
        for (int i = 0; i < loudSize; ++i)
        {
            loudInput.setSample (0, i,
                                 static_cast<float> (0.9 * rngL.bipolar()));
            loudInput.setSample (1, i,
                                 static_cast<float> (0.9 * rngR.bipolar()));
        }
    }

    const auto renderLoud = [&] (float mode, float clip, float steepness)
    {
        TryHardProcessor processor;
        setPhysicalValue (processor, "global_gain", 6.0f);
        setPhysicalValue (processor, "lim_ceiling", -3.0f);
        setPhysicalValue (processor, "lim_mode", mode);
        setPhysicalValue (processor, "clip_enable", clip);
        setPhysicalValue (processor, "ws_steepness", steepness);
        prepareProcessor (processor, juce::AudioChannelSet::stereo(),
                          sampleRate, 2048);
        juce::AudioBuffer<float> output (loudInput);
        processWhole (processor, output);
        return output;
    };

    // True Peak selection runs the Peak path bit-identically in M1.
    CHECK (buffersBitEqual (renderLoud (0.0f, 0.0f, 0.0f),
                            renderLoud (1.0f, 0.0f, 0.0f)));

    // True Peak mode reads the sample peak in M1: an fs/4 sine at 45 deg
    // with 0.5 amplitude has sample peak 0.5/sqrt(2) (~ -9.03 dB) even
    // though its inter-sample peak is 0.5 (M4 adds the 4x monitor).
    {
        const auto renderPeakMeters = [&] (float mode)
        {
            TryHardProcessor processor;
            setPhysicalValue (processor, "lim_mode", mode);
            prepareProcessor (processor, juce::AudioChannelSet::stereo(),
                              sampleRate, 1024);

            juce::AudioBuffer<float> buffer (2, 512);
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < buffer.getNumSamples(); ++i)
                    buffer.setSample (
                        c, i,
                        static_cast<float> (0.5 * std::sin (
                            0.25 * kPi + 0.5 * kPi * i)));
            processWhole (processor, buffer);
            return std::pair<float, float> {
                processor.getOutputPeakBarDb(),
                processor.getOutputPeakHoldDb()
            };
        };

        const double samplePeakDb
            = 20.0 * std::log10 (0.5 * std::sqrt (2.0) / 2.0);
        const auto peakMode = renderPeakMeters (0.0f);
        const auto truePeakMode = renderPeakMeters (1.0f);
        CHECK (std::abs (static_cast<double> (peakMode.first)
                         - samplePeakDb) <= 0.05);
        CHECK (std::abs (static_cast<double> (truePeakMode.first)
                         - samplePeakDb) <= 0.05);
        CHECK (std::abs (static_cast<double> (truePeakMode.second)
                         - samplePeakDb) <= 0.05);
        CHECK (bitEqual (peakMode.first, truePeakMode.first));
        CHECK (bitEqual (peakMode.second, truePeakMode.second));
    }

    // clip_enable and ws_steepness are audio-inert in M1.
    const auto baseline = renderLoud (0.0f, 0.0f, 0.0f);
    CHECK (buffersBitEqual (baseline, renderLoud (0.0f, 1.0f, 0.0f)));
    CHECK (buffersBitEqual (baseline, renderLoud (0.0f, 0.0f, 100.0f)));
    CHECK (buffersBitEqual (baseline, renderLoud (0.0f, 1.0f, 50.0f)));

    // lim_character reaches the limiter: after a 2.0 peak into DC 0.25
    // with release 100 ms, at t = 0.5 R the Calm curve (p = 2) has more
    // remaining reduction than Aggressive (p = 1).
    {
        const auto renderCharacter = [&] (float character)
        {
            TryHardProcessor processor;
            setPhysicalValue (processor, "lim_character", character);
            setPhysicalValue (processor, "lim_release", 100.0f);
            setPhysicalValue (processor, "lim_ceiling", 0.0f);
            prepareProcessor (processor, juce::AudioChannelSet::mono(),
                              sampleRate, 4096);

            constexpr int total = 3000;
            juce::AudioBuffer<float> buffer (1, total);
            buffer.setSample (0, 0, 2.0f);
            for (int i = 1; i < total; ++i)
                buffer.setSample (0, i, 0.25f);
            processWhole (processor, buffer);
            return buffer;
        };

        const auto aggressive = renderCharacter (0.0f);
        const auto calm = renderCharacter (3.0f);

        const int releaseStart = latency + 1;
        const int t = static_cast<int> (0.5 * 0.1 * sampleRate); // 2400
        const int n = releaseStart + t;
        REQUIRE (n < aggressive.getNumSamples());

        const double d0 = 20.0 * std::log10 (2.0);
        const double ratio = static_cast<double> (t) / (0.1 * sampleRate);
        const double expectedAggressive
            = 0.25 * dbToLinear (-d0 * std::exp (-std::pow (ratio, 1.0)));
        const double expectedCalm
            = 0.25 * dbToLinear (-d0 * std::exp (-std::pow (ratio, 2.0)));

        const double measuredAggressive = aggressive.getSample (0, n);
        const double measuredCalm = calm.getSample (0, n);
        CHECK (measuredCalm < measuredAggressive - 0.005);
        CHECK (std::abs (measuredAggressive - expectedAggressive) <= 1.0e-4);
        CHECK (std::abs (measuredCalm - expectedCalm) <= 1.0e-4);
    }
}

TEST_CASE ("wiring: mono bus ignores Side Trim, stereo applies it, layout change updates flag and state", "[wiring]")
{
    constexpr double sampleRate = 48000.0;
    const int latency = expectedLatency (sampleRate);
    const double omega = 2.0 * kPi * 1000.0 / sampleRate;

    // Mono: side trim is bit-exact inert while the parameter is retained.
    {
        TryHardProcessor off;
        prepareProcessor (off, juce::AudioChannelSet::mono(), sampleRate, 512);
        TryHardProcessor on;
        setPhysicalValue (on, "side_trim", 3.0f);
        prepareProcessor (on, juce::AudioChannelSet::mono(), sampleRate, 512);

        CHECK (off.isMonoBus());
        CHECK (on.isMonoBus());
        CHECK (std::abs (rawValue (on, "side_trim") - 3.0f) <= 1.0e-3f);

        juce::AudioBuffer<float> input (1, 512);
        for (int i = 0; i < input.getNumSamples(); ++i)
            input.setSample (0, i,
                             static_cast<float> (0.4 * std::sin (omega * i)));
        juce::AudioBuffer<float> outOff (input);
        juce::AudioBuffer<float> outOn (input);
        processWhole (off, outOff);
        processWhole (on, outOn);
        CHECK (buffersBitEqual (outOff, outOn));
    }

    // Stereo: the side matrix applies.
    {
        TryHardProcessor processor;
        setPhysicalValue (processor, "side_trim", 3.0f);
        prepareProcessor (processor, juce::AudioChannelSet::stereo(),
                          sampleRate, 512);
        CHECK_FALSE (processor.isMonoBus());

        constexpr int total = 256;
        juce::AudioBuffer<float> input (2, total);
        input.clear();
        for (int i = 0; i < total; ++i)
        {
            input.setSample (0, i, 0.5f);
            input.setSample (1, i, 0.1f);
        }
        juce::AudioBuffer<float> output (input);
        processWhole (processor, output);

        const double k = dbToLinear (3.0);
        const double expectedLeft = 0.5 * (0.5 + 0.1) + k * 0.5 * (0.5 - 0.1);
        const double expectedRight = 0.5 * (0.5 + 0.1) - k * 0.5 * (0.5 - 0.1);
        bool zeros = true;
        double maxDiff = 0.0;
        for (int i = 0; i < total; ++i)
        {
            if (i < latency)
            {
                if (! bitEqual (output.getSample (0, i), 0.0f)
                    || ! bitEqual (output.getSample (1, i), 0.0f))
                    zeros = false;
            }
            else
            {
                maxDiff = std::max (
                    maxDiff,
                    std::abs (static_cast<double> (output.getSample (0, i))
                              - expectedLeft));
                maxDiff = std::max (
                    maxDiff,
                    std::abs (static_cast<double> (output.getSample (1, i))
                              - expectedRight));
            }
        }
        CHECK (zeros);
        CHECK (maxDiff <= 1.0e-5);
    }

    // Changing layout + re-prepare updates isMonoBus and clears DSP state.
    {
        TryHardProcessor processor;
        setPhysicalValue (processor, "side_trim", 3.0f);
        setPhysicalValue (processor, "lim_ceiling", -3.0f);
        prepareProcessor (processor, juce::AudioChannelSet::stereo(),
                          sampleRate, 256);
        CHECK_FALSE (processor.isMonoBus());

        juce::AudioBuffer<float> loud (2, 256);
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < 256; ++i)
                loud.setSample (c, i, 1.5f);
        processWhole (processor, loud);

        processor.releaseResources();
        REQUIRE (processor.setBusesLayout (
            makeLayout (juce::AudioChannelSet::mono())));
        processor.prepareToPlay (sampleRate, 256);
        CHECK (processor.isMonoBus());
        CHECK (std::abs (rawValue (processor, "side_trim") - 3.0f)
               <= 1.0e-3f);

        juce::AudioBuffer<float> input (1, 256);
        for (int i = 0; i < input.getNumSamples(); ++i)
            input.setSample (0, i,
                             static_cast<float> (0.4 * std::sin (omega * i)));
        juce::AudioBuffer<float> output (input);
        processWhole (processor, output);
        CHECK (delayedBitExact (input, output, latency));
    }

    // Mono sum invariant holds on the stereo output below ceiling.
    {
        TryHardProcessor processor;
        setPhysicalValue (processor, "side_trim", -3.0f);
        prepareProcessor (processor, juce::AudioChannelSet::stereo(),
                          sampleRate, 1024);

        constexpr int total = 1024;
        juce::AudioBuffer<float> input (2, total);
        for (int i = 0; i < total; ++i)
        {
            input.setSample (0, i,
                             static_cast<float> (0.3 * std::sin (omega * i)));
            input.setSample (1, i, static_cast<float> (
                                       0.25 * std::sin (1.5 * omega * i + 0.5)));
        }
        juce::AudioBuffer<float> output (input);
        processWhole (processor, output);

        double maxErr = 0.0;
        for (int i = latency; i < total; ++i)
        {
            const double outSum = static_cast<double> (output.getSample (0, i))
                                  + static_cast<double> (output.getSample (1, i));
            const double inSum
                = static_cast<double> (input.getSample (0, i - latency))
                  + static_cast<double> (input.getSample (1, i - latency));
            maxErr = std::max (maxErr, std::abs (outSum - inSum));
        }
        CHECK (maxErr <= 1.0e-5);
    }
}

TEST_CASE ("wiring: state load snaps gain and Character, clears delay, split batches match whole", "[wiring]")
{
    constexpr double sampleRate = 48000.0;
    const int latency = expectedLatency (sampleRate);
    const auto blob = makeStateBlob ({ 6.0f, 3.0f, -1.0f, 3.0f });

    // Loaded gain applies immediately from sample 0 after a dirty block;
    // delay lines are cleared (first L samples zero).
    {
        TryHardProcessor processor;
        prepareProcessor (processor, juce::AudioChannelSet::stereo(),
                          sampleRate, 512);
        juce::AudioBuffer<float> dirty (2, 128);
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < 128; ++i)
                dirty.setSample (c, i, 1.5f);
        processWhole (processor, dirty);

        processor.setStateInformation (blob.getData(),
                                       static_cast<int> (blob.getSize()));

        constexpr int total = 512;
        juce::AudioBuffer<float> input (2, total);
        for (int i = 0; i < total; ++i)
        {
            input.setSample (0, i, 0.2f);
            input.setSample (1, i, 0.2f);
        }
        juce::AudioBuffer<float> output (input);
        processWhole (processor, output);

        const double expected = 0.2 * dbToLinear (6.0);
        bool zeros = true;
        double maxDiff = 0.0;
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < total; ++i)
            {
                if (i < latency
                    && ! bitEqual (output.getSample (c, i), 0.0f))
                    zeros = false;
                if (i >= latency)
                    maxDiff = std::max (
                        maxDiff,
                        std::abs (static_cast<double> (output.getSample (c, i))
                                  - expected));
            }
        CHECK (zeros);
        CHECK (maxDiff <= 1.0e-5);
        CHECK (std::abs (static_cast<double> (output.getSample (0, latency))
                         - expected) <= 1.0e-5);
    }

    // Loaded Character applies from the loaded state: Calm release curve.
    {
        const auto calmBlob = makeStateBlob ({ 0.0f, 0.0f, 0.0f, 3.0f });
        TryHardProcessor processor;
        prepareProcessor (processor, juce::AudioChannelSet::mono(),
                          sampleRate, 4096);
        processor.setStateInformation (calmBlob.getData(),
                                       static_cast<int> (calmBlob.getSize()));

        constexpr int total = 3000;
        juce::AudioBuffer<float> buffer (1, total);
        buffer.setSample (0, 0, 2.0f);
        for (int i = 1; i < total; ++i)
            buffer.setSample (0, i, 0.25f);
        processWhole (processor, buffer);

        const int n = latency + 1 + static_cast<int> (0.5 * 0.1 * sampleRate);
        const double d0 = 20.0 * std::log10 (2.0);
        const double ratio = 0.5;
        const double expected
            = 0.25 * dbToLinear (-d0 * std::exp (-std::pow (ratio, 2.0)));
        CHECK (std::abs (static_cast<double> (buffer.getSample (0, n))
                         - expected) <= 1.0e-4);
    }

    // Whole-buffer batching equals split blocks from the same loaded state.
    {
        constexpr int total = 400;
        juce::AudioBuffer<float> input (2, total);
        Lcg rngL { 0x0badc0deu };
        Lcg rngR { 0x0feedfaceu };
        for (int i = 0; i < total; ++i)
        {
            input.setSample (0, i,
                             static_cast<float> (0.7 * rngL.bipolar()));
            input.setSample (1, i,
                             static_cast<float> (0.7 * rngR.bipolar()));
        }

        // Whole: fresh processor prepared with that state as parameters.
        TryHardProcessor whole;
        setPhysicalValue (whole, "global_gain", 6.0f);
        setPhysicalValue (whole, "side_trim", 3.0f);
        setPhysicalValue (whole, "lim_ceiling", -1.0f);
        setPhysicalValue (whole, "lim_character", 3.0f);
        prepareProcessor (whole, juce::AudioChannelSet::stereo(),
                          sampleRate, 1024);
        juce::AudioBuffer<float> outWhole (input);
        processWhole (whole, outWhole);

        // Split: prepared at defaults, then loaded with the same state.
        TryHardProcessor split;
        prepareProcessor (split, juce::AudioChannelSet::stereo(),
                          sampleRate, 1024);
        split.setStateInformation (blob.getData(),
                                   static_cast<int> (blob.getSize()));
        juce::AudioBuffer<float> outSplit (input);
        processChunks (split, outSplit, 64);

        CHECK (buffersBitEqual (outWhole, outSplit));
    }
}

TEST_CASE ("wiring: oversized host block equals prepared-size chunking", "[wiring]")
{
    constexpr double sampleRate = 48000.0;
    constexpr int blockSize = 64;
    constexpr int total = 200;

    juce::AudioBuffer<float> input (2, total);
    Lcg rngL { 0x11223344u };
    Lcg rngR { 0x55667788u };
    for (int i = 0; i < total; ++i)
    {
        input.setSample (0, i, static_cast<float> (0.9 * rngL.bipolar()));
        input.setSample (1, i, static_cast<float> (0.9 * rngR.bipolar()));
    }

    TryHardProcessor whole;
    setPhysicalValue (whole, "global_gain", 6.0f);
    setPhysicalValue (whole, "lim_ceiling", -3.0f);
    prepareProcessor (whole, juce::AudioChannelSet::stereo(),
                      sampleRate, blockSize);
    juce::AudioBuffer<float> outWhole (input);
    processWhole (whole, outWhole);

    TryHardProcessor chunks;
    setPhysicalValue (chunks, "global_gain", 6.0f);
    setPhysicalValue (chunks, "lim_ceiling", -3.0f);
    prepareProcessor (chunks, juce::AudioChannelSet::stereo(),
                      sampleRate, blockSize);
    juce::AudioBuffer<float> outChunks (input);
    processChunks (chunks, outChunks, blockSize);

    CHECK (buffersBitEqual (outWhole, outChunks));

    const float ceiling = static_cast<float> (dbToLinear (-3.0));
    bool safe = true;
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < total; ++i)
        {
            const float y = outWhole.getSample (c, i);
            if (! std::isfinite (y) || std::abs (y) > ceiling)
                safe = false;
        }
    CHECK (safe);
}

TEST_CASE ("wiring: meter accessors, hold reset, mode switch, bypass and read-only reads", "[wiring]")
{
    constexpr double sampleRate = 48000.0;

    TryHardProcessor processor;
    setPhysicalValue (processor, "lim_ceiling", -3.0f);
    prepareProcessor (processor, juce::AudioChannelSet::stereo(),
                      sampleRate, 1024);

    // Over-ceiling DC: GR > 0, output peak at the ceiling.
    {
        juce::AudioBuffer<float> loud (2, 1024);
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < 1024; ++i)
                loud.setSample (c, i, 2.0f);
        processWhole (processor, loud);

        const double expectedGr
            = 20.0 * std::log10 (2.0 / dbToLinear (-3.0));
        const float gr = processor.getGainReductionDb();
        const float bar = processor.getOutputPeakBarDb();
        const float hold = processor.getOutputPeakHoldDb();
        CHECK (gr > 0.0f);
        CHECK (std::abs (static_cast<double> (gr) - expectedGr) <= 0.02);
        CHECK (std::abs (static_cast<double> (bar) - (-3.0)) <= 0.05);
        CHECK (std::abs (static_cast<double> (hold) - (-3.0)) <= 0.05);
    }

    // Flush the limiter's lookahead ring and release state left by the
    // over-ceiling block so the following blocks measure their own peak
    // (the hold is not reset yet, so it stays at the loud-block ceiling).
    {
        juce::AudioBuffer<float> silence (2, 32768);
        silence.clear();
        processWhole (processor, silence);
    }

    // Hold reset: still visible before the next block, consumed once at
    // the next block boundary so the hold tracks the new block's peak.
    processor.requestOutputHoldReset();
    CHECK (std::abs (static_cast<double> (processor.getOutputPeakHoldDb())
                     - (-3.0)) <= 0.05);
    {
        juce::AudioBuffer<float> medium (2, 512);
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < 512; ++i)
                medium.setSample (c, i, 0.2f);
        processWhole (processor, medium);
        CHECK (std::abs (static_cast<double> (processor.getOutputPeakHoldDb())
                         - 20.0 * std::log10 (0.2)) <= 0.05);

        juce::AudioBuffer<float> low (2, 512);
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < 512; ++i)
                low.setSample (c, i, 0.1f);
        processWhole (processor, low);
        CHECK (std::abs (static_cast<double> (processor.getOutputPeakHoldDb())
                         - 20.0 * std::log10 (0.2)) <= 0.05);
    }

    // lim_mode switch clears the hold.
    {
        setPhysicalValue (processor, "lim_mode", 1.0f);
        juce::AudioBuffer<float> block (2, 512);
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < 512; ++i)
                block.setSample (c, i, 0.1f);
        processWhole (processor, block);
        CHECK (std::abs (static_cast<double> (processor.getOutputPeakHoldDb())
                         - 20.0 * std::log10 (0.1)) <= 0.05);

        // Flush the lookahead delay tail left by the 0.1 block so the
        // next block's output is its own content (the hold is not reset
        // here and stays at the 0.1 peak).
        {
            juce::AudioBuffer<float> delayFlush (2, 512);
            delayFlush.clear();
            processWhole (processor, delayFlush);
        }

        setPhysicalValue (processor, "lim_mode", 0.0f);
        juce::AudioBuffer<float> lower (2, 512);
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < 512; ++i)
                lower.setSample (c, i, 0.05f);
        processWhole (processor, lower);
        CHECK (std::abs (static_cast<double> (processor.getOutputPeakHoldDb())
                         - 20.0 * std::log10 (0.05)) <= 0.05);
    }

    // Host bypass is bit-exact and leaves meter atomics unchanged.
    {
        const float grBefore = processor.getGainReductionDb();
        const float barBefore = processor.getOutputPeakBarDb();
        const float holdBefore = processor.getOutputPeakHoldDb();

        juce::AudioBuffer<float> junk (2, 64);
        Lcg rng { 0x0a0b0c0du };
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < 64; ++i)
                junk.setSample (c, i,
                                static_cast<float> (3.0 * rng.bipolar()));
        juce::AudioBuffer<float> expected (junk);
        juce::MidiBuffer midi;
        processor.processBlockBypassed (junk, midi);

        CHECK (buffersBitEqual (junk, expected));
        CHECK (bitEqual (processor.getGainReductionDb(), grBefore));
        CHECK (bitEqual (processor.getOutputPeakBarDb(), barBefore));
        CHECK (bitEqual (processor.getOutputPeakHoldDb(), holdBefore));
    }

    // Host bypass leaves the chain state itself untouched: two identical
    // processors diverge only if bypass touched DSP state.
    {
        TryHardProcessor a;
        TryHardProcessor b;
        prepareProcessor (a, juce::AudioChannelSet::stereo(), sampleRate, 512);
        prepareProcessor (b, juce::AudioChannelSet::stereo(), sampleRate, 512);

        juce::AudioBuffer<float> first (2, 256);
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < 256; ++i)
                first.setSample (c, i, 0.8f);
        juce::AudioBuffer<float> firstA (first);
        juce::AudioBuffer<float> firstB (first);
        processWhole (a, firstA);
        processWhole (b, firstB);

        juce::AudioBuffer<float> junk (2, 64);
        Lcg rng { 0x0e0f1011u };
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < 64; ++i)
                junk.setSample (c, i,
                                static_cast<float> (2.0 * rng.bipolar()));
        juce::MidiBuffer midi;
        a.processBlockBypassed (junk, midi);

        juce::AudioBuffer<float> follow (2, 256);
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < 256; ++i)
                follow.setSample (c, i,
                                  static_cast<float> (0.3 * std::sin (
                                      2.0 * kPi * 700.0 * i / sampleRate)));
        juce::AudioBuffer<float> followA (follow);
        juce::AudioBuffer<float> followB (follow);
        processWhole (a, followA);
        processWhole (b, followB);
        CHECK (buffersBitEqual (followA, followB));
        CHECK (bitEqual (a.getGainReductionDb(), b.getGainReductionDb()));
        CHECK (bitEqual (a.getOutputPeakBarDb(), b.getOutputPeakBarDb()));
        CHECK (bitEqual (a.getOutputPeakHoldDb(), b.getOutputPeakHoldDb()));
    }

    // Reading the meters never alters the audio.
    {
        TryHardProcessor reader;
        TryHardProcessor quiet;
        for (auto* processor : { &reader, &quiet })
        {
            setPhysicalValue (*processor, "global_gain", 6.0f);
            setPhysicalValue (*processor, "lim_ceiling", -3.0f);
            prepareProcessor (*processor, juce::AudioChannelSet::stereo(),
                              sampleRate, 512);
        }

        std::array<juce::AudioBuffer<float>, 4> inputs;
        for (std::size_t b = 0; b < inputs.size(); ++b)
        {
            inputs[b].setSize (2, 256);
            Lcg rngL { static_cast<std::uint32_t> (0x30000000u + 17u * b) };
            Lcg rngR { static_cast<std::uint32_t> (0x80000000u + 29u * b) };
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < 256; ++i)
                    inputs[b].setSample (
                        c, i,
                        static_cast<float> ((c == 0 ? rngL : rngR).bipolar()
                                            * 0.8));
        }

        bool equal = true;
        for (std::size_t b = 0; b < inputs.size(); ++b)
        {
            juce::AudioBuffer<float> outReader (inputs[b]);
            juce::AudioBuffer<float> outQuiet (inputs[b]);
            processWhole (reader, outReader);
            processWhole (quiet, outQuiet);
            if (! buffersBitEqual (outReader, outQuiet))
                equal = false;
            (void) reader.getGainReductionDb();
            (void) reader.getOutputPeakBarDb();
            (void) reader.getOutputPeakHoldDb();
        }
        CHECK (equal);
        CHECK (bitEqual (reader.getGainReductionDb(),
                         quiet.getGainReductionDb()));
        CHECK (bitEqual (reader.getOutputPeakBarDb(),
                         quiet.getOutputPeakBarDb()));
        CHECK (bitEqual (reader.getOutputPeakHoldDb(),
                         quiet.getOutputPeakHoldDb()));
    }
}

TEST_CASE ("wiring: repeated fresh processing is bit-identical; state load resets DSP only for accepted blobs", "[wiring]")
{
    constexpr double sampleRate = 48000.0;
    const int latency = expectedLatency (sampleRate);
    const double omega = 2.0 * kPi * 1000.0 / sampleRate;

    // Repeated processBlock on fresh prepared processors is bit-identical.
    {
        juce::AudioBuffer<float> input (2, 300);
        for (int i = 0; i < 300; ++i)
        {
            input.setSample (0, i,
                             static_cast<float> (0.5 * std::sin (omega * i)));
            input.setSample (1, i,
                             static_cast<float> (0.3 * std::sin (omega * i + 0.2)));
        }

        TryHardProcessor a;
        TryHardProcessor b;
        prepareProcessor (a, juce::AudioChannelSet::stereo(), sampleRate, 512);
        prepareProcessor (b, juce::AudioChannelSet::stereo(), sampleRate, 512);
        juce::AudioBuffer<float> outA (input);
        juce::AudioBuffer<float> outB (input);
        processWhole (a, outA);
        processWhole (b, outB);
        CHECK (buffersBitEqual (outA, outB));
    }

    const auto makeBlock1 = []
    {
        juce::AudioBuffer<float> block (2, 256);
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < 256; ++i)
                block.setSample (c, i, 1.5f);
        return block;
    };
    const auto makeBlock2 = []
    {
        juce::AudioBuffer<float> block (2, 256);
        Lcg rngL { 0x42424242u };
        Lcg rngR { 0x24242424u };
        for (int i = 0; i < 256; ++i)
        {
            block.setSample (0, i,
                             static_cast<float> (0.4 * rngL.bipolar()));
            block.setSample (1, i,
                             static_cast<float> (0.4 * rngR.bipolar()));
        }
        return block;
    };

    const auto defaultBlob = makeStateBlob ({ 0.0f, 0.0f, 0.0f, 2.0f });
    juce::MemoryBlock unknownVersion;
    {
        auto xml = juce::AudioProcessor::getXmlFromBinary (
            defaultBlob.getData(), static_cast<int> (defaultBlob.getSize()));
        REQUIRE (xml != nullptr);
        xml->setAttribute ("stateVersion", 2);
        juce::AudioProcessor::copyXmlToBinary (*xml, unknownVersion);
    }
    const char garbage[] = "not a TryHard state blob";

    // Rejected blobs (unknown version, garbage) leave the DSP state
    // continuous: output and meters equal a processor with no load call.
    {
        TryHardProcessor reference;
        TryHardProcessor rejected;
        prepareProcessor (reference, juce::AudioChannelSet::stereo(),
                          sampleRate, 512);
        prepareProcessor (rejected, juce::AudioChannelSet::stereo(),
                          sampleRate, 512);

        juce::AudioBuffer<float> block1Ref = makeBlock1();
        juce::AudioBuffer<float> block1Rej = makeBlock1();
        processWhole (reference, block1Ref);
        processWhole (rejected, block1Rej);

        rejected.setStateInformation (unknownVersion.getData(),
                                      static_cast<int> (unknownVersion.getSize()));
        rejected.setStateInformation (garbage,
                                      static_cast<int> (sizeof (garbage) - 1));

        juce::AudioBuffer<float> outRef = makeBlock2();
        juce::AudioBuffer<float> outRej = makeBlock2();
        processWhole (reference, outRef);
        processWhole (rejected, outRej);

        CHECK (buffersBitEqual (outRef, outRej));
        CHECK (bitEqual (reference.getGainReductionDb(),
                         rejected.getGainReductionDb()));
        CHECK (bitEqual (reference.getOutputPeakBarDb(),
                         rejected.getOutputPeakBarDb()));
        CHECK (bitEqual (reference.getOutputPeakHoldDb(),
                         rejected.getOutputPeakHoldDb()));
    }

    // An accepted blob resets DSP state: delay cleared (first L zero,
    // then default unity delay), meters cleared (hold reflects only the
    // new block, GR exact 0 below ceiling).
    {
        TryHardProcessor accepted;
        prepareProcessor (accepted, juce::AudioChannelSet::stereo(),
                          sampleRate, 512);
        juce::AudioBuffer<float> block1 = makeBlock1();
        processWhole (accepted, block1);

        accepted.setStateInformation (defaultBlob.getData(),
                                      static_cast<int> (defaultBlob.getSize()));

        const auto block2 = makeBlock2();
        juce::AudioBuffer<float> outAcc (block2);
        processWhole (accepted, outAcc);

        bool zeros = true;
        bool delayed = true;
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < outAcc.getNumSamples(); ++i)
            {
                if (i < latency && ! bitEqual (outAcc.getSample (c, i), 0.0f))
                    zeros = false;
                if (i >= latency
                    && ! bitEqual (outAcc.getSample (c, i),
                                   block2.getSample (c, i - latency)))
                    delayed = false;
            }
        CHECK (zeros);
        CHECK (delayed);

        // The delay clears the first L samples, so only input samples
        // 0..(n - L - 1) emerge in this block and reach the meter.
        const double peak = maxAbsLevel (block2, 0,
                                         block2.getNumSamples() - latency);
        const double expectedHold = 20.0 * std::log10 (peak);
        CHECK (std::abs (static_cast<double> (accepted.getOutputPeakHoldDb())
                         - expectedHold) <= 0.05);
        CHECK (accepted.getGainReductionDb() == 0.0f);
    }
}
