# The scrcpy viewer for a browser: shows and controls an Android device that
# the page's host offers. The browser decodes the video.
add_executable(iv_scrcpy_web ../integrated-web/BrowserOverlayPainter.cpp
  ../integrated-web/FetchAssetSource.cpp Main.cpp ../integrated-web/WebScreen.cpp)
target_include_directories(iv_scrcpy_web PRIVATE ../integrated-web)
target_link_libraries(iv_scrcpy_web PRIVATE
  iv_apps_common
  iv_apps_scrcpy
  iv_device
  iv_imgui
  iv_platform
  iv_scrcpy_mirror
  iv_scrcpy_ui
  iv_ui_window
  iv_warnings)
# Where the server file is in the page's file system, and what Main opens.
set(IV_SCRCPY_WEB_SERVER_PATH "/assets/${IV_SCRCPY_SERVER_NAME}")
target_compile_definitions(iv_scrcpy_web PRIVATE
  IV_SCRCPY_SERVER_PATH="${IV_SCRCPY_WEB_SERVER_PATH}")
target_link_options(iv_scrcpy_web PRIVATE
  # Started before main(). This page starts no thread of its own: the loop
  # runs on the main thread. Each web page has 12, so a thread that a later
  # change adds has a Worker. A thread that is not in the pool waits for the
  # loop.
  -sPTHREAD_POOL_SIZE=12
  -sENVIRONMENT=web,worker
  # The fonts, where BundledFonts looks for them, and the server file, where
  # Main looks for it.
  "SHELL:--preload-file \"${PROJECT_SOURCE_DIR}/assets/fonts@/assets/fonts\""
  # The plugins that ship with the app. The page adds /user-plugins before main.
  "SHELL:--preload-file \"${PROJECT_SOURCE_DIR}/assets/plugins@/plugins\""
  "SHELL:--preload-file \"${IV_SCRCPY_SERVER_FILE}@${IV_SCRCPY_WEB_SERVER_PATH}\"")
file(GLOB_RECURSE IV_SCRCPY_WEB_FONTS CONFIGURE_DEPENDS
  "${PROJECT_SOURCE_DIR}/assets/fonts/*" "${PROJECT_SOURCE_DIR}/assets/plugins/*")
set_property(TARGET iv_scrcpy_web APPEND PROPERTY LINK_DEPENDS
  ${IV_SCRCPY_WEB_FONTS} ${IV_SCRCPY_SERVER_FILE})

# The page, written from its template, and the files that it loads, with a
# hash of their content in their names. The .wasm and .data are packed. They
# are installed beside the logcat viewer.
iv_web_page(iv_scrcpy_web PAGE scrcpy.html.in)
