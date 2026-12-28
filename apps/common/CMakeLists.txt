# What the apps with a window share: also how the menu bar gives its device
# to the features through their links, and stops them, and how a fork window
# starts.
add_library(iv_apps_common STATIC
  BundledFonts.cpp CaptureDeletion.cpp CaptureListing.cpp CaptureVolume.cpp
  MenuBarEffects.cpp ForkStart.cpp HandOver.cpp LogcatLink.cpp
  PruneTask.cpp SettingsFolder.cpp ThemeSettings.cpp
  WindowTask.cpp WindowTitle.cpp)
target_include_directories(iv_apps_common PUBLIC .)
target_link_libraries(iv_apps_common
  PUBLIC iv_menu_bar_app iv_menu_bar_ui iv_kvstorage iv_logcat_app
         iv_logcat_ui iv_mvu iv_ui_kit iv_platform iv_ports
  PRIVATE SDL3::SDL3 iv_warnings)

# The fonts are read from beside the program.
function(iv_copy_assets target)
  add_custom_command(TARGET ${target} POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
      ${PROJECT_SOURCE_DIR}/assets $<TARGET_FILE_DIR:${target}>/assets
    VERBATIM)
endfunction()

# The plugins that ship with the app, in the first folder that it looks in
# (plugins beside the program). The folder is made again when one of their files
# or the list of plugins changes, also when the program is not built again.
function(iv_copy_plugins target)
  set(destination "$<TARGET_FILE_DIR:${target}>/plugins")
  set(copies "")
  foreach(folder IN LISTS IV_PLUGIN_FOLDERS)
    cmake_path(GET folder FILENAME name)
    list(APPEND copies COMMAND ${CMAKE_COMMAND} -E copy_directory
      "${folder}" "${destination}/${name}")
  endforeach()
  set(stamp "${CMAKE_CURRENT_BINARY_DIR}/${target}-plugins.stamp")
  add_custom_command(OUTPUT "${stamp}"
    COMMAND ${CMAKE_COMMAND} -E rm -rf "${destination}"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${destination}"
    ${copies}
    COMMAND ${CMAKE_COMMAND} -E touch "${stamp}"
    DEPENDS ${IV_PLUGIN_FILES}
    VERBATIM)
  add_custom_target(${target}_plugins DEPENDS "${stamp}")
  add_dependencies(${target} ${target}_plugins)
endfunction()
