# An engine served to viewers at the other end of a connection: the files a
# host serves by name, and an engine behind the bytes of the wire. For a server,
# so not in the browser's build.
iv_add_module(iv_host
  SOURCES
    src/HostEngine.cpp
    src/RootedCacheStore.cpp
    src/VirtualFileSystem.cpp
  DEPS iv_bridge_local iv_logcat_wire iv_platform)
