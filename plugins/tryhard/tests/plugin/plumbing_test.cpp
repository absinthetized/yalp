// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 yalp authors
//
// tests/plugin/plumbing_test.cpp — TryHard M0/M1 assertions for the
// parameter table/defaults (TS §5, FR-11, FR-21) and state version 1
// round-trip/version rejection (TS §4/§5, FR-3). M1 replaces ws_enable
// with lim_character (ten IDs unchanged).

#include <catch2/catch_test_macros.hpp>

#include "plugin/TryHardProcessor.h"

#include <array>
#include <cmath>
#include <cstring>

namespace
{
const std::array<const char*, 10> kIds {
    "global_gain", "side_trim", "ws_steepness", "clip_enable", "lim_mode",
    "lim_ceiling", "lim_release", "lim_character", "lim_link", "zoom"
};

bool approx (float actual, float expected, float tolerance = 1.0e-3f)
{
    return std::abs (actual - expected) <= tolerance;
}

float rawValue (TryHardProcessor& processor, const char* id)
{
    auto* value = processor.getApvts().getRawParameterValue (id);
    REQUIRE (value != nullptr);
    return value->load();
}

void setPhysicalValue (TryHardProcessor& processor, const char* id, float value)
{
    auto* param = processor.getApvts().getParameter (id);
    REQUIRE (param != nullptr);
    param->setValueNotifyingHost (param->convertTo0to1 (value));
}

bool isAutomatableId (const juce::String& id)
{
    for (const auto* automatable : { "global_gain", "side_trim",
                                     "ws_steepness", "lim_link" })
        if (id == automatable)
            return true;
    return false;
}

void checkFloatRange (TryHardProcessor& processor, const char* id,
                      float start, float end, float interval)
{
    auto* param = processor.getApvts().getParameter (id);
    REQUIRE (param != nullptr);
    const auto& range = param->getNormalisableRange();
    CHECK (approx (range.start, start));
    CHECK (approx (range.end, end));
    CHECK (approx (range.interval, interval));
}

void checkDefaults (TryHardProcessor& processor)
{
    CHECK (approx (rawValue (processor, "global_gain"), 0.0f));
    CHECK (approx (rawValue (processor, "side_trim"), 0.0f));
    CHECK (approx (rawValue (processor, "ws_steepness"), 0.0f));
    CHECK (approx (rawValue (processor, "clip_enable"), 0.0f));
    CHECK (approx (rawValue (processor, "lim_mode"), 0.0f));
    CHECK (approx (rawValue (processor, "lim_ceiling"), 0.0f));
    CHECK (approx (rawValue (processor, "lim_release"), 100.0f));
    CHECK (approx (rawValue (processor, "lim_character"), 2.0f));
    CHECK (approx (rawValue (processor, "lim_link"), 100.0f));
    CHECK (approx (rawValue (processor, "zoom"), 1.0f));
}

void fillNonDefaults (TryHardProcessor& target)
{
    setPhysicalValue (target, "global_gain", 3.0f);
    setPhysicalValue (target, "side_trim", -1.25f);
    setPhysicalValue (target, "ws_steepness", 12.5f);
    setPhysicalValue (target, "clip_enable", 1.0f);
    setPhysicalValue (target, "lim_mode", 1.0f);
    setPhysicalValue (target, "lim_ceiling", -0.75f);
    setPhysicalValue (target, "lim_release", 500.0f);
    setPhysicalValue (target, "lim_character", 3.0f);
    setPhysicalValue (target, "lim_link", 25.0f);
    setPhysicalValue (target, "zoom", 0.0f);
}

void checkNonDefaultsRetained (TryHardProcessor& target)
{
    CHECK (approx (rawValue (target, "global_gain"), 3.0f));
    CHECK (approx (rawValue (target, "side_trim"), -1.25f));
    CHECK (approx (rawValue (target, "ws_steepness"), 12.5f));
    CHECK (approx (rawValue (target, "clip_enable"), 1.0f));
    CHECK (approx (rawValue (target, "lim_mode"), 1.0f));
    CHECK (approx (rawValue (target, "lim_ceiling"), -0.75f));
    CHECK (approx (rawValue (target, "lim_release"), 500.0f));
    CHECK (approx (rawValue (target, "lim_character"), 3.0f));
    CHECK (approx (rawValue (target, "lim_link"), 25.0f));
    CHECK (approx (rawValue (target, "zoom"), 0.0f));
}
}

