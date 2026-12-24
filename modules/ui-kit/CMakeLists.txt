iv_add_module(iv_ui_kit
  SOURCES
    src/Button.cpp
    src/Checkbox.cpp
    src/ColorPicker.cpp
    src/ColorPreview.cpp
    src/ContextMenu.cpp
    src/Dialog.cpp
    src/Draw.cpp
    src/Dropdown.cpp
    src/EmptyState.cpp
    src/Fonts.cpp
    src/FullWindow.cpp
    src/ListRow.cpp
    src/MenuButton.cpp
    src/Progress.cpp
    src/RailItem.cpp
    src/SegmentedControl.cpp
    src/SelectableText.cpp
    src/SidePanel.cpp
    src/Splitter.cpp
    src/StatusBar.cpp
    src/Suggestions.cpp
    src/TabBar.cpp
    src/TextField.cpp
    src/ToggleButton.cpp
    src/Toolbar.cpp
    src/Tooltip.cpp
    src/TreeRow.cpp
    src/TableWheel.cpp
    src/Text.cpp
    src/TextCut.cpp
    src/Theme.cpp
    src/ThemeDropdown.cpp
    src/VirtualTable.cpp
  DEPS iv_base iv_table_model)
# Not in the public headers, so users of the kit do not get it from here.
target_link_libraries(iv_ui_kit PRIVATE iv_imgui)
