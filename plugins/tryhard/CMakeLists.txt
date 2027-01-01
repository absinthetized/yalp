# SPDX-License-Identifier: AGPL-3.0-or-later
# Copyright (C) 2026 yalp authors
#
# TryHard — final-loudness channel strip plugin (AGPLv3), second plugin in
# the yalp monorepo (TryHard_TS-v0.1.md §1, §8 M0).
# The version below is TryHard's only version truth: `juce_add_plugin`
# derives JucePlugin_VersionString and bundle metadata from it, and the
# release tag (`tryhard-vX.Y.Z`) is checked against it by
# scripts/check-version.sh.
cmake_minimum_required(VERSION 3.24)

project(TryHard
  VERSION 0.1.0
  DESCRIPTION "TryHard — final-loudness channel strip plugin (AGPLv3)"
  LANGUAGES C CXX)

# --- build stamp (provenance, not version truth) ---------------------------
# Same pattern as MakeGain: compile the short git sha of the repo checkout
# into the plugin/editor so a loaded binary can be identified. Outside a
# checkout (release tarball) the stamp degrades to "unknown" — the build
# never depends on git being present.
set(TRYHARD_BUILD_SHA "unknown")
if(EXISTS "${CMAKE_SOURCE_DIR}/.git")
  execute_process(
    COMMAND git rev-parse --short HEAD
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
    OUTPUT_VARIABLE _tryhard_git_sha
    OUTPUT_STRIP_TRAILING_WHITESPACE
    ERROR_QUIET)
  if(_tryhard_git_sha)
    set(TRYHARD_BUILD_SHA "${_tryhard_git_sha}")
    # "+dirty" only for tracked-file modifications — ignored build output
    # and untracked scratch must not make a test build look different.
    execute_process(
      COMMAND git status --porcelain --untracked-files=no
      WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
      OUTPUT_VARIABLE _tryhard_git_dirty
      OUTPUT_STRIP_TRAILING_WHITESPACE
      ERROR_QUIET)
    if(_tryhard_git_dirty)
      string(APPEND TRYHARD_BUILD_SHA "+dirty")
    endif()
  endif()
endif()
message(STATUS "TryHard build stamp: ${PROJECT_VERSION} · ${TRYHARD_BUILD_SHA}")

# --- plugin target ----------------------------------------------------------
# Identity is frozen in TryHard_TS-v0.1.md §1 (owner ruling 2026-12-26).
# Formats: VST3 + AU through JUCE; CLAP is layered on by
# clap_juce_extensions_plugin() below (never listed in FORMATS).
juce_add_plugin(TryHard
  PRODUCT_NAME              "TryHard"
  COMPANY_NAME              "yalp authors"
  BUNDLE_ID                 "org.yalp.tryhard"
  PLUGIN_MANUFACTURER_CODE  Yalp
  PLUGIN_CODE               TryH
  FORMATS                   VST3 AU
  IS_SYNTH                  FALSE
  NEEDS_MIDI_INPUT          FALSE
  NEEDS_MIDI_OUTPUT         FALSE
  IS_MIDI_EFFECT            FALSE
  COPY_PLUGIN_AFTER_BUILD   TRUE)

target_sources(TryHard PRIVATE
  src/dsp/chain.cpp
  src/dsp/chain.h
  src/dsp/constants.h
  src/dsp/gain_stage.cpp
  src/dsp/gain_stage.h
  src/dsp/limiter.cpp
  src/dsp/limiter.h
  src/dsp/meters.cpp
  src/dsp/meters.h
  src/dsp/smoother.h
  src/plugin/TryHardProcessor.cpp
  src/plugin/TryHardProcessor.h
  src/plugin/parameters.cpp
  src/plugin/parameters.h
  src/plugin/state.cpp
  src/plugin/state.h
  src/ui/TryHardEditor.cpp
  src/ui/TryHardEditor.h)

target_include_directories(TryHard PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/src)

target_compile_definitions(TryHard PUBLIC
  JUCE_WEB_BROWSER=0
  JUCE_USE_CURL=0
  JUCE_VST3_CAN_REPLACE_VST2=0
  # Linux build-dependency reduction, same as MakeGain: a plugin never
  # hosts other plugins over JACK/LADSPA, so do not probe for them.
  JUCE_JACK=0
  JUCE_PLUGINHOST_LADSPA=0)

