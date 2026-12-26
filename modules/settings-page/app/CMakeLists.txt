# The app layer of the settings page: its state, messages and update, on the
# Elm runtime. It checks the text of a field against the spec of its option,
# and asks the app, in its commands, to keep a value, to reset one, to turn a
# plugin on or off, and to load the plugins again. It knows the options only
# as specs, and the plugins only by name. No Dear ImGui.
iv_add_module(iv_settings_page_app
  SOURCES
    src/SettingsPageUpdate.cpp
  DEPS iv_mvu iv_options)
