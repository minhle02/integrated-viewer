# A prototype of the cache's block format, to measure it. Not product code.
add_executable(iv_cache_proto CacheProto.cpp)
target_link_libraries(iv_cache_proto PRIVATE iv_logcat_core libzstd_static)
