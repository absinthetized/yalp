// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 yalp authors

#include "plugin/TryHardProcessor.h"

#include "plugin/parameters.h"
#include "plugin/state.h"
#include "ui/TryHardEditor.h"

#include <cmath>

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

tryhard::dsp::ParamSnapshot TryHardProcessor::readSnapshot() const
{
    // APVTS stores every parameter as an atomic raw value readable on the
    // audio thread without locking (TS §3.1, §5). Choice raw values are
    // their integer index as a float; bools are 0/1.
    const auto raw = [this] (const char* id) noexcept
    {
        const auto* value = apvts.getRawParameterValue (id);
        return value != nullptr ? value->load (std::memory_order_relaxed)
                                : 0.0f;
    };

    tryhard::dsp::ParamSnapshot snapshot;
    snapshot.globalGainDb = raw ("global_gain");
    snapshot.sideTrimDb = raw ("side_trim");
    snapshot.wsSteepnessPercent = raw ("ws_steepness");
    snapshot.clipEnable = raw ("clip_enable") >= 0.5f;
    snapshot.truePeak = raw ("lim_mode") >= 0.5f;
    snapshot.limCeilingDb = raw ("lim_ceiling");
    snapshot.limReleaseMs = raw ("lim_release");
    snapshot.limCharacter
        = static_cast<int> (std::lround (raw ("lim_character")));
    snapshot.limLinkPercent = raw ("lim_link");
    return snapshot;
}

void TryHardProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    // All DSP memory is allocated here; processBlock never allocates
    // (TS §3.1). The bus layout has already been chosen by the host via
    // setBusesLayout(), so the input channel count tells mono from stereo.
    const int numChannels
        = juce::jlimit (1, 2, getTotalNumInputChannels());
    isMonoBus_.store (numChannels == 1, std::memory_order_relaxed);

    tryhard::dsp::Chain::Config config;
    config.sampleRate = sampleRate;
    config.numChannels = numChannels;
    config.maxBlockSamples = juce::jmax (1, samplesPerBlock);

    chain_.prepare (config);
    chain_.reset (readSnapshot());
    dspResetPending_.store (false, std::memory_order_relaxed);

    // FR-4/TS §3.6: report the limiter lookahead latency to the host.
    setLatencySamples (chain_.latencySamples());
}

void TryHardProcessor::releaseResources()
{
    // Prepared allocations stay alive for the next prepareToPlay(); the
    // chain has no external resources to release.
}

void TryHardProcessor::processBlock (juce::AudioBuffer<float>& buffer,
                                     juce::MidiBuffer&)
{
    const int numSamples = buffer.getNumSamples();
    const int numChannels = juce::jmin (buffer.getNumChannels(), 2);
    if (numSamples <= 0 || numChannels <= 0)
        return;

    const auto snapshot = readSnapshot();

    // An accepted state load asks for a DSP reset at the next block
    // boundary (snaps smoothers, clears delay rings and meters).
    if (dspResetPending_.exchange (false, std::memory_order_acq_rel))
        chain_.reset (snapshot);

    float* channels[2] {
        buffer.getWritePointer (0),
        numChannels > 1 ? buffer.getWritePointer (1) : nullptr
    };
    chain_.process (channels, numChannels, numSamples, snapshot);
}

bool TryHardProcessor::isMonoBus() const noexcept
{
    return isMonoBus_.load (std::memory_order_relaxed);
}

float TryHardProcessor::getGainReductionDb() const noexcept
{
    return chain_.gainReductionDb();
}

float TryHardProcessor::getOutputPeakBarDb() const noexcept
{
    return chain_.outputPeakBarDb();
}

float TryHardProcessor::getOutputPeakHoldDb() const noexcept
{
    return chain_.outputPeakHoldDb();
}

void TryHardProcessor::requestOutputHoldReset() noexcept
{
    chain_.requestOutputHoldReset();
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
    {
        apvts.replaceState (restored);
        // Accepted state replaced the parameters: ask the audio thread to
        // snap smoothers and clear delay/meter state at the next block.
        dspResetPending_.store (true, std::memory_order_release);
    }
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