TEST_CASE ("parameters: ten parameters with TS section 5 IDs and names", "[parameters]")
{
    TryHardProcessor processor;
    auto& apvts = processor.getApvts();

    REQUIRE (processor.getParameters().size()
             == static_cast<int> (kIds.size()));

    for (size_t i = 0; i < kIds.size(); ++i)
    {
        auto* withId = dynamic_cast<juce::AudioProcessorParameterWithID*> (
            processor.getParameters()[static_cast<int> (i)]);
        REQUIRE (withId != nullptr);
        CHECK (withId->paramID == kIds[i]);
    }

    const std::array<std::pair<const char*, const char*>, 10> names {{
        { "global_gain", "Global Gain" },
        { "side_trim", "Side Trim" },
        { "ws_steepness", "Steepness" },
        { "clip_enable", "Clipper" },
        { "lim_mode", "Mode" },
        { "lim_ceiling", "Ceiling" },
        { "lim_release", "Release" },
        { "lim_character", "Character" },
        { "lim_link", "Link" },
        { "zoom", "Zoom" }
    }};
    for (const auto& [id, name] : names)
    {
        auto* param = apvts.getParameter (id);
        REQUIRE (param != nullptr);
        CHECK (param->getName (64) == name);
    }

    const std::array<std::pair<const char*, const char*>, 6> labels {{
        { "global_gain", "dB" },
        { "side_trim", "dB" },
        { "ws_steepness", "%" },
        { "lim_ceiling", "dBFS" },
        { "lim_release", "ms" },
        { "lim_link", "%" }
    }};
    for (const auto& [id, label] : labels)
    {
        auto* param = apvts.getParameter (id);
        REQUIRE (param != nullptr);
        CHECK (param->getLabel() == label);
    }
}

TEST_CASE ("parameters: types match TS section 5", "[parameters]")
{
    TryHardProcessor processor;
    auto& apvts = processor.getApvts();

    for (const auto* id : { "global_gain", "side_trim", "ws_steepness",
                            "lim_ceiling", "lim_release", "lim_link" })
        CHECK (dynamic_cast<juce::AudioParameterFloat*> (
                   apvts.getParameter (id)) != nullptr);

    CHECK (apvts.getParameter ("ws_enable") == nullptr);

    CHECK (dynamic_cast<juce::AudioParameterBool*> (
               apvts.getParameter ("clip_enable")) != nullptr);

    for (const auto* id : { "lim_mode", "lim_character", "zoom" })
        CHECK (dynamic_cast<juce::AudioParameterChoice*> (
                   apvts.getParameter (id)) != nullptr);
}

TEST_CASE ("identity: plugin name, host facts and build stamp", "[identity]")
{
    TryHardProcessor processor;

    CHECK (processor.getName() == "TryHard");
    CHECK (processor.hasEditor());
    CHECK_FALSE (processor.acceptsMidi());
    CHECK_FALSE (processor.producesMidi());
    CHECK_FALSE (processor.isMidiEffect());
    CHECK (processor.getTailLengthSeconds() == 0.0);
    CHECK (processor.getNumPrograms() == 1);

    const auto stamp = TryHardProcessor::getBuildStamp();
    CHECK (stamp.startsWith ("TryHard v"));
    CHECK (stamp.contains (" / "));
    CHECK_FALSE (stamp.endsWith (" / "));
}

