#pragma once

// What the tests of the plugin modules share: a folder of files that goes away,
// and channels that write down their calls.

#include <atomic>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <memory>
#include <optional>
#include <random>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "iv/plugin/core/DeviceChannels.h"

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

// A stream that the test drives: it opens it, gives it bytes, and ends it.
// Lines and pieces as the app's stream gives them.
class FakeStream final : public DeviceStream {
 public:
  // What the test does.
  void open(const bool i_separate = true) {
    if (m_phase == STREAM_PHASE_OPENING) {
      m_phase = STREAM_PHASE_OPEN;
    }
    m_separate = i_separate;
  }
  void give(const StreamChannel i_channel, const std::string& i_bytes) {
    m_waiting[i_channel] += i_bytes;
  }
  void end(const StreamError i_error = STREAM_ERROR_NONE,
           std::string i_message = {}) {
    if (m_phase != STREAM_PHASE_ENDED) {
      m_phase = STREAM_PHASE_ENDED;
      m_error = i_error;
      m_message = std::move(i_message);
    }
  }
  void exit(const int32_t i_code) { m_exitCode = i_code; }
  // Room to write, or none.
  bool room = true;
  std::string written;
  bool inputClosed = false;
  bool closed = false;

  StreamPhase phase() const override { return m_phase; }
  StreamError error() const override { return m_error; }
  std::string message() const override { return m_message; }
  std::optional<int32_t> exitCode() const override { return m_exitCode; }
  size_t waiting(const StreamChannel i_channel) const override {
    return m_waiting[i_channel].size();
  }
  bool drained(const StreamChannel i_channel) const override {
    if (!m_waiting[i_channel].empty()) {
      return false;
    }
    return m_phase == STREAM_PHASE_ENDED ||
           (i_channel == STREAM_CHANNEL_STDERR &&
            m_phase == STREAM_PHASE_OPEN && !m_separate);
  }
  std::string take(const StreamChannel i_channel,
                   const size_t i_most) override {
    std::string& bytes = m_waiting[i_channel];
    std::string out = bytes.substr(0U, i_most);
    bytes.erase(0U, out.size());
    return out;
  }
  bool hasLine(const StreamChannel i_channel) const override {
    const std::string& bytes = m_waiting[i_channel];
    return bytes.find('\n') != std::string::npos ||
           (m_phase == STREAM_PHASE_ENDED && !bytes.empty());
  }
  std::optional<std::string> takeLine(const StreamChannel i_channel) override {
    if (!hasLine(i_channel)) {
      return std::nullopt;
    }
    std::string& bytes = m_waiting[i_channel];
    const size_t end = bytes.find('\n');
    std::string line = bytes.substr(0U, end);
    bytes.erase(0U, end == std::string::npos ? bytes.size() : end + 1U);
    if (!line.empty() && line.back() == '\r') {
      line.pop_back();
    }
    return line;
  }
  bool canWrite() const override {
    return room && m_phase == STREAM_PHASE_OPEN && !inputClosed;
  }
  void write(const std::string_view i_bytes) override { written += i_bytes; }
  void closeInput() override { inputClosed = true; }
  void close() override {
    closed = true;
    end();
    m_waiting[0].clear();
    m_waiting[1].clear();
  }

 private:
  StreamPhase m_phase = STREAM_PHASE_OPENING;
  StreamError m_error = STREAM_ERROR_NONE;
  std::string m_message;
  bool m_separate = true;
  std::optional<int32_t> m_exitCode;
  std::string m_waiting[STREAM_CHANNEL_MAX];
};

// A copy that the test ends.
class FakeJob final : public DeviceJob {
 public:
  void end(const JobStatus i_status, std::string i_message = {}) {
    m_status = i_status;
    m_message = std::move(i_message);
  }
  JobStatus status() const override { return m_status; }
  std::string message() const override { return m_message; }

  // What the plugin gave.
  std::string bytes;
  std::string path;
  uint32_t mode = 0U;

 private:
  JobStatus m_status = JOB_STATUS_RUNNING;
  std::string m_message;
};

// The text of all the bytes of a source.
inline std::string textOf(const base::ByteSource& i_source) {
  std::string text(static_cast<size_t>(i_source.size()), '\0');
  const size_t count = i_source.read(
      0U, std::as_writable_bytes(std::span(text.data(), text.size())));
  text.resize(count);
  return text;
}

// The channels of one window, as fakes that write down their calls in one
// list: the device of the window and the two mirrors. The calls of the second
// mirror start with "second ". The device and the first mirror are ready, the
// second is not. Each display is 1000 x 2000.
class RecordingDevice {
 public:
  RecordingDevice() = default;
  RecordingDevice(const RecordingDevice&) = delete;
  RecordingDevice& operator=(const RecordingDevice&) = delete;

