# Gives the files that a web page loads names with a hash of their content, so
# that a browser never uses an old copy of a file with a new page. Copies each
# file into FOLDER as <stem>-<hash><tail>, and can then write a page that names
# them. See docs/features/web-file-names/DESIGN.md.
#
#   cmake -DFOLDER=<stage folder> -DFILES=<KEY=path|KEY=path...>
#         [-DNAMES=<names.cmake>] [-DCOMMON=<names.cmake>]
#         [-DTEMPLATE=<page.html.in> -DPAGE=<page.html>] -P WebStage.cmake
#
# FOLDER is emptied first: it then holds only the files of this run.
# KEY sets IV_<KEY> to the hashed name. A page template names the file as
# @IV_<KEY>@. The hash is the first 6 hex digits of the SHA-256 of the file.
# The stem and the tail are the parts of the file name at its first dot.
# NAMES: writes the names as set() lines, for the pages of other folders.
# COMMON: reads such a file before it writes the page.
# The page is written last, so a run that stops leaves no page.
cmake_minimum_required(VERSION 3.28)
if(NOT FOLDER OR NOT FILES)
  message(FATAL_ERROR "WebStage.cmake needs FOLDER and FILES")
endif()
file(REMOVE_RECURSE "${FOLDER}")
file(MAKE_DIRECTORY "${FOLDER}")

string(REPLACE "|" ";" pairs "${FILES}")
set(keys "")
foreach(pair IN LISTS pairs)
  if(NOT pair MATCHES "^([A-Z0-9_]+)=(.+)$")
    message(FATAL_ERROR "WebStage.cmake: not KEY=path: ${pair}")
  endif()
  set(key "${CMAKE_MATCH_1}")
  set(path "${CMAKE_MATCH_2}")
  get_filename_component(name "${path}" NAME)
  string(FIND "${name}" "." dot)
  if(dot LESS 1)
    message(FATAL_ERROR "WebStage.cmake: ${name} has no stem and tail")
  endif()
  string(SUBSTRING "${name}" 0 ${dot} stem)
  string(SUBSTRING "${name}" ${dot} -1 tail)
  file(SHA256 "${path}" sum)
  string(SUBSTRING "${sum}" 0 6 hash)
  set(hashed "${stem}-${hash}${tail}")
  file(COPY_FILE "${path}" "${FOLDER}/${hashed}")
  set(IV_${key} "${hashed}")
  list(APPEND keys ${key})
endforeach()

if(NAMES)
  set(lines "# Written by cmake/WebStage.cmake: the names of the shared page files.\n")
  foreach(key IN LISTS keys)
    string(APPEND lines "set(IV_${key} \"${IV_${key}}\")\n")
  endforeach()
  file(WRITE "${NAMES}.part" "${lines}")
  file(RENAME "${NAMES}.part" "${NAMES}")
endif()

if(TEMPLATE)
  if(COMMON)
    include("${COMMON}")
  endif()
  # configure_file writes an empty text for a name without a value: stop first.
  file(READ "${TEMPLATE}" text)
  string(REGEX MATCHALL "@[A-Za-z0-9_]+@" placeholders "${text}")
  foreach(placeholder IN LISTS placeholders)
    string(REGEX REPLACE "^@(.+)@$" "\\1" variable "${placeholder}")
    if(NOT variable MATCHES "^IV_" OR NOT DEFINED ${variable})
      message(FATAL_ERROR "WebStage.cmake: ${TEMPLATE} has ${placeholder}, which has no value")
    endif()
  endforeach()
  # @ONLY: the ${...} of the page's JavaScript stays.
  configure_file("${TEMPLATE}" "${PAGE}.part" @ONLY)
  file(RENAME "${PAGE}.part" "${PAGE}")
endif()
