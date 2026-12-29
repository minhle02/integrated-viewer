add_executable(iv_bench FilterSets.cpp LoadBench.cpp RowChecker.cpp)
target_link_libraries(iv_bench PRIVATE
  iv_bridge_local
  iv_platform
  iv_warnings)

if(TARGET iv_ui_kit)
  add_executable(iv_table_bench TableBench.cpp)
  target_link_libraries(iv_table_bench PRIVATE iv_ui_kit iv_imgui iv_warnings)
endif()

add_subdirectory(proto)
