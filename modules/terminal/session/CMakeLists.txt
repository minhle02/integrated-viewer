# Runs a shell: a state machine on the device loop that opens it, puts what it
# writes in the feed, and sends it the keys and the size.
iv_add_module(iv_terminal_session
  SOURCES
    src/ShellService.cpp
    src/ShellUpdate.cpp
  DEPS iv_adb iv_io iv_terminal_api iv_terminal_core iv_ports)
