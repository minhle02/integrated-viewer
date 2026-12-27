# The helpers of the plugins as processes of this machine, on the loop: the
# port ProcessHelpers, and the view of a JobStream as a stream of the plugins.
iv_add_module(iv_plugin_helper
  SOURCES
    src/HelperHub.cpp
    src/HelperProcessesUpdate.cpp
    src/JobDeviceStream.cpp
  DEPS iv_adb_device_jobs iv_plugin_core iv_io iv_ports iv_mvu iv_base)
