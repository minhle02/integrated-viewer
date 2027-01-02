# The plugins that ship with the apps, on desktop and on the web. A build for one
# target can take only some of those of assets/plugins, and add plugins of its
# own.
set(IV_BUNDLED_PLUGINS "all" CACHE STRING
  "Plugins of assets/plugins that ship with the apps: 'all', names with ';', or empty")
set(IV_EXTRA_PLUGINS "" CACHE STRING
  "Plugin folders from other places that also ship with each app, with ';'")
# The logcat apps have no mirror, so they ship only the plugins that need none,
# and of these only those that IV_BUNDLED_PLUGINS takes. The plugins of
# IV_EXTRA_PLUGINS always ship with them.
set(IV_LOGCAT_APP_PLUGINS "pid-finder")

# Sets IV_PLUGIN_FOLDERS, the folders to ship, and IV_PLUGIN_FILES, all the
# files in them. IV_LOGCAT_PLUGIN_FOLDERS and IV_LOGCAT_PLUGIN_FILES are those of
# the logcat apps.
function(iv_find_bundled_plugins)
  set(root "${PROJECT_SOURCE_DIR}/assets/plugins")
  set(folders "")
  if(IV_BUNDLED_PLUGINS STREQUAL "all")
    file(GLOB entries CONFIGURE_DEPENDS "${root}/*")
    foreach(entry IN LISTS entries)
      if(IS_DIRECTORY "${entry}")
        list(APPEND folders "${entry}")
      endif()
    endforeach()
  else()
    foreach(name IN LISTS IV_BUNDLED_PLUGINS)
      list(APPEND folders "${root}/${name}")
    endforeach()
  endif()
  set(extra "")
  foreach(path IN LISTS IV_EXTRA_PLUGINS)
    file(REAL_PATH "${path}" folder
      BASE_DIRECTORY "${PROJECT_SOURCE_DIR}" EXPAND_TILDE)
    list(APPEND folders "${folder}")
    list(APPEND extra "${folder}")
  endforeach()

  set(names "")
  set(files "")
  set(logcat_folders "")
  set(logcat_files "")
  foreach(folder IN LISTS folders)
    if(NOT EXISTS "${folder}/plugin.toml")
      message(FATAL_ERROR "No plugin in ${folder}: it has no plugin.toml")
    endif()
    cmake_path(GET folder FILENAME name)
    if(name IN_LIST names)
      message(FATAL_ERROR "Two bundled plugins have the folder name '${name}'")
    endif()
    list(APPEND names "${name}")
    file(GLOB_RECURSE found CONFIGURE_DEPENDS "${folder}/*")
    list(APPEND files ${found})
    if(name IN_LIST IV_LOGCAT_APP_PLUGINS OR folder IN_LIST extra)
      list(APPEND logcat_folders "${folder}")
      list(APPEND logcat_files ${found})
    endif()
  endforeach()
  message(STATUS "Bundled plugins: ${names}")
  set(IV_PLUGIN_FOLDERS "${folders}" PARENT_SCOPE)
  set(IV_PLUGIN_FILES "${files}" PARENT_SCOPE)
  set(IV_LOGCAT_PLUGIN_FOLDERS "${logcat_folders}" PARENT_SCOPE)
  set(IV_LOGCAT_PLUGIN_FILES "${logcat_files}" PARENT_SCOPE)
endfunction()
