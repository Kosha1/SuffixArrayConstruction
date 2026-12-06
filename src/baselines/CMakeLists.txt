add_library(sac_baselines STATIC baselines.cpp)

target_include_directories(sac_baselines PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(sac_baselines
  PUBLIC sac_common
  PRIVATE sac_divsufsort sac_libsais
)
