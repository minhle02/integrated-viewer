# The view of the export and import windows, and the banner for a restart. Dear
# ImGui, drawn from the UI kit. It reads the state of config/app and sends its
# messages.
iv_add_module(iv_config_ui
  SOURCES
    src/ConfigView.cpp
  DEPS iv_config_app iv_ui_kit)
# For laying out only: what is drawn comes from the kit.
target_link_libraries(iv_config_ui PRIVATE iv_imgui)
