// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 yalp authors
//
// TryHardProcessor.h — the plugin's host-facing shell (TS §4).
//
// JUCE orientation: the host loads one binary per format and drives this
// class through JUCE's generated wrappers; there is no main(). The
// lifecycle contract lives on the overrides below:
//   prepareToPlay()   — host, before audio starts (allocate/preset state)
//   processBlock()    — host audio thread; allocation-free, lock-free
//   processBlockBypassed() — host audio thread; full host bypass
//   get/setStateInformation() — host session save/load (parameters only)
#pragma once

#include "dsp/chain.h"

#include <atomic>

#include <juce_audio_processors/juce_audio_processors.h>

class TryHardProcessor : public juce::AudioProcessor
{
public:
    TryHardProcessor();

    // --- host-called audio lifecycle (see the file-header contract) ---
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    // FR-10: host bypass is the only full bypass; input is copied to output
    // bit-exact with no stage, limiter, resampler, clamp or meter update.
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    // --- editor (UI) glue ---
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    // --- small facts the host asks ---
    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    // Program interface: no presets beyond host-session state (FR non-goal).
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    // FR-22: one main input and one main output; mono→mono and
    // stereo→stereo only, no aux/sidechain buses.
    bool isBusesLayoutSupported (const BusesLayout&) const override;

    // FR-3: state version 1, parameter set only.
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // Editor/test access to the parameter tree.
    juce::AudioProcessorValueTreeState& getApvts() { return apvts; }

    // --- M1 DSP wiring accessors (UI/test side; lock-free meter reads) ---
    bool isMonoBus() const noexcept;
    float getGainReductionDb() const noexcept;
    float getOutputPeakBarDb() const noexcept;
    float getOutputPeakHoldDb() const noexcept;
    void requestOutputHoldReset() noexcept;

    // Provenance shown in the editor shell and checked by tests:
    // "TryHard v<version> / <short-sha>".
    static juce::String getBuildStamp();

private:
    // APVTS: JUCE's standard parameter + persistence machinery. The host
    // gets parameters as atomic floats readable lock-free on the audio
    // thread; the message thread talks to the parameter objects. The
    // APVTS serializes both sides into one ValueTree (state v1).
    juce::AudioProcessorValueTreeState apvts;

    // M1 signal chain, prepared in prepareToPlay and driven in place by
    // processBlock. Reads parameters atomically from the APVTS each block.
    tryhard::dsp::Chain chain_;

    // Snapshot of the live APVTS parameter values for the audio thread.
    tryhard::dsp::ParamSnapshot readSnapshot() const;

    // Bus width and state-load reset handoff between the host/message
    // threads and the audio thread (both atomics, lock-free).
    std::atomic<bool> isMonoBus_ { false };
    std::atomic<bool> dspResetPending_ { false };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TryHardProcessor)
};
