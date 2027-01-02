# The mirror that a backend shares, on desktop: through the helper of a mirror
# source, in the messages of tunnel.fbs.
iv_add_module(iv_scrcpy_shared
  SOURCES
    src/HelperMessages.cpp
    src/SharedMirror.cpp
    src/SharedMirrorUpdate.cpp
  DEPS iv_scrcpy_api iv_scrcpy_core iv_scrcpy_mirror iv_io iv_ports)
target_link_libraries(iv_scrcpy_shared PRIVATE iv_tunnel_schema)
