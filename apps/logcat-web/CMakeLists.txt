add_executable(iv_logcat_web LocalWiring.cpp Main.cpp Provider.cpp RemoteWiring.cpp
  WebApp.cpp WebHost.cpp WebVolumes.cpp)
target_link_libraries(iv_logcat_web PRIVATE
  iv_apps_common
  iv_bridge_local
  iv_bridge_rpc
  iv_device
  iv_logcat_capture
  iv_logcat_ui
  iv_ui_window
  iv_warnings)
target_link_options(iv_logcat_web PRIVATE
  # Started before main(): the pool's 6 workers, the session's thread, the
  # cache store's thread, the thread that follows caches another tab writes,
  # and for streams the device, ingest and file threads.
  -sPTHREAD_POOL_SIZE=12
  -sENVIRONMENT=web,worker
  # The fonts, where BundledFonts looks for them.
  "SHELL:--preload-file \"${PROJECT_SOURCE_DIR}/assets/fonts@/assets/fonts\"")
file(GLOB IV_WEB_FONTS CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/assets/fonts/*")
set_property(TARGET iv_logcat_web APPEND PROPERTY LINK_DEPENDS ${IV_WEB_FONTS})

# The page fetches the .wasm and .data packed, and unpacks them.
iv_web_pack(iv_logcat_web)

# The folder a web server is pointed at:
#   cmake --install build/web-release --component web --prefix dist/web
# The component keeps out what dependencies would install.
install(FILES
  logcat.html
  $<TARGET_FILE:iv_logcat_web>
  $<TARGET_FILE_DIR:iv_logcat_web>/iv_logcat_web.wasm.xz
  $<TARGET_FILE_DIR:iv_logcat_web>/iv_logcat_web.data.xz
  DESTINATION .
  COMPONENT web)
install(DIRECTORY ${PROJECT_SOURCE_DIR}/assets/licenses
  DESTINATION .
  COMPONENT web)
foreach(item
    "${absl_SOURCE_DIR}/LICENSE|Abseil-Apache.txt"
    "${imgui_SOURCE_DIR}/LICENSE.txt|DearImGui-MIT.txt"
    "${re2_SOURCE_DIR}/LICENSE|RE2-BSD.txt"
    "${sdl3_SOURCE_DIR}/LICENSE.txt|SDL-Zlib.txt"
    "${tomlplusplus_SOURCE_DIR}/LICENSE|tomlplusplus-MIT.txt")
  string(REPLACE "|" ";" item "${item}")
  list(GET item 0 source)
  list(GET item 1 name)
  install(FILES "${source}" DESTINATION licenses RENAME "${name}" COMPONENT web)
endforeach()
