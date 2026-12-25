#pragma once

#include <cstdint>

#include "Arguments.h"
#include "LogPrinter.h"
#include "iv/ports/DeviceService.h"

namespace iv::cli {

// What the commands for devices do. Each returns the exit code.
class DeviceCommands {
 public:
  static int32_t run(ports::DeviceService& i_devices, LogPrinter& o_printer,
                     const DeviceOptions& i_options);

 private:
  // One line each: the serial and whether it can be used.
  static int32_t list(ports::DeviceService& i_devices);

  // Writes the log of a device to the output, as it comes, until it ends.
  static int32_t logcat(ports::DeviceService& i_devices, LogPrinter& o_printer,
                        const DeviceOptions& i_options);
};

}  // namespace iv::cli