# Build stamp for the editor/status tools (see the capture block above).
target_compile_definitions(TryHard PRIVATE
  "TRYHARD_BUILD_SHA=\"${TRYHARD_BUILD_SHA}\"")

target_link_libraries(TryHard PRIVATE
  juce::juce_audio_utils
  juce::juce_audio_processors
  # CLAP wrapper layer (free-audio/clap-juce-extensions). The target is
  # plain-named (no :: alias), same as MakeGain.
  clap_juce_extensions)

# CLAP generation: do NOT put "CLAP" in FORMATS.
clap_juce_extensions_plugin(TARGET TryHard
  CLAP_ID      "org.yalp.tryhard"
  CLAP_FEATURES audio-effect)

kit_apply_warnings(TryHard)

# --- JUCE-free test target (Catch2, sanitizer lane) -------------------------
# TryHard's DSP stays plugin-local and JUCE-free (TS §1). M0 carried the
# framework placeholder; M1 adds the DSP tests and src/dsp/*.cpp here so the
# sanitizer presets instrument the DSP sources.
add_executable(tryhard_tests
  tests/dsp/framework_sanity.cpp
  tests/dsp/smoother_test.cpp
  tests/dsp/gain_stage_test.cpp
  tests/dsp/limiter_test.cpp
  tests/dsp/meters_test.cpp
  tests/dsp/chain_test.cpp
  src/dsp/gain_stage.cpp
  src/dsp/limiter.cpp
  src/dsp/meters.cpp
  src/dsp/chain.cpp)

target_include_directories(tryhard_tests PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/src/dsp)

target_link_libraries(tryhard_tests PRIVATE
  Catch2::Catch2WithMain)

kit_apply_warnings(tryhard_tests)

if(KIT_SANITIZERS)
  # ASan (incl. LeakSanitizer on Linux) + UBSan, same as MakeGain.
  target_compile_options(tryhard_tests PRIVATE
    -fsanitize=address,undefined
    -fno-omit-frame-pointer
    -g)
  target_link_options(tryhard_tests PRIVATE
    -fsanitize=address,undefined)
endif()

# Namespaced so `ctest -R '^tryhard\.'` selects this plugin's suite.
# Each entry runs one Catch2 tag so a failing new DSP suite does not take
# the framework placeholder down with it.
add_test(NAME tryhard.framework COMMAND tryhard_tests "[framework]")
add_test(NAME tryhard.smoother  COMMAND tryhard_tests "[smoother]")
add_test(NAME tryhard.gain      COMMAND tryhard_tests "[gain]")
add_test(NAME tryhard.limiter   COMMAND tryhard_tests "[limiter]")
add_test(NAME tryhard.meters    COMMAND tryhard_tests "[meters]")
add_test(NAME tryhard.chain     COMMAND tryhard_tests "[chain]")

# --- JUCE-linked plumbing tests (state/parameters/buses/bypass) --------------
# Plugin targets are not built under sanitizers (TS §7); this target links
# the TryHard shared-code library and runs every preset untinted.
add_executable(tryhard_plugin_tests
  tests/plugin/plumbing_test.cpp
  tests/plugin/buses_bypass_test.cpp
  tests/plugin/dsp_wiring_test.cpp)

target_include_directories(tryhard_plugin_tests PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/src)

target_link_libraries(tryhard_plugin_tests PRIVATE
  TryHard
  Catch2::Catch2WithMain
  juce::juce_audio_processors
  juce::juce_audio_utils)

kit_apply_warnings(tryhard_plugin_tests)

add_test(NAME tryhard.identity   COMMAND tryhard_plugin_tests "[identity]")
add_test(NAME tryhard.parameters COMMAND tryhard_plugin_tests "[parameters]")
add_test(NAME tryhard.state      COMMAND tryhard_plugin_tests "[state]")
add_test(NAME tryhard.buses      COMMAND tryhard_plugin_tests "[buses]")
add_test(NAME tryhard.bypass     COMMAND tryhard_plugin_tests "[bypass]")
add_test(NAME tryhard.wiring     COMMAND tryhard_plugin_tests "[wiring]")

# --- dev target -------------------------------------------------------------
# Builds the shared code, all format bundles and both test executables so
# `cmake --build <dir> --target tryhard_dev` and
# `scripts/check-all.sh --plugin tryhard` cover the whole plugin lane.
add_custom_target(tryhard_dev
  DEPENDS TryHard TryHard_AU TryHard_VST3 TryHard_CLAP
          tryhard_tests tryhard_plugin_tests)
