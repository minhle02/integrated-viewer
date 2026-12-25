# The mirrors on the device loop: the server's copy and start, the video to the
# decoder, the control messages, and the shell work, streams and copies of the
# plugins.
iv_add_module(iv_scrcpy_mirror
  SOURCES
    src/HubBook.cpp
    src/HubCopySteps.cpp
    src/HubRunSteps.cpp
    src/HubShellSteps.cpp
    src/HubStreamSteps.cpp
    src/HubTasks.cpp
    src/MirrorHub.cpp
    src/MirrorHubUpdate.cpp
    src/MirrorService.cpp
  DEPS iv_scrcpy_api iv_scrcpy_core iv_adb iv_io iv_ports)
# Its private headers, for the sources in its folder.
target_include_directories(iv_scrcpy_mirror PRIVATE src)
