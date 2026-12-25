add_executable(iv_cli
  Arguments.cpp DeviceCommands.cpp LogPrinter.cpp LogPrintUpdate.cpp Main.cpp
  Provider.cpp Report.cpp)
target_link_libraries(iv_cli PRIVATE
  iv_bridge_local
  iv_device
  iv_platform
  iv_warnings)
