# What the app and the mirror service share: the requests, the events, the
# interface between them, and the buffer of a stream that both reach.
iv_add_module(iv_scrcpy_api
  SOURCES src/MirrorPush.cpp src/MirrorStream.cpp
  DEPS iv_scrcpy_core iv_base)
