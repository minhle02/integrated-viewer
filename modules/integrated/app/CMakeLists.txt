# The app layer of the integrated view: the shell's state, messages and update,
# on the Elm runtime. It holds the page shown, and knows nothing of the
# features that the window shows, nor of the devices. No Dear ImGui, and no
# calls to the operating system.
iv_add_module(iv_integrated_app
  SOURCES
    src/IntegratedUpdate.cpp
  DEPS iv_mvu)
