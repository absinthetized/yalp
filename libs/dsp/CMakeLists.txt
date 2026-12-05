# libs/dsp — shared DSP, JUCE-free by contract (CMake test).
#
# Units live here only when they are kit material: specified by a standard,
# allocation/lock/I/O-free after construction, and not already covered by an
# existing dependency (see doc/ai/m4-monorepo-plan.md, DSP threshold).
# Plugin-specific DSP (gain_computer, fast_level) stays under its plugin.

add_library(kit_dsp STATIC
  k_weighting.cpp
  k_weighting.h
  loudness_meter.cpp
  loudness_meter.h)

target_include_directories(kit_dsp PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

# The static library is linked into the plugin modules (shared objects), so
# its objects must be position-independent.
set_target_properties(kit_dsp PROPERTIES POSITION_INDEPENDENT_CODE ON)

kit_apply_warnings(kit_dsp)

# Tests link Catch2 only, so the red/green loop stays in seconds and the
# compile itself rejects a JUCE include in this directory.
add_executable(kit_dsp_tests
  tests/k_weighting_test.cpp
  tests/loudness_meter_test.cpp
  k_weighting.cpp
  loudness_meter.cpp)

target_link_libraries(kit_dsp_tests PRIVATE
  Catch2::Catch2WithMain
  kit_dsp)

kit_apply_warnings(kit_dsp_tests)

if(KIT_SANITIZERS)
  # ASan (incl. LeakSanitizer) + UBSan, owner-approved memory-safety lane.
  target_compile_options(kit_dsp_tests PRIVATE
    -fsanitize=address,undefined
    -fno-omit-frame-pointer
    -g)
  target_link_options(kit_dsp_tests PRIVATE
    -fsanitize=address,undefined)
endif()

# Namespaced so `ctest -R '^kitdsp\.'` selects the shared suite.
add_test(NAME kitdsp.framework COMMAND kit_dsp_tests)
