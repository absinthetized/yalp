// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 yalp authors
//
// TryHardEditor.h — the plugin's window (message/UI thread).
//
// The editor is created on demand by createEditor(), owned by the host's
// UI machinery and disposable; the processor survives it. M0 carries only
// a minimal shell with the build stamp; the 780×340 panel arrives in M4.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

class TryHardProcessor;

class TryHardEditor : public juce::AudioProcessorEditor
{
public:
    explicit TryHardEditor (TryHardProcessor&);
    ~TryHardEditor() override = default;

    void paint (juce::Graphics&) override;

private:
    TryHardProcessor& processorRef;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TryHardEditor)
};
