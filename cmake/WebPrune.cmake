# Removes from an install folder the files that a stage folder of
# cmake/WebStage.cmake replaces: for each hashed name <stem>-<hash><tail> in
# STAGED, the files in PREFIX with the same stem and tail and another hash, and
# the name <stem><tail> without a hash, which older builds made. The install
# then copies STAGED. So the folder holds one build. See
# docs/features/web-file-names/DESIGN.md.
#
#   cmake -DSTAGED=<stage folder> -DPREFIX=<install folder> -P WebPrune.cmake
cmake_minimum_required(VERSION 3.28)
if(NOT STAGED OR NOT PREFIX)
  message(FATAL_ERROR "WebPrune.cmake needs STAGED and PREFIX")
endif()
# `cmake --install --prefix dist/web` gives a relative prefix. A script resolves
# it from the folder that it runs in.
get_filename_component(STAGED "${STAGED}" ABSOLUTE)
get_filename_component(PREFIX "${PREFIX}" ABSOLUTE)
set(hex "[0-9a-f]")
set(hashed_name "^([^.]+)-${hex}${hex}${hex}${hex}${hex}${hex}(\\..+)$")

file(GLOB staged LIST_DIRECTORIES false RELATIVE "${STAGED}" "${STAGED}/*")
set(replaced "")  # stem|tail of each hashed name in STAGED
set(unhashed "")  # stem tail, without a hash
foreach(name IN LISTS staged)
  if(name MATCHES "${hashed_name}")
    list(APPEND replaced "${CMAKE_MATCH_1}|${CMAKE_MATCH_2}")
    list(APPEND unhashed "${CMAKE_MATCH_1}${CMAKE_MATCH_2}")
  endif()
endforeach()

file(GLOB installed LIST_DIRECTORIES false RELATIVE "${PREFIX}" "${PREFIX}/*")
foreach(name IN LISTS installed)
  set(remove FALSE)
  if(name IN_LIST staged)
    # The install copies it again.
  elseif(name IN_LIST unhashed)
    set(remove TRUE)
  elseif(name MATCHES "${hashed_name}")
    if("${CMAKE_MATCH_1}|${CMAKE_MATCH_2}" IN_LIST replaced)
      set(remove TRUE)
    endif()
  endif()
  if(remove)
    message(STATUS "Removing: ${PREFIX}/${name}")
    file(REMOVE "${PREFIX}/${name}")
  endif()
endforeach()
