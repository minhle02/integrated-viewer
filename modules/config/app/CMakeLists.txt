# The app layer of the configuration: the catalog of the parts that a file can
# hold, the export and import windows as state, messages and update on the Elm
# runtime, the settings that wait for the next start, and the apply of a
# plugin. It knows no filter, command or theme: the apps give it the parts. No
# Dear ImGui.
iv_add_module(iv_config_app
  SOURCES
    src/ApplyPlan.cpp
    src/CatalogLookup.cpp
    src/ConfigEffects.cpp
    src/ConfigUpdate.cpp
    src/ExportWriter.cpp
    src/ImportReader.cpp
    src/ImportVerdicts.cpp
    src/PendingImport.cpp
  DEPS iv_base iv_kvstorage iv_mvu)
