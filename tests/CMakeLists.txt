# .sa32 format and brute force sa reference-builder tests. Fast -- they run on hand-sized
# inputs plus 256 KiB corpus prefixes, so they belong in the default test run.
add_test(
  NAME sa_format
  COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/sa_format_test.sh $<TARGET_FILE_DIR:sa_build>
)

# tests if sa implementations agree with brute force refernece, and libsais and divsufsort
# were built without OpenMP.
add_test(
  NAME baselines
  COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/baseline_test.sh $<TARGET_FILE_DIR:sa_build>
)

# tests the command line surface of the sa_verify tool (exit codes, missing files, etc.)
add_test(
  NAME verify_cli
  COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/verify_test.sh $<TARGET_FILE_DIR:sa_build>
)

add_executable(verify_exhaustive verify_exhaustive.cpp)
target_link_libraries(verify_exhaustive PRIVATE sac_common sac_verify)
# tests the logic of the suffix array verification algorithm
add_test(NAME verify_exhaustive COMMAND verify_exhaustive)

# Every construction algorithm: each one against brute force on every short
# string, plus the shapes that stress recursion. This is the test that finds
# construction bugs; corpus text does not.
add_executable(sa_exhaustive sa_exhaustive.cpp)
target_link_libraries(sa_exhaustive PRIVATE sac_common sac_sais sac_skew sac_verify)
add_test(NAME sa_exhaustive COMMAND sa_exhaustive)

set_tests_properties(sa_format baselines verify_cli verify_exhaustive sa_exhaustive
  PROPERTIES LABELS unit)
