add_library(sac_skew STATIC
  skew_naive.cpp
  skew_opt.cpp
)

target_include_directories(sac_skew PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(sac_skew PUBLIC sac_common)
