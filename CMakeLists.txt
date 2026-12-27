cmake_minimum_required(VERSION 3.24)

# --- orchestrator -----------------------------------------------------------
# The root project configures the kit (pinned dependencies, warnings helper)
# and pulls in every plugin and shared library. It carries NO version: version
# truth belongs to each plugin's own CMakeLists.txt, because plugins release
# independently (`makegain-v0.3.0`, future `<plugin>-v*` tags).
project(yalp
  DESCRIPTION "yalp — JUCE plugin kit and plugins (AGPLv3)"
  LANGUAGES C CXX)

# C++20 build mode restricted to C++17-compatible features (TS §1.1).
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

include(FetchContent)
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/deps-pins.cmake)
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/warnings.cmake)

# --- dependency declarations (pins in cmake/deps-pins.cmake) --------------
FetchContent_Declare(JUCE
  GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
  GIT_TAG        ${MAKEGAIN_JUCE_TAG}
  GIT_SHALLOW    TRUE)

# Commit-hash pin: no GIT_SHALLOW (shallow clones can't check out raw hashes).
FetchContent_Declare(clap-juce-extensions
  GIT_REPOSITORY https://github.com/free-audio/clap-juce-extensions.git
  GIT_TAG        ${MAKEGAIN_CLAP_JUCE_EXT_COMMIT})

FetchContent_Declare(Catch2
  GIT_REPOSITORY https://github.com/catchorg/Catch2.git
  GIT_TAG        ${MAKEGAIN_CATCH2_TAG}
  GIT_SHALLOW    TRUE)

message(STATUS "yalp dependency pins: JUCE=${MAKEGAIN_JUCE_TAG} "
               "clap-juce-extensions=${MAKEGAIN_CLAP_JUCE_EXT_COMMIT} "
               "Catch2=${MAKEGAIN_CATCH2_TAG}")

# --- fetch order matters: JUCE first, then the CLAP extension layer --------
FetchContent_MakeAvailable(JUCE)
FetchContent_MakeAvailable(clap-juce-extensions)
FetchContent_MakeAvailable(Catch2)

message(STATUS "JUCE ${JUCE_VERSION} available; clap_juce_extensions + Catch2 available")

# --- components -------------------------------------------------------------
# One configure tree serves every plugin; `cmake --build <dir> --target
# <plugin>_dev` builds one plugin, the default target builds all.
enable_testing()

add_subdirectory(libs/dsp)
add_subdirectory(plugins/makegain)
add_subdirectory(plugins/tryhard)
