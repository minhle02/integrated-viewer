# Writes the logs of devices into files, beside the engine: neither depends on
# the other.
iv_add_module(iv_logcat_capture
  SOURCES
    src/CaptureService.cpp
    src/IngestTasks.cpp
    src/IngestUpdate.cpp
    src/JoinCopy.cpp
    src/JoinFinder.cpp
  DEPS iv_adb iv_io iv_logcat_api iv_logcat_core iv_ports)
