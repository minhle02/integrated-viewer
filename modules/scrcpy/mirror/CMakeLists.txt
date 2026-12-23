# Runs a mirror: copies the server to the device, starts it, reads its video and
# sends it the control messages, on threads of its own.
iv_add_module(iv_scrcpy_mirror
  SOURCES
    src/DisplayRun.cpp
    src/MirrorRun.cpp
    src/MirrorService.cpp
    src/PushRun.cpp
    src/ServerLog.cpp
    src/ShellRun.cpp
    src/StreamRun.cpp
  DEPS iv_scrcpy_api iv_scrcpy_core iv_ports)
# Its private headers, for the sources in its folder.
target_include_directories(iv_scrcpy_mirror PRIVATE src)
