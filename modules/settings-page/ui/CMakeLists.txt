# The view of the settings page: the search, the tree of the parts, the
# options with their controls, and the list of the plugins with their logs.
# Dear ImGui, drawn from the UI kit. It reads the page's state, the parts of
# the options and the rows of the plugins, and sends the page messages.
iv_add_module(iv_settings_page_ui
  SOURCES
    src/SettingsPageView.cpp
  DEPS iv_settings_page_app iv_plugin_core iv_ui_kit)
# For laying out only: what is drawn comes from the kit.
target_link_libraries(iv_settings_page_ui PRIVATE iv_imgui)
