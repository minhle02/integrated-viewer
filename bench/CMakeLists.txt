add_executable(iv_bench LoadBench.cpp RowChecker.cpp)
target_link_libraries(iv_bench PRIVATE
  iv_logcat_engine
  iv_platform
  iv_warnings)
