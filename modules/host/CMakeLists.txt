# An engine served to viewers at the other end of a connection: the files a
# host serves by name, an engine behind the bytes of the wire, and the frames
# that carry them over a pipe. For a server, so not in the browser's build.
iv_add_module(iv_host
  SOURCES
    src/FrameLink.cpp
    src/FrameLogHandler.cpp
    src/FrameReader.cpp
    src/FrameWriter.cpp
    src/HostEngine.cpp
    src/HostProgram.cpp
    src/LogWire.cpp
    src/ProgressPacer.cpp
    src/ReadLoop.cpp
    src/RootedCacheStore.cpp
    src/VirtualFileSystem.cpp
    src/VolumeCacheStore.cpp
    src/VirtualFileWire.cpp
  DEPS iv_bridge_local iv_io iv_logcat_capture iv_logcat_wire iv_platform)

# The code of the two schemas of the pipe: private to the sources that use it.
set(IV_HOST_GENERATED ${CMAKE_CURRENT_BINARY_DIR}/generated)
foreach(schema IN ITEMS virtual_files log)
  set(path ${CMAKE_CURRENT_SOURCE_DIR}/schema/${schema}.fbs)
  add_custom_command(
    OUTPUT ${IV_HOST_GENERATED}/${schema}_generated.h
    COMMAND ${IV_FLATC} --cpp --scoped-enums -o ${IV_HOST_GENERATED} ${path}
    DEPENDS ${path} ${IV_FLATC_TARGET}
    COMMENT "Making the code of the ${schema} schema"
    VERBATIM)
  target_sources(iv_host PRIVATE ${IV_HOST_GENERATED}/${schema}_generated.h)
endforeach()
# Not ours to warn about.
target_include_directories(iv_host SYSTEM PRIVATE ${IV_HOST_GENERATED})
target_link_libraries(iv_host PRIVATE iv_flatbuffers)
