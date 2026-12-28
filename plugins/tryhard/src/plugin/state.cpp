// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 yalp authors

#include "plugin/state.h"

namespace tryhard::state
{
juce::MemoryBlock encode (juce::ValueTree tree)
{
    // Stamp the format version on the root ValueTree property. When the
    // tree is serialized this becomes the root attribute
    // <STATE stateVersion="1">, which decode() checks before touching
    // any live parameter (FR-3).
    tree.setProperty ("stateVersion", kVersion, nullptr);

    // createXml() turns the tree into XML; copyXmlToBinary wraps that XML
    // in JUCE's standard session blob so hosts can store arbitrary bytes.
    auto xml = tree.createXml();
    if (xml == nullptr)
        return {};

    juce::MemoryBlock block;
    juce::AudioProcessor::copyXmlToBinary (*xml, block);
    return block;
}

bool decode (const void* data, int sizeInBytes, juce::ValueTree& out)
{
    if (data == nullptr || sizeInBytes <= 0)
        return false;

    auto xml = juce::AudioProcessor::getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr)
        return false;

    // Validate the container before building a tree: wrong root tag or a
    // missing/unknown version (including future versions) is rejected so
    // the caller keeps its current parameter state untouched.
    if (xml->getTagName() != kTreeType)
        return false;
    if (xml->getStringAttribute ("stateVersion") != juce::String (kVersion))
        return false;

    auto tree = juce::ValueTree::fromXml (*xml);
    if (! tree.isValid() || tree.getType().toString() != kTreeType)
        return false;

    out = std::move (tree);
    return true;
}
}
