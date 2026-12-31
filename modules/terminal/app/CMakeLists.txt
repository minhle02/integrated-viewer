# The app layer of the terminal: its state, messages and updates, on the Elm
# runtime. No Dear ImGui, and no calls to the operating system.
iv_add_module(iv_terminal_app
  SOURCES
    src/QuickRecords.cpp
    src/QuickSettings.cpp
    src/TerminalEffects.cpp
    src/TerminalSource.cpp
    src/TerminalUpdate.cpp
  DEPS iv_terminal_api iv_terminal_core iv_mvu iv_ports iv_kvstorage
       iv_table_model)
