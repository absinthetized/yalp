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

void TryHardProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer,
                                             juce::MidiBuffer&)
{
    // M0 RED stub: the bit-exact host-bypass copy is not implemented yet.
    buffer.clear();
}

juce::AudioProcessorEditor* TryHardProcessor::createEditor()
{
    return new TryHardEditor (*this);
}

bool TryHardProcessor::isBusesLayoutSupported (const BusesLayout&) const
{
    // M0 RED stub: bus layout rules are not implemented yet.
    return false;
}

juce::String TryHardProcessor::getBuildStamp()
{
    // M0 RED stub: build-stamp formatting is not implemented yet.
    return {};
}

void TryHardProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    // M0 RED stub: state codec not implemented yet.
    destData.reset();
}

void TryHardProcessor::setStateInformation (const void*, int)
{
    // M0 RED stub: state codec not implemented yet.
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
