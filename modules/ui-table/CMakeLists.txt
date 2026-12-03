# A table's scroll position and selection, and the arithmetic of both. No Dear
# ImGui, so that an app layer can hold them as well as the UI kit can draw them.
iv_add_module(iv_ui_table
  SOURCES
    src/TableScroll.cpp
    src/TableSelect.cpp)
