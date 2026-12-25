iv_add_module(iv_device
  SOURCES
    src/AdbDeviceService.cpp
    src/DeviceWatchUpdate.cpp
  DEPS iv_adb iv_io iv_ports)
