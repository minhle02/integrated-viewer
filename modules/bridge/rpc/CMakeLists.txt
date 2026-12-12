# The bridge to an engine at the other end of a connection, which a host runs.
# It sees the api and the wire, never the engine.
iv_add_module(iv_bridge_rpc
  SOURCES src/RemoteStreamer.cpp src/RpcBridge.cpp
  DEPS iv_logcat_api iv_logcat_wire iv_ports)
