// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 yalp authors

#include "plugin/TryHardProcessor.h"

#include "plugin/parameters.h"
#include "plugin/state.h"
#include "ui/TryHardEditor.h"

TryHardProcessor::TryHardProcessor()
    // FR-22: one main stereo input bus and one main stereo output bus by
    // default; mono→mono is accepted through isBusesLayoutSupported().
    : AudioProcessor (BusesProperties()
           .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
           .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, tryhard::state::kTreeType,
             tryhard::createParameterLayout())
{
}

void TryHardProcessor::prepareToPlay (double, int)
{
    // M0 has no DSP state to prepare; later milestones allocate all audio
    // buffers here (TS §3.1: processBlock never allocates).
}

void TryHardProcessor::releaseResources()
{
}

void TryHardProcessor::processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&)
{
    // M0 scaffold: no DSP stages yet — audio passes through untouched.
}

bool TryHardProcessor::isMonoBus() const noexcept
{
    // RED stub: reports stereo; real layout tracking lands in C7.
    return false;
}

float TryHardProcessor::getGainReductionDb() const noexcept
{
    // RED stub: meters not wired yet.
    return 0.0f;
}

float TryHardProcessor::getOutputPeakBarDb() const noexcept
{
    return -60.0f;
}

float TryHardProcessor::getOutputPeakHoldDb() const noexcept
{
    return -60.0f;
}

void TryHardProcessor::requestOutputHoldReset() noexcept
{
    // RED stub: no meter state yet.
}

void TryHardProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer,
                                             juce::MidiBuffer&)
{
    // FR-10: host bypass is bit-exact. Because TryHard has one same-size
    // main input and output bus, JUCE hands processBlockBypassed a single
    // in-place buffer whose samples already are the input. Leaving it
    // untouched is therefore the exact copy: no stage, limiter, resampler,
    // clamp or meter update runs on these samples.
    juce::ignoreUnused (buffer);
}

juce::AudioProcessorEditor* TryHardProcessor::createEditor()
{
    return new TryHardEditor (*this);
}

bool TryHardProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    // FR-22: one main input and one main output only; aux/sidechain and
    // MIDI buses do not exist in this plugin. Accept mono -> mono and
    // stereo -> stereo, reject mixed or other channel sets.
    if (layouts.inputBuses.size() != 1 || layouts.outputBuses.size() != 1)
        return false;

    const auto& input = layouts.inputBuses.getReference (0);
    const auto& output = layouts.outputBuses.getReference (0);

    const bool mono = input == juce::AudioChannelSet::mono()
                   && output == juce::AudioChannelSet::mono();
    const bool stereo = input == juce::AudioChannelSet::stereo()
                     && output == juce::AudioChannelSet::stereo();
    return mono || stereo;
}

juce::String TryHardProcessor::getBuildStamp()
{
    // Version truth comes from CMake's project(TryHard VERSION ...), which
    // juce_add_plugin exposes as JucePlugin_VersionString; the sha is the
    // CMake build stamp (or "unknown" outside a git checkout).
    return juce::String ("TryHard v") + JucePlugin_VersionString
         + " / " + juce::String (TRYHARD_BUILD_SHA);
}

void TryHardProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    // copyState() is a thread-safe snapshot of the APVTS parameter tree;
    // state::encode stamps stateVersion = 1 and serializes it (TS §5).
    destData = tryhard::state::encode (apvts.copyState());
}

void TryHardProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    // All-or-nothing: decode validates the blob and version before we
    // touch the live APVTS, so malformed/unknown blobs leave parameters
    // exactly as they are (FR-3). replaceState applies all stored
    // parameters, including zoom.
    juce::ValueTree restored;
    if (tryhard::state::decode (data, sizeInBytes, restored))
        apvts.replaceState (restored);
}

// ---------------------------------------------------------------------------
// THE ENTRY POINT (there is no main() in a plugin!)
//
// JUCE's generated per-format wrapper calls this factory once per loaded
// instance and drives the returned AudioProcessor for the plugin's life.
// Deleting or renaming it builds fine but the host finds no processor.
// ---------------------------------------------------------------------------
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new TryHardProcessor();
}
