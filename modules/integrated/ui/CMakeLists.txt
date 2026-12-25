# The views of the integrated app: the rail, the shell around the menu bar
# and the pages, the layout of the Integrated page, the pictures of the layouts
# and the alignment of the mirrors in the View panel, and the dialog of a
# change of layout. Dear ImGui, drawn
# from the UI kit. They read the shell's state and send it messages. The menu
# bar, the widgets and the pages come in as functions to call, so nothing here
# knows a feature or a device.
iv_add_module(iv_integrated_ui
  SOURCES
    src/AlignPicker.cpp
    src/ChangeLayoutDialog.cpp
    src/IntegratedView.cpp
    src/LayoutPicker.cpp
    src/Rail.cpp
    src/ShellView.cpp
  DEPS iv_integrated_app iv_ui_kit)
# For laying out, and for the pictures of the layouts.
target_link_libraries(iv_integrated_ui PRIVATE iv_imgui)
