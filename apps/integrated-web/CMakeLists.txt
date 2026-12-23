# The integrated view for a browser: the scrcpy mirror, the shell and the log of
# one Android device that the page's host offers, in one page with one device
# bar. The log runs in an engine of the page: there is no remote engine. The
# browser decodes the video. The picture is placed as the scrcpy page places it,
# and the Logcat page opens the picked files and saves the captures as
# downloads as the logcat page does, so their sources are shared.
add_executable(iv_integrated_web
  ../logcat-web/WebHost.cpp ../logcat-web/WebVolumes.cpp
  ../scrcpy-web/BrowserOverlayPainter.cpp ../scrcpy-web/FetchAssetSource.cpp
  ../scrcpy-web/WebScreen.cpp Main.cpp)
target_include_directories(iv_integrated_web PRIVATE ../logcat-web
  ../scrcpy-web)
target_link_libraries(iv_integrated_web PRIVATE
  iv_apps_common
  iv_apps_integrated
  iv_apps_scrcpy
  iv_bridge_local
  iv_device
  iv_imgui
  iv_integrated_ui
  iv_logcat_capture
  iv_logcat_ui
  iv_platform
  iv_scrcpy_mirror
  iv_scrcpy_ui
  iv_terminal_session
  iv_terminal_ui
  iv_ui_window
  iv_warnings)
# Where the server file is in the page's file system, and what Main opens.
set(IV_INTEGRATED_WEB_SERVER_PATH "/assets/${IV_SCRCPY_SERVER_NAME}")
target_compile_definitions(iv_integrated_web PRIVATE
  IV_SCRCPY_SERVER_PATH="${IV_INTEGRATED_WEB_SERVER_PATH}")
target_link_options(iv_integrated_web PRIVATE
  # Started before main(). The mirror has 4 threads, the shell 2, the daemon
  # restart 1, and the devices 1, which all three share. The log has the pool's
  # 6 workers, the session's thread, the cache store's thread, the thread that
  # follows caches another tab writes, and for a stream the ingest and file
  # threads. That is 20. The plugins take 5 more: for each of 2 streams, one
  # reader and a sender once it sends, and 1 for their copies to the device.
  # The rest is room to spare: the three pages with their own pools take 30. A
  # thread that is not in the pool waits for the loop.
  -sPTHREAD_POOL_SIZE=27
  -sENVIRONMENT=web,worker
  # The fonts, where BundledFonts looks for them, and the server file, where
  # Main looks for it.
  "SHELL:--preload-file \"${PROJECT_SOURCE_DIR}/assets/fonts@/assets/fonts\""
  # The plugins that ship with the app. The page adds /user-plugins before main.
  "SHELL:--preload-file \"${PROJECT_SOURCE_DIR}/assets/plugins@/plugins\""
  "SHELL:--preload-file \"${IV_SCRCPY_SERVER_FILE}@${IV_INTEGRATED_WEB_SERVER_PATH}\"")
file(GLOB_RECURSE IV_INTEGRATED_WEB_ASSETS CONFIGURE_DEPENDS
  "${PROJECT_SOURCE_DIR}/assets/fonts/*" "${PROJECT_SOURCE_DIR}/assets/plugins/*")
set_property(TARGET iv_integrated_web APPEND PROPERTY LINK_DEPENDS
  ${IV_INTEGRATED_WEB_ASSETS} ${IV_SCRCPY_SERVER_FILE})

# The page fetches the .wasm and .data packed, and unpacks them.
iv_web_pack(iv_integrated_web)

# Beside the logcat viewer, in the same folder of the same component.
install(FILES
  integrated.html
  NavButtons.js
  $<TARGET_FILE:iv_integrated_web>
  $<TARGET_FILE_DIR:iv_integrated_web>/iv_integrated_web.wasm.xz
  $<TARGET_FILE_DIR:iv_integrated_web>/iv_integrated_web.data.xz
  DESTINATION .
  COMPONENT web)
install(FILES "${libvterm_SOURCE_DIR}/LICENSE"
  DESTINATION licenses RENAME libvterm-MIT.txt COMPONENT web)
