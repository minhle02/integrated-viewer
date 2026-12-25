#pragma once

#include <cstdint>
#include <optional>
#include <semaphore>
#include <string>

#include "LogPrintUpdate.h"
#include "iv/io/DeviceFeature.h"
#include "iv/io/Outbox.h"
#include "iv/io/Router.h"

namespace iv::cli {

// Writes the log of a device to the output, as it comes, through a
// LogPrintUpdate on the device loop. The bytes are written on the loop's
// thread.
class LogPrinter {
 public:
  // Adds the feature to the router: before the loop starts. The loop must stop
  // before this object ends. The router must outlive it.
  explicit LogPrinter(io::Router& o_router);
  LogPrinter(const LogPrinter&) = delete;
  LogPrinter& operator=(const LogPrinter&) = delete;
  LogPrinter(LogPrinter&&) = delete;
  LogPrinter& operator=(LogPrinter&&) = delete;
  ~LogPrinter() = default;

  // Waits until the log ends, and returns the exit code. It says on the error
  // output why the log ended. Call it once, on a thread other than the loop's.
  int32_t print(const std::string& i_serial);

 private:
  // Writes the news. On the loop's thread.
  void publish();

  io::Router& m_router;
  std::binary_semaphore m_ended{0};
  // Set on the loop's thread before m_ended is released; read after.
  int32_t m_code = 0;
  std::optional<std::string> m_message;  // what to say; none: nothing
  bool m_over = false;                   // the log ended: later news is dropped

  io::Outbox<LogPrintUpdate::Event> m_news;
  io::FeatureHandle<LogPrintUpdate> m_feature;
};

}  // namespace iv::cli
