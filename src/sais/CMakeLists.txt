# Two implementations, always both built and both tested: sais_naive is the
# naive implementation and  control, sais_opt is where optimisation happens. Keeping them as
# separate files rather than one flag-parameterised implementation is
# deliberate for easy comparison
add_library(sac_sais STATIC
  sais_naive.cpp
  sais_opt.cpp
)

target_include_directories(sac_sais PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(sac_sais PUBLIC sac_common)
