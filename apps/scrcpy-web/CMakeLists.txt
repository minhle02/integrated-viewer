# The scrcpy viewer for a browser: shows and controls an Android device that
# the page's host offers. The browser decodes the video.
add_executable(iv_scrcpy_web BrowserOverlayPainter.cpp FetchAssetSource.cpp
  Main.cpp WebScreen.cpp)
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
  # Started before main(): 4 threads for the mirror, 1 to watch the devices,
  # 4 for the streams of plugins (one reader, and a sender once it sends, for
  # each), 1 for their copies to the device, and room to spare. A thread that
  # is not in the pool waits for the loop.
  -sPTHREAD_POOL_SIZE=13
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

# The page fetches the .wasm and .data packed, and unpacks them.
iv_web_pack(iv_scrcpy_web)

# Beside the logcat viewer, in the same folder of the same component.
install(FILES
  scrcpy.html
  $<TARGET_FILE:iv_scrcpy_web>
  $<TARGET_FILE_DIR:iv_scrcpy_web>/iv_scrcpy_web.wasm.xz
  $<TARGET_FILE_DIR:iv_scrcpy_web>/iv_scrcpy_web.data.xz
  DESTINATION .
  COMPONENT web)