TEST_CASE ("parameters: ranges, steps, choices and log release mapping", "[parameters]")
{
    TryHardProcessor processor;
    auto& apvts = processor.getApvts();

    checkFloatRange (processor, "global_gain", -24.0f, 24.0f, 0.01f);
    checkFloatRange (processor, "side_trim", -3.0f, 3.0f, 0.01f);
    checkFloatRange (processor, "ws_steepness", 0.0f, 100.0f, 0.1f);
    checkFloatRange (processor, "lim_ceiling", -3.0f, 0.0f, 0.01f);
    checkFloatRange (processor, "lim_link", 0.0f, 100.0f, 0.1f);

    auto* release = apvts.getParameter ("lim_release");
    REQUIRE (release != nullptr);
    const auto& releaseRange = release->getNormalisableRange();
    CHECK (approx (releaseRange.start, 10.0f));
    CHECK (approx (releaseRange.end, 1000.0f));
    // Log mapping: default 100 ms sits at the normalized midpoint.
    CHECK (approx (releaseRange.convertTo0to1 (100.0f), 0.5f, 1.0e-4f));
    CHECK (approx (releaseRange.convertFrom0to1 (0.5f), 100.0f, 0.1f));

    auto* mode = dynamic_cast<juce::AudioParameterChoice*> (
        apvts.getParameter ("lim_mode"));
    REQUIRE (mode != nullptr);
    REQUIRE (mode->choices.size() == 2);
    CHECK (mode->choices[0] == "Peak");
    CHECK (mode->choices[1] == "True Peak");
    CHECK (mode->getIndex() == 0);

    auto* character = dynamic_cast<juce::AudioParameterChoice*> (
        apvts.getParameter ("lim_character"));
    REQUIRE (character != nullptr);
    REQUIRE (character->choices.size() == 4);
    CHECK (character->choices[0] == "Aggressive");
    CHECK (character->choices[1] == "Quick");
    CHECK (character->choices[2] == "Smooth");
    CHECK (character->choices[3] == "Calm");
    CHECK (character->getIndex() == 2);

    auto* zoom = dynamic_cast<juce::AudioParameterChoice*> (
        apvts.getParameter ("zoom"));
    REQUIRE (zoom != nullptr);
    REQUIRE (zoom->choices.size() == 5);
    CHECK (zoom->choices[0] == "75%");
    CHECK (zoom->choices[1] == "100%");
    CHECK (zoom->choices[2] == "125%");
    CHECK (zoom->choices[3] == "150%");
    CHECK (zoom->choices[4] == "200%");
    CHECK (zoom->getIndex() == 1);
}

TEST_CASE ("parameters: FR-11 defaults and FR-21 automation flags", "[parameters]")
{
    TryHardProcessor processor;
    auto& apvts = processor.getApvts();

    checkDefaults (processor);

    for (const auto* id : kIds)
    {
        auto* param = apvts.getParameter (id);
        REQUIRE (param != nullptr);
        CHECK (param->isAutomatable() == isAutomatableId (id));
    }
}

TEST_CASE ("state: version 1 round-trips all ten parameters", "[state]")
{
    TryHardProcessor source;
    setPhysicalValue (source, "global_gain", 12.34f);
    setPhysicalValue (source, "side_trim", -2.5f);
    setPhysicalValue (source, "ws_steepness", 75.5f);
    setPhysicalValue (source, "clip_enable", 1.0f);
    setPhysicalValue (source, "lim_mode", 1.0f);
    setPhysicalValue (source, "lim_ceiling", -1.5f);
    setPhysicalValue (source, "lim_release", 250.0f);
    setPhysicalValue (source, "lim_character", 3.0f);
    setPhysicalValue (source, "lim_link", 42.5f);
    setPhysicalValue (source, "zoom", 3.0f);

    std::array<float, 10> expected {};
    for (size_t i = 0; i < kIds.size(); ++i)
        expected[i] = rawValue (source, kIds[i]);

    juce::MemoryBlock blob;
    source.getStateInformation (blob);
    REQUIRE (blob.getSize() > 0);

    auto xml = juce::AudioProcessor::getXmlFromBinary (
        blob.getData(), static_cast<int> (blob.getSize()));
    REQUIRE (xml != nullptr);
    CHECK (xml->getTagName() == "STATE");
    REQUIRE (xml->hasAttribute ("stateVersion"));
    CHECK (xml->getIntAttribute ("stateVersion") == 1);
    REQUIRE (xml->getNumChildElements() == 10);
    // APVTS serializes each parameter as a PARAM child with an `id`
    // property and a `value` property (TS §5 state v1 shape). APVTS
    // inserts children in sorted std::map order, so match by id rather
    // than relying on order.
    juce::StringArray savedIds;
    for (int i = 0; i < xml->getNumChildElements(); ++i)
    {
        const auto* child = xml->getChildElement (i);
        REQUIRE (child != nullptr);
        CHECK (child->getTagName() == "PARAM");
        CHECK (child->hasAttribute ("value"));
        savedIds.add (child->getStringAttribute ("id"));
    }
    for (const auto* id : kIds)
        CHECK (savedIds.contains (id));
    CHECK_FALSE (savedIds.contains ("ws_enable"));

    TryHardProcessor restored;
    restored.setStateInformation (blob.getData(),
                                  static_cast<int> (blob.getSize()));
    for (size_t i = 0; i < kIds.size(); ++i)
        CHECK (approx (rawValue (restored, kIds[i]), expected[i]));
}

