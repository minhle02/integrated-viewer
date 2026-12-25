iv_add_module(iv_device
  SOURCES
    src/AdbConnect.cpp
    src/AdbDeviceLink.cpp
    src/AdbDeviceService.cpp
    src/DeviceWatchUpdate.cpp
    src/ProcessStream.cpp
    src/ServerStartTask.cpp
    src/Shake.cpp
    src/ShellStream.cpp
    src/StreamChannel.cpp
  DEPS iv_adb iv_io iv_ports)
# Its private headers, for the sources in its folder.
target_include_directories(iv_device PRIVATE src)
