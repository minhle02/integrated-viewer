iv_add_module(iv_ui_kit
  SOURCES
    src/Button.cpp
    src/Checkbox.cpp
    src/Dialog.cpp
    src/Draw.cpp
    src/EmptyState.cpp
    src/Fonts.cpp
    src/ListRow.cpp
    src/Progress.cpp
    src/SegmentedControl.cpp
    src/SidePanel.cpp
    src/Splitter.cpp
    src/StatusBar.cpp
    src/SwatchPicker.cpp
    src/TextField.cpp
    src/ToggleButton.cpp
    src/Toolbar.cpp
    src/Tooltip.cpp
    src/TableScroll.cpp
    src/TableSelect.cpp
    src/TableWheel.cpp
    src/TextCut.cpp
    src/Theme.cpp
    src/VirtualTable.cpp
  DEPS iv_base)
# Not in the public headers, so users of the kit do not get it from here.
target_link_libraries(iv_ui_kit PRIVATE iv_imgui)
