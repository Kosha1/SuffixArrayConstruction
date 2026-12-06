add_library(sac_verify STATIC sa_verify.cpp)

target_include_directories(sac_verify PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(sac_verify PUBLIC sac_common)
