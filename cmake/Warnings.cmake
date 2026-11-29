# Warnings apply to project targets only, never to third-party code.
add_library(iv_warnings INTERFACE)

if(MSVC)
  target_compile_options(iv_warnings INTERFACE /W4 /permissive- /utf-8
    $<$<BOOL:${IV_WARNINGS_AS_ERRORS}>:/WX>)
else()
  target_compile_options(iv_warnings INTERFACE
    -Wall -Wextra -Wpedantic
    -Wconversion -Wsign-conversion -Wshadow
    -Wnon-virtual-dtor -Wold-style-cast
    $<$<BOOL:${IV_WARNINGS_AS_ERRORS}>:-Werror>)
endif()
