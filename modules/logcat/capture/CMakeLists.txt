# Writes the logs of devices into files, beside the engine: neither depends on
# the other.
iv_add_module(iv_logcat_capture
  SOURCES
    src/CaptureService.cpp
    src/IngestThread.cpp
    src/JoinFinder.cpp
  DEPS iv_logcat_api iv_logcat_core iv_ports)
