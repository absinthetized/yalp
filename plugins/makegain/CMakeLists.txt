cmake_minimum_required(VERSION 3.24)

# MakeGain — chain-wide automatic make-gain plugin (AGPLv3).
# The version below is MakeGain's only version truth: `juce_add_plugin`
# derives JucePlugin_VersionString and bundle metadata from it, and the
# release tag (`makegain-vX.Y.Z`) is checked against it by
# scripts/check-version.sh.
project(MakeGain
  VERSION 0.3.2
  DESCRIPTION "MakeGain — chain-wide automatic make-gain plugin (AGPLv3)"
  LANGUAGES C CXX)

# --- build stamp (provenance, not version truth) ---------------------------
# The short git sha is compiled in so a LOADED binary can be identified:
# the editor shows "version · sha" in its title row, and tooling can read
# it back with `strings`. Version truth stays project(VERSION) above
# (`juce_add_plugin` derives JucePlugin_VersionString + bundle metadata
# from it). Outside a git checkout (release tarball) the stamp degrades
# to "unknown" — the build must never depend on git being present.
#
# The `.git` test and the git working directory use CMAKE_SOURCE_DIR (the
# repo root, where the orchestrator CMakeLists.txt lives), not this plugin
# subdirectory: the stamp identifies the whole checkout, and git only
# resolves from the root.
set(MAKEGAIN_BUILD_SHA "unknown")
if(EXISTS "${CMAKE_SOURCE_DIR}/.git")
  execute_process(
    COMMAND git rev-parse --short HEAD
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
    OUTPUT_VARIABLE _makegain_git_sha
    OUTPUT_STRIP_TRAILING_WHITESPACE
    ERROR_QUIET)
  if(_makegain_git_sha)
    set(MAKEGAIN_BUILD_SHA "${_makegain_git_sha}")
    # "+dirty" only for tracked-file modifications — ignored build output
    # and untracked scratch must not make a test build look different.
    execute_process(
      COMMAND git status --porcelain --untracked-files=no
      WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
      OUTPUT_VARIABLE _makegain_git_dirty
      OUTPUT_STRIP_TRAILING_WHITESPACE
      ERROR_QUIET)
    if(_makegain_git_dirty)
      string(APPEND MAKEGAIN_BUILD_SHA "+dirty")
    endif()
  endif()
endif()
message(STATUS "MakeGain build stamp: ${PROJECT_VERSION} · ${MAKEGAIN_BUILD_SHA}")

# --- plugin target (C3: VST3; C4 adds CLAP + AU) ----------------------------
juce_add_plugin(MakeGain
  PRODUCT_NAME              "MakeGain"
  COMPANY_NAME              "yalp authors"
  BUNDLE_ID                 "org.auto-make-gain.makegain"
  PLUGIN_MANUFACTURER_CODE  Amkg
  PLUGIN_CODE               Mkn1
  FORMATS                   VST3 AU
  IS_SYNTH                  FALSE
  NEEDS_MIDI_INPUT          FALSE
  NEEDS_MIDI_OUTPUT         FALSE
  IS_MIDI_EFFECT            FALSE
  COPY_PLUGIN_AFTER_BUILD   TRUE)

target_sources(MakeGain PRIVATE
  src/plugin/MakeGainProcessor.cpp
  src/plugin/MakeGainProcessor.h
  src/ui/MakeGainEditor.cpp
  src/ui/MakeGainEditor.h
  # MakeGain-specific DSP: the processor calls the gain machine, so these
  # compilation units join the plugin target. They are not in the kit —
  # their parameters (80 Hz floor, ramp constants) are plugin design.
  src/dsp/gain_computer.cpp
  src/dsp/fast_level.cpp)

target_include_directories(MakeGain PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/src)

target_compile_definitions(MakeGain PUBLIC
  JUCE_WEB_BROWSER=0
  JUCE_USE_CURL=0
  JUCE_VST3_CAN_REPLACE_VST2=0
  # Linux build-dependency reduction (TS §3.6/§6; official JUCE doc
  # juce-framework/JUCE@develop/docs/Linux Dependencies.md):
  # juce_audio_devices and juce_audio_processors probe pkg-config for
  # JACK and LADSPA unless these flags are set — and a plugin never
  # hosts other plugins over JACK/LADSPA. Dropping these deps keeps a
  # fresh Fedora bootstrap to core packages only.
  JUCE_JACK=0
  JUCE_PLUGINHOST_LADSPA=0)

# Build stamp for the editor/status tools (see the capture block at the
# top of this file). The escaped quotes make the C++ side see a string
# literal: -DMAKEGAIN_BUILD_SHA="<sha>".
target_compile_definitions(MakeGain PRIVATE
  "MAKEGAIN_BUILD_SHA=\"${MAKEGAIN_BUILD_SHA}\"")

target_link_libraries(MakeGain PRIVATE
  juce::juce_audio_utils
  juce::juce_audio_processors
  # Shared, JUCE-free DSP (K-weighting + loudness meter).
  kit_dsp
  # CLAP wrapper layer (free-audio/clap-juce-extensions). NOTE: the target
  # is plain-named (no :: alias) — the repo ships no ALIAS for it.
  clap_juce_extensions)

# CLAP generation (free-audio/clap-juce-extensions): do NOT put "CLAP" in
# FORMATS — the extension layers it onto this target at configure/build.
clap_juce_extensions_plugin(TARGET MakeGain
  CLAP_ID      "org.auto-make-gain.makegain"
  CLAP_FEATURES audio-effect)

# Disclaimer: JUCE 8 (AGPLv3 route) propagates to this program — AGPLv3,
# see LICENSE and tech_specs §2.

# --- test target (C5): JUCE-independent, runs under sanitizers --------------
# (TS §7: sanitizers stay OUT of plugin builds; only the unit-test lane.)
add_executable(makegain_tests
  tests/dsp/framework_sanity.cpp
  tests/dsp/gain_computer_test.cpp
  tests/dsp/fast_level_test.cpp
  src/dsp/gain_computer.cpp
  src/dsp/fast_level.cpp)

# Plugin DSP headers are included by name from the tests; shared DSP headers
# arrive through kit_dsp's PUBLIC include directory.
target_include_directories(makegain_tests PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/src/dsp)

target_link_libraries(makegain_tests PRIVATE
  Catch2::Catch2WithMain
  kit_dsp)

kit_apply_warnings(makegain_tests)

if(KIT_SANITIZERS)
  # ASan (incl. LeakSanitizer) + UBSan, owner-approved memory-safety lane.
  target_compile_options(makegain_tests PRIVATE
    -fsanitize=address,undefined
    -fno-omit-frame-pointer
    -g)
  target_link_options(makegain_tests PRIVATE
    -fsanitize=address,undefined)
endif()

# Namespaced so `ctest -R '^makegain\.'` selects this plugin's suite.
add_test(NAME makegain.framework COMMAND makegain_tests)

# --- dev target -------------------------------------------------------------
# juce_add_plugin's per-format targets are separate (MakeGain is the shared
# code only; MakeGain_VST3 / MakeGain_AU / MakeGain_CLAP build and copy the
# bundles), so the dev target must name every format the users install —
# otherwise `check-all.sh --plugin makegain` leaves stale VST3/AU copies in
# the plugin folders. Tests ride along so one name builds the whole dev lane
# (`cmake --build <dir> --target makegain_dev`).
add_custom_target(makegain_dev
  DEPENDS MakeGain MakeGain_AU MakeGain_VST3 MakeGain_CLAP makegain_tests)

kit_apply_warnings(MakeGain)
