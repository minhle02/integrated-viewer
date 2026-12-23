#pragma once

// What the tests of the plugin modules share: a folder of files that goes away,
// and a device that writes down its calls.

#include <atomic>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <random>
#include <string>
#include <utility>
#include <vector>

#include "iv/plugin/core/PluginDevice.h"

namespace iv::plugin {

class TempFolder {
 public:
  TempFolder() {
    static std::atomic<uint32_t> counter{0U};
    m_path = std::filesystem::temp_directory_path() /
             std::format("iv-plugin-test-{}-{}", uniqueNumber(),
                         counter.fetch_add(1U));
    std::filesystem::remove_all(m_path);
    std::filesystem::create_directories(m_path);
  }
  TempFolder(const TempFolder&) = delete;
  TempFolder& operator=(const TempFolder&) = delete;
  ~TempFolder() {
    std::error_code ignored;
    std::filesystem::remove_all(m_path, ignored);
  }

  static uint64_t uniqueNumber() {
    // Tests run in parallel as separate programs, so the clock is not enough.
    std::random_device device;
    const uint64_t high = device();
    return (high << 32U) ^ device() ^
           static_cast<uint64_t>(
               std::chrono::steady_clock::now().time_since_epoch().count());
  }

  const std::filesystem::path& path() const { return m_path; }

  // Writes a file, with the folders above it.
  void write(const std::string& i_name, const std::string& i_text) const {
    const std::filesystem::path file = m_path / i_name;
    std::filesystem::create_directories(file.parent_path());
    std::ofstream(file, std::ios::binary) << i_text;
  }

 private:
  std::filesystem::path m_path;
};

class RecordingDevice final : public PluginDevice {
 public:
  std::vector<std::string> calls;

  void key(const KeyAction i_action, const uint32_t i_code) override {
    calls.push_back(std::format(
        "key {} {}", i_action == KEY_ACTION_DOWN ? "down" : "up", i_code));
  }
  void touch(const TouchAction i_action, const float i_x, const float i_y,
             const uint64_t i_pointer) override {
    const char* const names[] = {"down", "move", "up"};
    calls.push_back(std::format("touch {} {:.2f} {:.2f} {}", names[i_action],
                                i_x, i_y, i_pointer));
  }
  void text(std::string i_utf8) override {
    calls.push_back(std::format("text {}", i_utf8));
  }
  void shell(std::string i_command) override {
    calls.push_back(std::format("shell {}", i_command));
  }
  // The tickets count from 1. A test puts the answers in `answers`.
  uint64_t exec(std::string i_command,
                const std::chrono::milliseconds i_time) override {
    calls.push_back(std::format("exec {}", i_command));
    execTimes.push_back(i_time);
    return ++lastTicket;
  }
  std::vector<ExecDone> takeExecDone() override {
    return std::exchange(answers, {});
  }

  uint64_t lastTicket = 0U;
  std::vector<ExecDone> answers;
  std::vector<std::chrono::milliseconds> execTimes;
};

}  // namespace iv::plugin
