# The logcat app for a browser: the Logcat page and the Settings page of the
# integrated app, with its rail, its menu bar and its plugins.
add_executable(iv_logcat_web
  ../web-common/BrowserWorkerHelpers.cpp ../web-common/FetchAssetSource.cpp
  LocalWiring.cpp Main.cpp Provider.cpp RemoteWiring.cpp WebApp.cpp WebHost.cpp
  WebSystemCalls.cpp WebTempSave.cpp WebVolumes.cpp)
target_include_directories(iv_logcat_web PRIVATE ../web-common)
target_link_libraries(iv_logcat_web PRIVATE
  iv_apps_common
  iv_apps_window
  iv_bridge_local
  iv_bridge_rpc
  iv_device
  iv_logcat_capture
  iv_logcat_ui
  iv_ui_window
  iv_warnings)
target_link_options(iv_logcat_web PRIVATE
  # Started before main(). The log uses 10: the engine's pool (up to 6), the
  # engine's looper, the cache store, and the 2 stores of temporary files.
  # The other 2 are spare. A thread that is not in the pool waits for the
  # loop. Each web page has 12.
  -sPTHREAD_POOL_SIZE=12
  -sENVIRONMENT=web,worker
  # The fonts, where BundledFonts looks for them.
  "SHELL:--preload-file \"${PROJECT_SOURCE_DIR}/assets/fonts@/assets/fonts\"")
file(GLOB IV_WEB_FONTS CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/assets/fonts/*")
set_property(TARGET iv_logcat_web APPEND PROPERTY LINK_DEPENDS ${IV_WEB_FONTS})
# The plugins that need no mirror. The page adds /user-plugins before main.
iv_preload_plugins(iv_logcat_web
  FOLDERS ${IV_LOGCAT_PLUGIN_FOLDERS} FILES ${IV_LOGCAT_PLUGIN_FILES})

# The page, written from its template, and the files that it loads, with a
# hash of their content in their names. The .wasm and .data are packed. The
# install puts them in the folder of this app, beside the shared files that
# apps/web-common puts there.
iv_web_page(iv_logcat_web FOLDER logcat-web PAGE index.html.in)
