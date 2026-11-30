iv_add_module(iv_logcat_engine
  SOURCES
    src/BlockProcessor.cpp
    src/BlockReader.cpp
    src/Engine.cpp
    src/InputManager.cpp
    src/Looper.cpp
    src/LooperThread.cpp
    src/RowMap.cpp
  DEPS iv_logcat_core iv_ports)
