# The options that the user sees on the settings page: their specs, the check of
# a value, the parts of the page and the search. Pure: no UI, no Lua, no
# kvstorage.
iv_add_module(iv_options
  SOURCES
    src/OptionCatalog.cpp
    src/OptionRules.cpp
    src/OptionSearch.cpp)
