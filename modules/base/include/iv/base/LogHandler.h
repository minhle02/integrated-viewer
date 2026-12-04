#pragma once

#include <memory>
#include <string_view>

namespace iv::base {

// What Provider<LogHandler> (Provider.h) builds a concrete implementation of,
// and what Logger (Logger.h) calls through. Swappable at runtime via
// setHandler, which is what lets a test install a capturing fake instead of
// the real one, the same way other ports in this codebase are faked in
// tests: constructed directly and substituted in, not picked by a macro.
class LogHandler {
 public:
  virtual ~LogHandler() = default;

  virtual void fatal(std::string_view i_log) = 0;
  virtual void error(std::string_view i_log) = 0;
  virtual void warning(std::string_view i_log) = 0;
  virtual void info(std::string_view i_log) = 0;
  virtual void debug(std::string_view i_log) = 0;
  virtual void verbose(std::string_view i_log) = 0;

  // The handler every IV_LOG_* call reaches, until setHandler installs a
  // different one. Built from Provider<LogHandler>::create() on first use by
  // a function-local static, not a namespace-scope global, so there is no
  // static-initialization-order question of when it starts existing.
  //
  // Returned as shared_ptr, not a reference: a call in progress on the
  // handler setHandler is about to replace stays alive for the shared_ptr
  // holding it, rather than being destroyed out from under that call.
  static std::shared_ptr<LogHandler> get();
  static void setHandler(std::shared_ptr<LogHandler> i_handler);
};

}  // namespace iv::base
