# Baseline suffix array libraries, fetched and built from source.
#
# Pinned to exact commits rather than branches or tags: a moving dependency
# would make benchmark numbers unreproducible, and "which libsais?" is a
# question the report has to be able to answer.
#
#   libdivsufsort -- no release since 2.0.1 (2010); master has been stable for
#                    years and is what the literature benchmarks against, so we
#                    pin its current head.
#   libsais       -- tag v2.9.1.
set(SAC_DIVSUFSORT_COMMIT 5f60d6f026c30fb4ac296f696b3c8b0eb71bd428)
set(SAC_LIBSAIS_COMMIT 1aae6344b8a58f00626f001b1fe33bdbecd5e469)

# Both libraries are built strictly single-threaded. The comparison is against a
# single-threaded SA-IS implementation; an OpenMP baseline would measure core
# count rather than algorithm. tests/baseline_test.sh asserts that no OpenMP
# symbols made it into either archive.
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BUILD_DIVSUFSORT64 OFF CACHE BOOL "" FORCE)
set(USE_OPENMP OFF CACHE BOOL "" FORCE)
set(LIBSAIS_USE_OPENMP OFF CACHE BOOL "" FORCE)
set(LIBSAIS_BUILD_SHARED_LIB OFF CACHE BOOL "" FORCE)

include(FetchContent)

FetchContent_Declare(divsufsort
  GIT_REPOSITORY https://github.com/y-256/libdivsufsort.git
  GIT_TAG ${SAC_DIVSUFSORT_COMMIT}
)
FetchContent_Declare(libsais
  GIT_REPOSITORY https://github.com/IlyaGrebnov/libsais.git
  GIT_TAG ${SAC_LIBSAIS_COMMIT}
)

FetchContent_MakeAvailable(divsufsort libsais)

# Give the baselines the same optimization flags as our own code, so that a
# benchmark compares algorithms rather than compiler settings. Both libraries
# otherwise inherit only CMAKE_BUILD_TYPE's -O3.
if(SAC_NATIVE AND SAC_HAS_MARCH_NATIVE)
  target_compile_options(divsufsort PRIVATE -march=native)
  target_compile_options(libsais PRIVATE -march=native)
endif()

# libdivsufsort predates target-based CMake: it sets directory-scoped include
# paths, so its own target carries no usable include directory, and its public
# header is generated into the build tree. Wrap both libraries in interface
# targets so that dependents need to know none of this.
add_library(sac_divsufsort INTERFACE)
target_link_libraries(sac_divsufsort INTERFACE divsufsort)
target_include_directories(sac_divsufsort INTERFACE
  ${divsufsort_SOURCE_DIR}/include
  ${divsufsort_BINARY_DIR}/include
)

add_library(sac_libsais INTERFACE)
target_link_libraries(sac_libsais INTERFACE libsais)

# Recorded for the report and for tests/baseline_test.sh to check against.
file(WRITE ${CMAKE_BINARY_DIR}/baseline_versions.txt
  "divsufsort ${SAC_DIVSUFSORT_COMMIT}\nlibsais ${SAC_LIBSAIS_COMMIT}\n")

# Also appended to the build's own description, so one file fully identifies
# what produced a given set of numbers.
file(APPEND ${CMAKE_BINARY_DIR}/build_config.txt
  "divsufsort_commit ${SAC_DIVSUFSORT_COMMIT}\nlibsais_commit ${SAC_LIBSAIS_COMMIT}\n")
