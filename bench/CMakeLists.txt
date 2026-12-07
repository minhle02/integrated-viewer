add_executable(iv_bench FilterSets.cpp LoadBench.cpp RowChecker.cpp)
target_link_libraries(iv_bench PRIVATE
  iv_bridge_local
  iv_platform
  iv_warnings)

add_subdirectory(proto)
