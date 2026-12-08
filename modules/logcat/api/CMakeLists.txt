# What the app and an engine share: the requests, events and rows, the
# interface that carries them, and what a request is checked for in itself.
iv_add_module(iv_logcat_api
  SOURCES
    src/RequestCheck.cpp
  DEPS iv_logcat_core iv_base iv_ports)
