# The protocol of the scrcpy server: bytes in, data out. No I/O, no threads.
iv_add_module(iv_scrcpy_core
  SOURCES
    src/ConfigJoiner.cpp
    src/ControlCodec.cpp
    src/DisplayList.cpp
    src/FingerLine.cpp
    src/Letterbox.cpp
    src/PacketReader.cpp
    src/ServerArgs.cpp
    src/ServerLog.cpp
    src/SpsReader.cpp
    src/StreamIntro.cpp
  DEPS iv_base)
