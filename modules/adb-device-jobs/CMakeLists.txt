# The work on devices over ADB that is not a mirror, a log or a terminal: shell
# commands, streams and copies of files, on the device loop. The plugins of a
# window reach the device through it.
iv_add_module(iv_adb_device_jobs
  SOURCES
    src/AdbDeviceJobsClient.cpp
    src/AdbDeviceJobsHub.cpp
    src/AdbDeviceJobsUpdate.cpp
    src/CommandSteps.cpp
    src/CopySteps.cpp
    src/JobBook.cpp
    src/JobPush.cpp
    src/JobStream.cpp
    src/PieceTask.cpp
    src/StreamSteps.cpp
  DEPS iv_adb iv_io iv_ports iv_mvu iv_base)
# Its private headers, for the sources in its folder.
target_include_directories(iv_adb_device_jobs PRIVATE src)
