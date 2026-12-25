#include "DeviceCommands.h"

#include <cstdlib>
#include <mutex>
#include <optional>
#include <print>
#include <semaphore>
#include <string>

namespace iv::cli {
namespace {

// Keeps the first thing it is told.
class FirstSnapshot final : public ports::DeviceListener {
 public:
  void devicesChanged(const ports::DeviceSnapshot& i_snapshot) override {
    const std::lock_guard lock(m_mutex);
    if (!m_snapshot) {
      m_snapshot = i_snapshot;
      m_told.release();
    }
  }

  // Waits for it.
  ports::DeviceSnapshot take() {
    m_told.acquire();
    const std::lock_guard lock(m_mutex);
    return m_snapshot.value_or(ports::DeviceSnapshot{});
  }

 private:
  std::mutex m_mutex;
  std::optional<ports::DeviceSnapshot> m_snapshot;
  std::binary_semaphore m_told{0};
};

ports::DeviceSnapshot devicesNow(ports::DeviceService& i_devices) {
  FirstSnapshot first;
  i_devices.watch(first);
  ports::DeviceSnapshot snapshot = first.take();
  i_devices.unwatch(first);
  return snapshot;
}

const char* nameOf(const ports::DeviceStatus i_status) {
  if (i_status == ports::DEVICE_STATUS_READY) {
    return "ready";
  }
  if (i_status == ports::DEVICE_STATUS_OFFLINE) {
    return "offline";
  }
  if (i_status == ports::DEVICE_STATUS_UNAUTHORIZED) {
    return "unauthorized";
  }
  return "not ready";
}

int32_t fail(const std::string& i_message) {
  std::println(stderr, "iv_cli: {}", i_message);
  return EXIT_FAILURE;
}

}  // namespace

int32_t DeviceCommands::run(ports::DeviceService& i_devices,
                            LogPrinter& o_printer,
                            const DeviceOptions& i_options) {
  return i_options.command == DEVICE_COMMAND_LIST
             ? list(i_devices)
             : logcat(i_devices, o_printer, i_options);
}

int32_t DeviceCommands::list(ports::DeviceService& i_devices) {
  const ports::DeviceSnapshot snapshot = devicesNow(i_devices);
  if (snapshot.error) {
    return fail(snapshot.error->message);
  }
  if (snapshot.devices.empty()) {
    std::println("no devices");
  }
  for (const ports::Device& device : snapshot.devices) {
    std::println("{}\t{}", device.serial, nameOf(device.status));
  }
  return EXIT_SUCCESS;
}

int32_t DeviceCommands::logcat(ports::DeviceService& i_devices,
                               LogPrinter& o_printer,
                               const DeviceOptions& i_options) {
  std::optional<std::string> serial = i_options.serial;
  // The watch starts the adb server if it is not running: the log's own
  // connection does not.
  const ports::DeviceSnapshot snapshot = devicesNow(i_devices);
  if (snapshot.error) {
    return fail(snapshot.error->message);
  }
  if (!serial) {
    for (const ports::Device& device : snapshot.devices) {
      if (device.status != ports::DEVICE_STATUS_READY) {
        continue;
      }
      if (serial) {
        return fail("several devices are ready: give a serial");
      }
      serial = device.serial;
    }
    if (!serial) {
      return fail("no device is ready");
    }
  }

  return o_printer.print(*serial);
}

}  // namespace iv::cli
