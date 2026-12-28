// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 yalp authors

#include "ui/TryHardEditor.h"

#include "plugin/TryHardProcessor.h"

TryHardEditor::TryHardEditor (TryHardProcessor& p)
    : AudioProcessorEditor (&p),
      processorRef (p)
{
    juce::ignoreUnused (processorRef);
    setSize (360, 120);
}

void TryHardEditor::paint (juce::Graphics& g)
{
    // M0 shell only: the full 780x340 panel, controls, meters and zoom
    // transform arrive in M4. For now the window shows the provenance
    // stamp so a host load can confirm which build is running.
    g.fillAll (juce::Colour (0xff1b1b24));
    g.setColour (juce::Colour (0xffe8e8f0));
    g.setFont (juce::FontOptions (16.0f));
    g.drawFittedText (TryHardProcessor::getBuildStamp(),
                      getLocalBounds().reduced (16),
                      juce::Justification::centred, 2);
}
