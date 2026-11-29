# iv_add_module(<name> [SOURCES ...] [DEPS ...])
#
# A module with sources is a static library; without sources it is header-only.
# Its public headers live in include/. Other modules can include them only if
# they link the module, which is what keeps the layers apart.
#
# DEPS are PUBLIC: they appear in the module's public headers.
function(iv_add_module name)
  cmake_parse_arguments(ARG "" "" "SOURCES;DEPS" ${ARGN})

  if(ARG_SOURCES)
    add_library(${name} STATIC ${ARG_SOURCES})
    target_include_directories(${name} PUBLIC include)
    target_link_libraries(${name} PUBLIC ${ARG_DEPS} PRIVATE iv_warnings)
  else()
    add_library(${name} INTERFACE)
    target_include_directories(${name} INTERFACE include)
    target_link_libraries(${name} INTERFACE ${ARG_DEPS})
  endif()
endfunction()
