# What the apps with a window share.
add_library(iv_apps_common STATIC
  BundledFonts.cpp CaptureDeletion.cpp CaptureListing.cpp CaptureVolume.cpp
  PruneTask.cpp SettingsFolder.cpp WindowTask.cpp)
target_include_directories(iv_apps_common PUBLIC .)
target_link_libraries(iv_apps_common
  PUBLIC iv_kvstorage iv_logcat_app iv_ui_kit iv_platform iv_ports
  PRIVATE SDL3::SDL3 iv_warnings)

# The fonts are read from beside the program.
function(iv_copy_assets target)
  add_custom_command(TARGET ${target} POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
      ${PROJECT_SOURCE_DIR}/assets $<TARGET_FILE_DIR:${target}>/assets
    VERBATIM)
endfunction()
