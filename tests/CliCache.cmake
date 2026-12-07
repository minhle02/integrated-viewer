# Reads a copy of a log twice with the command-line tool: the first time its
# cache is built, the second time it is read from the cache. The rows printed
# must be the same, and the cache must be beside the copy.
#
# -DTOOL=<path> -DSAMPLE=<log in logcat's own layout> -DFOLDER=<scratch folder>
file(REMOVE_RECURSE "${FOLDER}")
file(MAKE_DIRECTORY "${FOLDER}")
file(COPY "${SAMPLE}" DESTINATION "${FOLDER}")
get_filename_component(name "${SAMPLE}" NAME)
set(log "${FOLDER}/${name}")

function(read_log expected out_rows)
  execute_process(COMMAND "${TOOL}" --rows 0 100 "${log}"
    RESULT_VARIABLE code OUTPUT_VARIABLE output ERROR_VARIABLE error)
  if(NOT code STREQUAL 0)
    message(FATAL_ERROR "exit code ${code}\n${error}")
  endif()
  if(NOT output MATCHES "cache: ${expected}\n")
    message(FATAL_ERROR "expected 'cache: ${expected}'\n${output}")
  endif()
  string(REGEX REPLACE "cache: [a-z]+\n" "" rows "${output}")
  set(${out_rows} "${rows}" PARENT_SCOPE)
endfunction()

read_log(built first)
if(NOT IS_DIRECTORY "${FOLDER}/.iv_cache/${name}")
  message(FATAL_ERROR "no cache beside the log")
endif()
read_log(sealed second)
if(NOT first STREQUAL second)
  message(FATAL_ERROR "the rows differ.\nbuilt:\n${first}\nread:\n${second}")
endif()
