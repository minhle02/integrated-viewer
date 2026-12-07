# Searches the logs of a folder with the command-line tool, and compares every
# hit, in order, with the lines that CMake itself finds in the files. The lines
# must hold no ';', which CMake would take for the end of a list item.
#
# -DTOOL=<path> -DFOLDER=<path> -DPATTERN=<regex both understand>
file(GLOB logs "${FOLDER}/*.log")
list(SORT logs)

set(expected "")
foreach(log IN LISTS logs)
  file(STRINGS "${log}" lines REGEX "${PATTERN}")
  foreach(line IN LISTS lines)
    string(APPEND expected "${line}\n")
  endforeach()
endforeach()
if(expected STREQUAL "")
  message(FATAL_ERROR "the pattern finds nothing, so nothing is compared")
endif()

execute_process(COMMAND "${TOOL}" --no-cache --search "${PATTERN}" --rows 0 10000 ${logs}
  RESULT_VARIABLE code OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT code STREQUAL 0)
  message(FATAL_ERROR "exit code ${code}\n${error}")
endif()

# The hits follow their count, each as "path:line: text".
string(REGEX MATCH "hits: [0-9]+\n" counted "${output}")
string(FIND "${output}" "${counted}" at)
string(LENGTH "${counted}" length)
math(EXPR start "${at} + ${length}")
string(SUBSTRING "${output}" ${start} -1 results)
string(REGEX REPLACE "[^\n]*\\.log:[0-9]+: " "" results "${results}")

if(counted STREQUAL "" OR NOT results STREQUAL expected)
  message(FATAL_ERROR "the hits differ.\nexpected:\n${expected}\ngot:\n${output}")
endif()
