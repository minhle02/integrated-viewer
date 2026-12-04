#pragma once

#include <source_location>

#include "iv/base/Logger.h"

// The levels an IV_LOG_* call compiles down to, least to most chatty. Each
// macro below the build's IV_LOG_LEVEL expands to nothing: its arguments are
// not referenced at all, so neither they nor the message formatting they
// would need are ever compiled in or evaluated, not merely skipped at
// runtime.
#define IV_LOG_LEVEL_NONE 0
#define IV_LOG_LEVEL_FATAL 1
#define IV_LOG_LEVEL_ERROR 2
#define IV_LOG_LEVEL_WARNING 3
#define IV_LOG_LEVEL_INFO 4
#define IV_LOG_LEVEL_DEBUG 5
#define IV_LOG_LEVEL_VERBOSE 6

#ifndef IV_LOG_LEVEL
#if defined(NDEBUG)
// A release build keeps what a user-reported crash or failure needs to
// diagnose (fatal/error/warning); info/debug/verbose are for a developer at
// a debug build, not for a release user's disk.
#define IV_LOG_LEVEL IV_LOG_LEVEL_WARNING
#else
#define IV_LOG_LEVEL IV_LOG_LEVEL_VERBOSE
#endif
#endif

// NOLINTBEGIN(cppcoreguidelines-macro-usage)

#if IV_LOG_LEVEL >= IV_LOG_LEVEL_FATAL
#define IV_LOG_FATAL(...)                                                  \
  ::iv::base::Logger::fatal(__func__, std::source_location::current(), \
                            __VA_ARGS__)
#else
#define IV_LOG_FATAL(...) ((void)0)
#endif

#if IV_LOG_LEVEL >= IV_LOG_LEVEL_ERROR
#define IV_LOG_ERROR(...)                                                  \
  ::iv::base::Logger::error(__func__, std::source_location::current(), \
                            __VA_ARGS__)
#else
#define IV_LOG_ERROR(...) ((void)0)
#endif

#if IV_LOG_LEVEL >= IV_LOG_LEVEL_WARNING
#define IV_LOG_WARNING(...)                                                  \
  ::iv::base::Logger::warning(__func__, std::source_location::current(), \
                              __VA_ARGS__)
#else
#define IV_LOG_WARNING(...) ((void)0)
#endif

#if IV_LOG_LEVEL >= IV_LOG_LEVEL_INFO
#define IV_LOG_INFO(...)                                                  \
  ::iv::base::Logger::info(__func__, std::source_location::current(), \
                           __VA_ARGS__)
#else
#define IV_LOG_INFO(...) ((void)0)
#endif

#if IV_LOG_LEVEL >= IV_LOG_LEVEL_DEBUG
#define IV_LOG_DEBUG(...)                                                  \
  ::iv::base::Logger::debug(__func__, std::source_location::current(), \
                            __VA_ARGS__)
#else
#define IV_LOG_DEBUG(...) ((void)0)
#endif

#if IV_LOG_LEVEL >= IV_LOG_LEVEL_VERBOSE
#define IV_LOG_VERBOSE(...)                                                  \
  ::iv::base::Logger::verbose(__func__, std::source_location::current(), \
                              __VA_ARGS__)
#else
#define IV_LOG_VERBOSE(...) ((void)0)
#endif

// NOLINTEND(cppcoreguidelines-macro-usage)
