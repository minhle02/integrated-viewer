# Packs FILE into FILE.xz with xz's strongest level, as one stream with its
# CRC64. CMake has xz in it, so the build needs no xz program. The web pages
# unpack the file with apps/web-common/XzDecoder.js.
#
#   cmake -DFILE=<path> -P XzPack.cmake
#
# Written beside, then renamed: a stopped build leaves no half file.
file(ARCHIVE_CREATE OUTPUT "${FILE}.xz.part" PATHS "${FILE}"
  FORMAT raw COMPRESSION XZ COMPRESSION_LEVEL 9)
file(RENAME "${FILE}.xz.part" "${FILE}.xz")
