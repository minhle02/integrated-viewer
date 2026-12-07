iv_add_module(iv_logcat_core
  SOURCES 
    src/FilterEvaluator.cpp
    src/FilterMarker.cpp
    src/LineAssembler.cpp
    src/LineBits.cpp
    src/LineIndex.cpp
    src/LogcatLine.cpp
    src/LogLineParser.cpp
    src/ShownRow.cpp
    src/TextFinder.cpp
    src/TextMatcher.cpp
  DEPS iv_base)
# Private: RE2 does not show in the headers.
target_link_libraries(iv_logcat_core PRIVATE re2::re2)
