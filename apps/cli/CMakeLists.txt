add_executable(iv_cli Main.cpp Provider.cpp)
target_link_libraries(iv_cli PRIVATE
  iv_logcat_engine
  iv_platform
  iv_warnings)
