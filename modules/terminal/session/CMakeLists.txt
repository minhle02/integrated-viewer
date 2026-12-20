# Runs a shell: opens it, reads what it writes into the feed, and sends it the
# keys and the size, on threads of its own.
iv_add_module(iv_terminal_session
  SOURCES
    src/ShellService.cpp
    src/ShellSession.cpp
  DEPS iv_terminal_api iv_terminal_core iv_ports)
