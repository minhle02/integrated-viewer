# iv_windows_gui_app(<target>)
#
# Without this, a GUI app still built with a console subsystem flashes a
# console window open behind its real window when launched on Windows.
# Switching the subsystem is not enough by itself: it also switches the
# linker's default startup function to one that expects WinMain, and these
# apps define a plain main() instead, so that default has to be overridden
# back. Does nothing outside Windows.
function(iv_windows_gui_app target)
  if(NOT WIN32)
    return()
  endif()
  set_target_properties(${target} PROPERTIES WIN32_EXECUTABLE TRUE)
  if(CMAKE_CXX_COMPILER_FRONTEND_VARIANT STREQUAL "GNU")
    # Clang's own driver, cross-compiling with cmake/ClangXwin.cmake: raw
    # linker flags need -Wl, since the driver's command line is GNU-style,
    # not MSVC-like.
    target_link_options(${target} PRIVATE -Wl,/entry:mainCRTStartup)
  else()
    target_link_options(${target} PRIVATE /ENTRY:mainCRTStartup)
  endif()
endfunction()
