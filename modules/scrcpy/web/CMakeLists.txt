# The mirror that a backend shares, on the web: through the page's
# window.ivMirrorHost. Only in a browser build.
iv_add_module(iv_scrcpy_web
  SOURCES src/BrowserSharedMirror.cpp
  DEPS iv_scrcpy_api iv_scrcpy_core iv_platform)
iv_add_js_library(iv_scrcpy_web src/BrowserSharedMirror.js)
