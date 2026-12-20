#pragma once

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <deque>
#include <expected>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "iv/base/ReadResult.h"
#include "iv/ports/ShellLink.h"

namespace iv::terminal {

// A shell that a test plays: the test says what the shell writes, and reads
// what was sent to it. All of it is safe to use from two threads.
class FakeShell {
 public:
  void output(const std::string& i_text) {
    {
      const std::lock_guard lock(m_mutex);
      m_chunks.push_back(i_text);
    }
    m_cv.notify_all();
  }

  // The shell exits with a code. What was written before is read first.
  void exitWith(const uint8_t i_code) {
    {
      const std::lock_guard lock(m_mutex);
      m_exit = i_code;
    }
    m_cv.notify_all();
  }

  // The connection breaks, with no exit code.
  void breakConnection() {
    {
      const std::lock_guard lock(m_mutex);
      m_broken = true;
    }
    m_cv.notify_all();
  }

  ports::ShellRead read(std::span<std::byte> o_buffer,
                        const std::chrono::milliseconds i_timeout) {
    std::unique_lock lock(m_mutex);
    m_cv.wait_for(lock, i_timeout, [this] {
      return !m_chunks.empty() || m_exit || m_broken || m_cancelled;
    });
    ports::ShellRead out;
    if (!m_chunks.empty()) {
      std::string& chunk = m_chunks.front();
      const size_t count = std::min(chunk.size(), o_buffer.size());
      std::ranges::copy(std::as_bytes(std::span(chunk)).first(count),
                        o_buffer.begin());
      chunk.erase(0U, count);
      if (chunk.empty()) {
        m_chunks.pop_front();
      }
      out.size = count;
    } else if (m_cancelled || m_broken) {
      out.ended = true;
    } else if (m_exit) {
      out.exitCode = m_exit;
      out.ended = true;
    } else {
      out.timedOut = true;
    }
    return out;
  }

  void write(const std::span<const std::byte> i_bytes) {
    const std::lock_guard lock(m_mutex);
    for (const std::byte byte : i_bytes) {
      m_written.push_back(static_cast<char>(byte));
    }
  }

  void resize(const uint16_t i_cols, const uint16_t i_rows) {
    const std::lock_guard lock(m_mutex);
    m_sizes.push_back({i_cols, i_rows});
    m_sizeTimes.push_back(std::chrono::steady_clock::now());
  }

  void cancel() {
    {
      const std::lock_guard lock(m_mutex);
      m_cancelled = true;
    }
    m_cv.notify_all();
  }

  std::string written() const {
    const std::lock_guard lock(m_mutex);
    return m_written;
  }
  std::vector<std::pair<uint16_t, uint16_t>> sizes() const {
    const std::lock_guard lock(m_mutex);
    return m_sizes;
  }
  std::vector<std::chrono::steady_clock::time_point> sizeTimes() const {
    const std::lock_guard lock(m_mutex);
    return m_sizeTimes;
  }
  bool cancelled() const {
    const std::lock_guard lock(m_mutex);
    return m_cancelled;
  }

 private:
  mutable std::mutex m_mutex;
  std::condition_variable m_cv;
  std::deque<std::string> m_chunks;
  std::string m_written;
  std::vector<std::pair<uint16_t, uint16_t>> m_sizes;
  std::vector<std::chrono::steady_clock::time_point> m_sizeTimes;
  std::optional<uint8_t> m_exit;
  bool m_broken = false;
  bool m_cancelled = false;
};

class FakeShellChannel final : public ports::ShellChannel {
 public:
  explicit FakeShellChannel(std::shared_ptr<FakeShell> i_shell)
      : m_shell(std::move(i_shell)) {}

  ports::ShellRead read(std::span<std::byte> o_buffer,
                        const std::chrono::milliseconds i_timeout) override {
    return m_shell->read(o_buffer, i_timeout);
  }
  std::expected<void, base::Error> write(
      const std::span<const std::byte> i_bytes,
      const std::chrono::milliseconds /*i_timeout*/) override {
    m_shell->write(i_bytes);
    return {};
  }
  std::expected<void, base::Error> resize(const uint16_t i_cols,
                                          const uint16_t i_rows) override {
    m_shell->resize(i_cols, i_rows);
    return {};
  }
  void cancel() override { m_shell->cancel(); }

 private:
  std::shared_ptr<FakeShell> m_shell;
};

// A source with a fixed text.
class FakeTextSource final : public ports::LiveSource {
 public:
  explicit FakeTextSource(std::string i_text) : m_text(std::move(i_text)) {}

