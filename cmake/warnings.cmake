# Per-source warning flags for kit and plugin sources.
#
# The build previously passed no warning flags, so a dead static helper
# compiled silently. Flags must be set per source file, not per target:
# JUCE module sources compile inside the consuming target
# (CMakeFiles/MakeGain.dir/_deps/...), so a target-level -Werror promotes
# GCC warnings in JUCE's bundled opus code to build errors.
#
# Only paths owned by this repo get the flags: sources listed relative to a
# component's CMakeLists (libs/dsp, plugins/<name>) or absolute paths under
# libs/ or plugins/. Dependency sources arrive as absolute paths under the
# build directory and stay exempt.
#
# Usage: kit_apply_warnings(<target>) after the target's sources are set.
function(kit_apply_warnings target)
  if(NOT CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    return()
  endif()
  get_target_property(_kit_sources ${target} SOURCES)
  foreach(_kit_src IN LISTS _kit_sources)
    if(_kit_src MATCHES "^/" AND NOT _kit_src MATCHES "/(libs|plugins)/")
      continue()   # fetched dependency source (JUCE, opus, Catch2, ...)
    endif()
    set_property(SOURCE ${_kit_src} APPEND PROPERTY COMPILE_OPTIONS
      -Wall -Wextra -Werror)
  endforeach()
endfunction()
