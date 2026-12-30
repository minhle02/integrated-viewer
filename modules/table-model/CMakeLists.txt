# What a table is, without drawing it: its scroll position and selection, the
# arithmetic of both, and how a row is colored. No Dear ImGui, so that an app
# layer can hold these as well as a UI can draw them.
iv_add_module(iv_table_model
  SOURCES
    src/LineBreak.cpp
    src/TableScroll.cpp
    src/TableSelect.cpp
    src/TextPieces.cpp
    src/UserColor.cpp
    src/UserPalette.cpp)
