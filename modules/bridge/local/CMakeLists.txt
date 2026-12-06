# The bridge that runs the engine in the app's own process. The one module that
# sees both the api and the engine.
iv_add_module(iv_bridge_local
  SOURCES src/LocalBridge.cpp
  DEPS iv_logcat_api iv_logcat_engine)
