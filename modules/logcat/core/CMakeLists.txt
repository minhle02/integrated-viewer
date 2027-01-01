iv_add_module(iv_logcat_core
  SOURCES 
    src/BlockTimes.cpp
    src/FilterEvaluator.cpp
    src/FilterMarker.cpp
    src/LineAssembler.cpp
    src/LineBits.cpp
    src/LineIndex.cpp
    src/LiteralMatcher.cpp
    src/LogcatLine.cpp
    src/MessagePatterns.cpp
    src/LogLineParser.cpp
    src/PatternPlan.cpp
    src/RowPatterns.cpp
    src/LogLineReconstructor.cpp
    src/RegexGroups.cpp
    src/TextFinder.cpp
    src/TextMatcher.cpp
    src/TimeLimits.cpp
  DEPS iv_base)
# Private: RE2 does not show in the headers.
target_link_libraries(iv_logcat_core PRIVATE re2::re2)
