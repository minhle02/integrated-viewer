# The settings of the viewer: sections of keys and values, kept in memory and
# written as TOML text through a KvBackend. Only src/TomlCodec.cpp sees toml++.
iv_add_module(iv_kvstorage
  SOURCES
    src/Names.cpp
    src/Section.cpp
    src/Store.cpp
    src/TomlCodec.cpp
    src/Value.cpp
  DEPS iv_base iv_ports)
target_link_libraries(iv_kvstorage PRIVATE iv_tomlplusplus)
