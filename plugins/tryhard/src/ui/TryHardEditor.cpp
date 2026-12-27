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

void TryHardEditor::paint (juce::Graphics&)
{
    // M0 RED stub: the build-stamp shell is not drawn yet.
}