TEST_CASE ("state: default state resets non-default target to defaults", "[state]")
{
    TryHardProcessor source;
    juce::MemoryBlock blob;
    source.getStateInformation (blob);
    REQUIRE (blob.getSize() > 0);

    TryHardProcessor restored;
    fillNonDefaults (restored);
    restored.setStateInformation (blob.getData(),
                                  static_cast<int> (blob.getSize()));
    checkDefaults (restored);
}

TEST_CASE ("state: unknown, missing version, wrong root and garbage are ignored", "[state]")
{
    TryHardProcessor donor;
    setPhysicalValue (donor, "global_gain", 9.0f);
    setPhysicalValue (donor, "zoom", 4.0f);
    juce::MemoryBlock donorBlob;
    donor.getStateInformation (donorBlob);
    REQUIRE (donorBlob.getSize() > 0);

    auto makeMutatedBlob = [] (const juce::MemoryBlock& source,
                               int version, bool includeVersion)
    {
        auto xml = juce::AudioProcessor::getXmlFromBinary (
            source.getData(), static_cast<int> (source.getSize()));
        REQUIRE (xml != nullptr);
        if (includeVersion)
            xml->setAttribute ("stateVersion", version);
        else
            xml->removeAttribute ("stateVersion");
        juce::MemoryBlock out;
        juce::AudioProcessor::copyXmlToBinary (*xml, out);
        return out;
    };

    const auto unknownVersion = makeMutatedBlob (donorBlob, 2, true);
    const auto missingVersion = makeMutatedBlob (donorBlob, 0, false);

    juce::MemoryBlock wrongRootBlob;
    {
        juce::XmlElement wrongRoot ("NOT_STATE");
        wrongRoot.setAttribute ("stateVersion", 1);
        juce::AudioProcessor::copyXmlToBinary (wrongRoot, wrongRootBlob);
    }

    {
        TryHardProcessor target;
        fillNonDefaults (target);
        target.setStateInformation (unknownVersion.getData(),
                                    static_cast<int> (unknownVersion.getSize()));
        checkNonDefaultsRetained (target);
    }
    {
        TryHardProcessor target;
        fillNonDefaults (target);
        target.setStateInformation (missingVersion.getData(),
                                    static_cast<int> (missingVersion.getSize()));
        checkNonDefaultsRetained (target);
    }
    {
        TryHardProcessor target;
        fillNonDefaults (target);
        target.setStateInformation (wrongRootBlob.getData(),
                                    static_cast<int> (wrongRootBlob.getSize()));
        checkNonDefaultsRetained (target);
    }
    {
        TryHardProcessor target;
        fillNonDefaults (target);
        const char garbage[] = "not a session blob";
        target.setStateInformation (garbage,
                                    static_cast<int> (sizeof (garbage)));
        checkNonDefaultsRetained (target);
    }
}
