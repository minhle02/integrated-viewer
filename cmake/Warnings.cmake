# Warnings apply to project targets only, never to third-party code.
add_library(iv_warnings INTERFACE)

if(WIN32)
  # Without this, the MSVC CRT headers mark plain standard functions such as
  # fopen and getenv deprecated in favor of its own non-standard _s/_dupenv_s
  # replacements, which -Werror then turns into a build failure.
  target_compile_definitions(iv_warnings INTERFACE _CRT_SECURE_NO_WARNINGS)
endif()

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
