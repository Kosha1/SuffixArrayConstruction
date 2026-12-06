add_library(sac_common STATIC
  alphabet.cpp
  cli.cpp
  hash.cpp
  mapped_file.cpp
  sa_bruteforce.cpp
  sa_io.cpp
  sa_profile.cpp
)

# Headers are included as "common/<name>.hpp", so src/ is the include root.
target_include_directories(sac_common PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(sac_common PUBLIC sac_flags)

# Stage timers are compiled in only on request: they sit inside the loops that
# account for most of the runtime, so a measured build must not carry them.
# Defined here rather than per algorithm because both SA-IS and skew report
# into the one accumulator, and the macros must expand the same way in all of
# them or the slots disagree about whether they exist.
if(SAC_PROFILE)
  target_compile_definitions(sac_common PUBLIC SAC_PROFILE)
endif()
