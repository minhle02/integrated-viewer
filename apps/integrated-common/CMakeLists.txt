# What the two integrated apps share: how the device bar gives its device to
# the three features, and stops them, and how a fork window starts. These are
# the only parts that know the device bar and all three features.
add_library(iv_apps_integrated STATIC
  AutoStart.cpp ForkStart.cpp HandOver.cpp IntegratedEffects.cpp LogcatLink.cpp ScrcpyLink.cpp
  TerminalLink.cpp)
target_include_directories(iv_apps_integrated PUBLIC .)
target_link_libraries(iv_apps_integrated
  PUBLIC iv_apps_common iv_integrated_app iv_logcat_app iv_mvu iv_ports iv_scrcpy_app
         iv_terminal_app
  PRIVATE iv_warnings)
