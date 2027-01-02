# One engine for the app, in front of the local one and those of hosts. It sees
# the api only: what an engine is made of is the app's to choose.
iv_add_module(iv_bridge_switch
  SOURCES src/EngineSwitch.cpp
  DEPS iv_logcat_api iv_ports)
