iv_add_module(iv_ui_kit
  SOURCES
    src/Fonts.cpp
    src/TableScroll.cpp
    src/TableSelect.cpp
    src/TableWheel.cpp
    src/TextCut.cpp
    src/Theme.cpp
    src/VirtualTable.cpp
  DEPS iv_base)
# Not in the public headers, so users of the kit do not get it from here.
target_link_libraries(iv_ui_kit PRIVATE iv_imgui)
