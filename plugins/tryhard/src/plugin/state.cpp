// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 yalp authors

#include "plugin/state.h"

namespace tryhard::state
{
juce::MemoryBlock encode (juce::ValueTree)
{
    // M0 RED stub: version stamping + XML serialization not implemented.
    return {};
}

bool decode (const void*, int, juce::ValueTree&)
{
    // M0 RED stub: validation + deserialization not implemented.
    return false;
}
}
