# The mirrors on the device loop: the server's copy and start, the video to the
# decoder, the control messages, and the list of displays.
iv_add_module(iv_scrcpy_mirror
  SOURCES
    src/DecodeQueue.cpp
    src/HubBook.cpp
    src/HubListingSteps.cpp
    src/HubRunSteps.cpp
    src/MirrorHub.cpp
    src/MirrorHubUpdate.cpp
    src/MirrorService.cpp
    src/MirrorSwitch.cpp
  DEPS iv_scrcpy_api iv_scrcpy_core iv_adb iv_io iv_ports)
# Its private headers, for the sources in its folder.
target_include_directories(iv_scrcpy_mirror PRIVATE src)
