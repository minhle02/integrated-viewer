# The program that holds one engine for a host at the other end of its pipes:
# the VSCode extension and the Python package start it.
add_library(iv_engine_arguments STATIC HostArguments.cpp)
target_include_directories(iv_engine_arguments PUBLIC .)
target_link_libraries(iv_engine_arguments PUBLIC iv_base PRIVATE iv_warnings)

add_executable(iv_logcat_host Main.cpp)
target_link_libraries(iv_logcat_host PRIVATE
  iv_engine_arguments
  iv_device
  iv_host
  iv_platform
  iv_warnings)
