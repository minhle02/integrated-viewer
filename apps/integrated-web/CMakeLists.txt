# The integrated view for a browser: the scrcpy mirror, the shell and the log of
# one Android device that the page's host offers, in one page with one device
# bar. The log runs in an engine of the page: there is no remote engine. The
# browser decodes the video. The Logcat page opens the picked files and saves
# the captures as downloads as the logcat page does, so their sources are
# shared.
add_executable(iv_integrated_web
  ../logcat-web/WebHost.cpp ../logcat-web/WebVolumes.cpp
  ../web-common/BrowserWorkerHelpers.cpp ../web-common/FetchAssetSource.cpp
  BrowserOverlayPainter.cpp WebScreen.cpp Main.cpp)
target_include_directories(iv_integrated_web PRIVATE ../logcat-web ../web-common)
target_link_libraries(iv_integrated_web PRIVATE
  iv_apps_common
  iv_apps_integrated
  iv_bridge_local
  iv_device
  iv_menu_bar_ui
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
  # Started before main(). The mirrors, the shell and the devices use none:
  # they run on the loop, on the main thread. The log uses 10: the engine's pool (up to 6), the
  # engine's looper, the cache store, and the 2 stores of temporary files.
  # The other 2 are spare. A thread that is not in the pool waits for the
  # loop. Each web page has 12.
  -sPTHREAD_POOL_SIZE=12
  -sENVIRONMENT=web,worker
  # The fonts, where BundledFonts looks for them, and the server file, where
  # Main looks for it.
  "SHELL:--preload-file \"${PROJECT_SOURCE_DIR}/assets/fonts@/assets/fonts\""
  "SHELL:--preload-file \"${IV_SCRCPY_SERVER_FILE}@${IV_INTEGRATED_WEB_SERVER_PATH}\"")
# The plugins that ship with the app. The page adds /user-plugins before main.
foreach(folder IN LISTS IV_PLUGIN_FOLDERS)
  cmake_path(GET folder FILENAME name)
  target_link_options(iv_integrated_web PRIVATE
    "SHELL:--preload-file \"${folder}@/plugins/${name}\"")
endforeach()
file(GLOB_RECURSE IV_INTEGRATED_WEB_FONTS CONFIGURE_DEPENDS
  "${PROJECT_SOURCE_DIR}/assets/fonts/*")
set_property(TARGET iv_integrated_web APPEND PROPERTY LINK_DEPENDS
  ${IV_INTEGRATED_WEB_FONTS} ${IV_PLUGIN_FILES} ${IV_SCRCPY_SERVER_FILE})

# The page, written from its template, and the files that it loads, with a
# hash of their content in their names. The .wasm and .data are packed.
iv_web_page(iv_integrated_web PAGE integrated.html.in)

# Beside the logcat viewer, in the same folder of the same component: the
# license of libvterm.
install(FILES "${libvterm_SOURCE_DIR}/LICENSE"
  DESTINATION licenses RENAME libvterm-MIT.txt COMPONENT web)