  std::vector<std::string> calls;

  // Not ready: each call of the channel is dropped, and the plugin sees it.
  bool adbReady = true;
  bool scrcpyReady = true;
  bool secondReady = false;
  ScreenInfo display{1000U, 2000U};

  // With full, spawn and openTunnel give none.
  bool full = false;
  std::vector<std::shared_ptr<FakeStream>> streams;
  std::vector<std::shared_ptr<FakeJob>> jobs;

  // The tickets of exec count from 1. A test puts the answers in `answers`.
  uint64_t lastTicket = 0U;
  std::vector<ExecDone> answers;
  std::vector<std::chrono::milliseconds> execTimes;

  AdbDeviceChannel& adb() { return m_adb; }
  ScrcpyChannel& scrcpy(const MirrorSlot i_slot = MIRROR_SLOT_FIRST) {
    return i_slot == MIRROR_SLOT_FIRST ? m_scrcpy : m_second;
  }
  const PluginChannels& channels() const { return m_channels; }
  PluginChannels& channels() { return m_channels; }

 private:
  class Adb final : public AdbDeviceChannel {
   public:
    explicit Adb(RecordingDevice& o_owner) : m_owner(o_owner) {}

    bool ready() const override { return m_owner.adbReady; }
    void shell(std::string i_command) override {
      m_owner.calls.push_back(std::format("shell {}", i_command));
    }
    uint64_t exec(std::string i_command,
                  const std::chrono::milliseconds i_time) override {
      m_owner.calls.push_back(std::format("exec {}", i_command));
      m_owner.execTimes.push_back(i_time);
      return ++m_owner.lastTicket;
    }
    std::vector<ExecDone> takeExecDone() override {
      return std::exchange(m_owner.answers, {});
    }
    std::shared_ptr<DeviceStream> spawn(std::string i_command) override {
      m_owner.calls.push_back(std::format("spawn {}", i_command));
      return newStream();
    }
    std::shared_ptr<DeviceStream> openTunnel(std::string i_address) override {
      m_owner.calls.push_back(std::format("tunnel {}", i_address));
      return newStream();
    }
    std::shared_ptr<DeviceJob> push(
        std::shared_ptr<const base::ByteSource> i_data, std::string i_path,
        const uint32_t i_mode) override {
      m_owner.calls.push_back(std::format("push {} {:o}", i_path, i_mode));
      auto job = std::make_shared<FakeJob>();
      job->bytes = textOf(*i_data);
      job->path = std::move(i_path);
      job->mode = i_mode;
      m_owner.jobs.push_back(job);
      return job;
    }

   private:
    std::shared_ptr<DeviceStream> newStream() {
      if (m_owner.full) {
        return nullptr;
      }
      m_owner.streams.push_back(std::make_shared<FakeStream>());
      return m_owner.streams.back();
    }

    RecordingDevice& m_owner;
  };

  class Scrcpy final : public ScrcpyChannel {
   public:
    Scrcpy(RecordingDevice& o_owner, const MirrorSlot i_slot)
        : m_owner(o_owner), m_slot(i_slot) {}

    bool ready() const override {
      return m_slot == MIRROR_SLOT_FIRST ? m_owner.scrcpyReady
                                         : m_owner.secondReady;
    }
    ScreenInfo display() const override { return m_owner.display; }
    void key(const KeyAction i_action, const uint32_t i_code) override {
      record(std::format("key {} {}",
                         i_action == KEY_ACTION_DOWN ? "down" : "up", i_code));
    }
    void touch(const TouchAction i_action, const float i_x, const float i_y,
               const uint64_t i_pointer) override {
      const char* const names[] = {"down", "move", "up"};
      record(std::format("touch {} {:.0f} {:.0f} {}", names[i_action], i_x, i_y,
                         i_pointer));
    }
    void text(std::string i_utf8) override {
      record(std::format("text {}", i_utf8));
    }

   private:
    void record(std::string i_call) {
      m_owner.calls.push_back(m_slot == MIRROR_SLOT_FIRST ? std::move(i_call)
                                                          : "second " + i_call);
    }

    RecordingDevice& m_owner;
    MirrorSlot m_slot;
  };

  Adb m_adb{*this};
  Scrcpy m_scrcpy{*this, MIRROR_SLOT_FIRST};
  Scrcpy m_second{*this, MIRROR_SLOT_SECOND};
  PluginChannels m_channels{.adb = &m_adb, .scrcpy = {&m_scrcpy, &m_second}};
};

}  // namespace iv::plugin
