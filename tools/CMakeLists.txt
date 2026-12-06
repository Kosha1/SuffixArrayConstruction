foreach(tool text_stats sa_dump sa_diff)
  add_executable(${tool} ${tool}.cpp)
  target_link_libraries(${tool} PRIVATE sac_common)
endforeach()

add_executable(sa_verify sa_verify.cpp)
target_link_libraries(sa_verify PRIVATE sac_common sac_verify)

# sa_build is the one tool that needs the baseline libraries. It also links the
# verifier, for --verify.
add_executable(sa_build sa_build.cpp)
target_link_libraries(sa_build PRIVATE sac_common sac_baselines sac_sais sac_skew sac_verify)
