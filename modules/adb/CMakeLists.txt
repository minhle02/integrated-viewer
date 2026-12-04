iv_add_module(iv_adb
  SOURCES
    src/DeviceListDecoder.cpp
    src/Handshake.cpp
    src/HexLength.cpp
    src/ServiceName.cpp
  DEPS iv_base)
