iv_add_module(iv_adb
  SOURCES
    src/DeviceListDecoder.cpp
    src/FeatureList.cpp
    src/Handshake.cpp
    src/HexLength.cpp
    src/ServiceName.cpp
    src/ShellPacket.cpp
    src/StreamUpdate.cpp
    src/SyncPush.cpp
  DEPS iv_base)