  std::expected<base::ReadResult, base::Error> read(
      const std::span<std::byte> o_buffer,
      const std::chrono::milliseconds /*i_timeout*/) override {
    if (m_text.empty()) {
      return base::ReadResult{base::READ_STATE_END, 0U};
    }
    const size_t count = std::min(m_text.size(), o_buffer.size());
    std::ranges::copy(std::as_bytes(std::span(m_text)).first(count),
                      o_buffer.begin());
    m_text.erase(0U, count);
    return base::ReadResult{base::READ_STATE_DATA, count};
  }
  void cancel() override { m_text.clear(); }

 private:
  std::string m_text;
};

// The link of a device, as a test sets it up.
class FakeShellLink final : public ports::ShellLink {
 public:
  // What the device says.
  std::set<std::string> featureList = {"shell_v2", "cmd"};
  std::optional<base::Error> featuresError;
  std::optional<base::Error> openError;
  std::string userText = "2000\n";  // the answer of "id -u"
  std::deque<std::string> adbdAnswers;
  std::optional<base::Error> adbdError;
  bool disconnectAnswer = true;
  bool deviceAnswer = true;

  // The shell that the next openShell gives. Set before.
  void nextShell(std::shared_ptr<FakeShell> i_shell) {
    const std::lock_guard lock(m_mutex);
    m_shells.push_back(std::move(i_shell));
  }

  // While set, openShell waits. Release it with open().
  void holdOpen() {
    const std::lock_guard lock(m_mutex);
    m_held = true;
  }
  void open() {
    {
      const std::lock_guard lock(m_mutex);
      m_held = false;
    }
    m_cv.notify_all();
  }

  // What was asked of the link.
  uint32_t opened() const {
    const std::lock_guard lock(m_mutex);
    return m_opened;
  }
  std::vector<std::string> calls() const {
    const std::lock_guard lock(m_mutex);
    return m_calls;
  }
  std::vector<ports::ShellSpec> specs() const {
    const std::lock_guard lock(m_mutex);
    return m_specs;
  }

  std::expected<std::set<std::string>, base::Error> features(
      const std::string& i_serial) override {
    record("features " + i_serial);
    if (featuresError) {
      return std::unexpected(*featuresError);
    }
    return featureList;
  }

  std::expected<std::unique_ptr<ports::ShellChannel>, base::Error> openShell(
      const std::string& i_serial, const ports::ShellSpec& i_spec) override {
    std::unique_lock lock(m_mutex);
    m_calls.push_back("openShell " + i_serial);
    m_specs.push_back(i_spec);
    m_cv.wait(lock, [this] { return !m_held; });
    if (openError) {
      return std::unexpected(*openError);
    }
    ++m_opened;
    std::shared_ptr<FakeShell> shell;
    if (m_shells.empty()) {
      shell = std::make_shared<FakeShell>();
    } else {
      shell = m_shells.front();
      m_shells.pop_front();
    }
    return std::make_unique<FakeShellChannel>(std::move(shell));
  }

  std::expected<std::unique_ptr<ports::LiveSource>, base::Error> run(
      const std::string& i_serial, const std::string& i_command) override {
    record("run " + i_serial + " " + i_command);
    return std::make_unique<FakeTextSource>(userText);
  }

  std::expected<std::string, base::Error> restartAdbd(
      const std::string& i_serial, const ports::AdbdUser i_user) override {
    record(std::string(i_user == ports::ADBD_USER_ROOT ? "root " : "unroot ") +
           i_serial);
    if (adbdError) {
      return std::unexpected(*adbdError);
    }
    if (adbdAnswers.empty()) {
      return std::string("restarting adbd as root");
    }
    std::string answer = adbdAnswers.front();
    adbdAnswers.pop_front();
    return answer;
  }

  std::expected<bool, base::Error> waitForDisconnect(
      const std::string& i_serial,
      const std::chrono::milliseconds /*i_timeout*/) override {
    record("waitForDisconnect " + i_serial);
    return disconnectAnswer;
  }

  std::expected<bool, base::Error> waitForDevice(
      const std::string& i_serial,
      const std::chrono::milliseconds i_timeout) override {
    record("waitForDevice " + i_serial);
    if (!deviceAnswer) {
      std::this_thread::sleep_for(i_timeout);
    }
    return deviceAnswer;
  }

 private:
  void record(std::string i_call) {
    const std::lock_guard lock(m_mutex);
    m_calls.push_back(std::move(i_call));
  }

  mutable std::mutex m_mutex;
  std::condition_variable m_cv;
  std::deque<std::shared_ptr<FakeShell>> m_shells;
  std::vector<std::string> m_calls;
  std::vector<ports::ShellSpec> m_specs;
  uint32_t m_opened = 0U;
  bool m_held = false;
};

}  // namespace iv::terminal
