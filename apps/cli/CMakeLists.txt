add_executable(iv_cli Arguments.cpp Main.cpp Provider.cpp Report.cpp)
target_link_libraries(iv_cli PRIVATE
  iv_logcat_engine
  iv_platform
  iv_warnings)
