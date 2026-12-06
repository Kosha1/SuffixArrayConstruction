cmake_minimum_required(VERSION 3.20)
project(SuffixArrayConstruct LANGUAGES C CXX)

# Prefer the presets in CMakePresets.json (`cmake --list-presets`), which pin
# both the compiler and the build type. A bare `cmake -S . -B dir` still works
# and defaults to Release -- but it says so, because a build type silently
# inherited from a stale cache is how an unoptimized tree ends up being
# benchmarked.
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
  message(STATUS "No CMAKE_BUILD_TYPE given; defaulting to Release")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(SAC_NATIVE "Build with -march=native" ON)
option(SAC_ASSERTS "Keep assert() enabled in optimized builds" OFF)
option(SAC_PROFILE "Compile the construction stage timers into the build" OFF)

# Flags shared by every target in the project.
add_library(sac_flags INTERFACE)
target_compile_options(sac_flags INTERFACE -Wall -Wextra -Wpedantic)

if(SAC_NATIVE)
  include(CheckCXXCompilerFlag)
  check_cxx_compiler_flag(-march=native SAC_HAS_MARCH_NATIVE)
  if(SAC_HAS_MARCH_NATIVE)
    target_compile_options(sac_flags INTERFACE -march=native)
  endif()
endif()

# Optimized build that still checks invariants -- useful while bringing up SA-IS
# on real corpus sizes, where a Debug build is too slow to be practical.
if(SAC_ASSERTS)
  target_compile_options(sac_flags INTERFACE -UNDEBUG)
endif()

# --- configuration summary -------------------------------------------------
#
# Printed at configure time and written to build_config.txt, so a timing can
# always be attributed to a compiler and a set of flags. Timings are only
# comparable within one compiler and one build type, and the project has
# already been bitten once by numbers taken from a tree whose settings had
# silently changed.

string(TOUPPER "${CMAKE_BUILD_TYPE}" SAC_CONFIG_UPPER)
get_target_property(SAC_SHARED_FLAGS sac_flags INTERFACE_COMPILE_OPTIONS)
string(REPLACE ";" " " SAC_SHARED_FLAGS "${SAC_SHARED_FLAGS}")
string(STRIP "${CMAKE_CXX_FLAGS} ${CMAKE_CXX_FLAGS_${SAC_CONFIG_UPPER}} ${SAC_SHARED_FLAGS}"
       SAC_EFFECTIVE_FLAGS)
string(REGEX REPLACE " +" " " SAC_EFFECTIVE_FLAGS "${SAC_EFFECTIVE_FLAGS}")

if(NOT CMAKE_BUILD_TYPE STREQUAL "Release")
  set(SAC_TIMING_NOTE "NO -- unoptimized; do not take timings from this build")
elseif(SAC_PROFILE)
  set(SAC_TIMING_NOTE "stage shares only -- the timers perturb absolute times")
else()
  set(SAC_TIMING_NOTE "yes -- timings from this build are meaningful")
endif()

file(WRITE ${CMAKE_BINARY_DIR}/build_config.txt
  "build_type ${CMAKE_BUILD_TYPE}\n"
  "compiler_id ${CMAKE_CXX_COMPILER_ID}\n"
  "compiler_version ${CMAKE_CXX_COMPILER_VERSION}\n"
  "compiler_path ${CMAKE_CXX_COMPILER}\n"
  "cxx_flags ${SAC_EFFECTIVE_FLAGS}\n"
  "sac_native ${SAC_NATIVE}\n"
  "sac_asserts ${SAC_ASSERTS}\n"
  "sac_profile ${SAC_PROFILE}\n")

add_subdirectory(external)
add_subdirectory(src/common)
add_subdirectory(src/baselines)
add_subdirectory(src/sais)
add_subdirectory(src/skew)
add_subdirectory(src/verify)
add_subdirectory(tools)

enable_testing()
add_subdirectory(tests)

# Printed last, so it is what you actually see after a configure rather than
# something scrolled off the top by the fetched libraries' own checks.
message(STATUS "")
message(STATUS "SuffixArrayConstruct")
message(STATUS "  build type   ${CMAKE_BUILD_TYPE}")
message(STATUS "  compiler     ${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}")
message(STATUS "               ${CMAKE_CXX_COMPILER}")
message(STATUS "  flags        ${SAC_EFFECTIVE_FLAGS}")
message(STATUS "  SAC_NATIVE   ${SAC_NATIVE}")
message(STATUS "  SAC_ASSERTS  ${SAC_ASSERTS}")
message(STATUS "  SAC_PROFILE  ${SAC_PROFILE}")
message(STATUS "  optimized    ${SAC_TIMING_NOTE}")
message(STATUS "  recorded in  ${CMAKE_BINARY_DIR}/build_config.txt")
message(STATUS "")
