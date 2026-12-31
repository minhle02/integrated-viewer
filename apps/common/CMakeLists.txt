# What the apps with a window share: also how the menu bar gives its device
# to the features through their links, and stops them, and how a fork window
# starts.
add_library(iv_apps_common STATIC
  BundledFonts.cpp CaptureDeletion.cpp CaptureListing.cpp CaptureVolume.cpp
  MenuBarEffects.cpp ForkStart.cpp HandOver.cpp LogcatLink.cpp
  PruneTask.cpp SetSeed.cpp SettingsFolder.cpp ThemeSettings.cpp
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
# Usage: iv_copy_plugins(<target> FOLDERS <folder>... FILES <all their files>...)
function(iv_copy_plugins target)
  cmake_parse_arguments(PARSE_ARGV 1 arg "" "" "FOLDERS;FILES")
  set(destination "$<TARGET_FILE_DIR:${target}>/plugins")
  set(copies "")
  foreach(folder IN LISTS arg_FOLDERS)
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
    DEPENDS ${arg_FILES}
    VERBATIM)
  add_custom_target(${target}_plugins DEPENDS "${stamp}")
  add_dependencies(${target} ${target}_plugins)
endfunction()

# The same for a web page: the plugins are in /plugins of its file system.
function(iv_preload_plugins target)
  cmake_parse_arguments(PARSE_ARGV 1 arg "" "" "FOLDERS;FILES")
  foreach(folder IN LISTS arg_FOLDERS)
    cmake_path(GET folder FILENAME name)
    target_link_options(${target} PRIVATE
      "SHELL:--preload-file \"${folder}@/plugins/${name}\"")
  endforeach()
  set_property(TARGET ${target} APPEND PROPERTY LINK_DEPENDS ${arg_FILES})
endfunction()
