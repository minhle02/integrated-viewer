// Streaming as an app runs it: the session's thread, a thread pool, a thread
// that reads the device, and real files. Mostly useful under the sanitizers.
// Only the test's thread checks anything.

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <future>
#include <iterator>
#include <memory>
#include <random>
#include <semaphore>
#include <string>
#include <system_error>
#include <thread>
#include <utility>
#include <variant>
#include <vector>

#include "iv/logcat/engine/InputManager.h"
#include "iv/logcat/engine/LooperThread.h"
#include "iv/logcat/engine/RowText.h"
#include "iv/logcat/engine/Session.h"
#include "iv/platform/DiskTempFileStore.h"
#include "iv/platform/StdFileSystem.h"
#include "iv/platform/ThreadPool.h"

namespace iv::logcat {
namespace {

// Small enough that the stream takes many blocks.
constexpr SessionSettings SETTINGS{4096U, 5U};
constexpr uint32_t LINE_COUNT = 40000U;
constexpr std::chrono::seconds PATIENCE{60};

// A folder of its own, removed when the test ends.
class Folder {
 public:
  Folder()
      : m_path(std::filesystem::temp_directory_path() /
               std::format("iv-stream-{}-{}", std::random_device{}(),
                           std::random_device{}())) {}
  Folder(const Folder&) = delete;
  Folder& operator=(const Folder&) = delete;
  ~Folder() {
    std::error_code ignored;
    std::filesystem::remove_all(m_path, ignored);
  }

  const std::filesystem::path& path() const { return m_path; }

 private:
  std::filesystem::path m_path;
};

// What the device sends, and the messages of its rows.
struct DeviceLog {
  std::string content;
  std::vector<std::string> messages;
};

DeviceLog makeDeviceLog() {
  DeviceLog log;
  for (uint32_t line = 0U; line < LINE_COUNT; ++line) {
    if (line % 11U == 0U) {
      log.content += "--------- beginning of main\n";
      continue;
    }
    const std::string message = std::format("line {}", line);
    log.content += std::format("11-29 09:21:04.103  1  2 D Tag: {}\n", message);
    log.messages.push_back(message);
  }
  return log;
}

// Gives a log in pieces of any size, a little at a time, and then ends.
class ReplaySource final : public ports::LiveSource {
 public:
  explicit ReplaySource(const std::string& i_content) : m_content(i_content) {}

  std::expected<base::ReadResult, base::Error> read(
      const std::span<std::byte> o_buffer,
      const std::chrono::milliseconds /*i_timeout*/) override {
    if (m_offset == m_content.size()) {
      return base::ReadResult{base::READ_STATE_END, 0U};
    }
    // Slow enough that the stream lasts a good part of a second.
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
    // Pieces of many sizes, which cut lines anywhere.
    const size_t count =
        std::min<size_t>({o_buffer.size(), m_content.size() - m_offset,
                          1U + (m_offset * 7919U) % 8000U});
    std::ranges::copy(
        std::as_bytes(std::span(m_content)).subspan(m_offset, count),
        o_buffer.begin());
    m_offset += count;
    return base::ReadResult{base::READ_STATE_DATA, count};
  }

  void cancel() override {}

 private:
  const std::string& m_content;
  size_t m_offset = 0U;
};

class ReplayService final : public ports::DeviceService {
 public:
  explicit ReplayService(const std::string& i_content) : m_content(i_content) {}

  void watch(ports::DeviceListener& /*i_listener*/) override {}
  void unwatch(ports::DeviceListener& /*i_listener*/) override {}
  void retry() override {}

  std::expected<std::unique_ptr<ports::LiveSource>, base::Error> openLogcat(
      const std::string& /*i_serial*/) override {
    return std::make_unique<ReplaySource>(m_content);
  }

 private:
  const std::string& m_content;
};

std::string contentOf(const std::filesystem::path& i_file) {
  std::ifstream stream(i_file, std::ios::binary);
  return {std::istreambuf_iterator<char>(stream),
          std::istreambuf_iterator<char>()};
}

FilterSet hidingThoseEndingIn(const char i_last) {
  FilterSet set;
  Predicate when;
  when.message = TextMatch{std::string{i_last, '$'}, false};
  set.filters.push_back(Filter{1U, FILTER_KIND_NEGATIVE, true, when});
  return set;
}

TEST_CASE("A stream is written whole and read right while filters change") {
  const Folder folder;
  const DeviceLog log = makeDeviceLog();
  platform::StdFileSystem files;
  platform::DiskTempFileStore store(folder.path(), "logcat");
  ReplayService devices(log.content);
  platform::ThreadPool pool(4U);
  const auto looper = std::make_shared<Looper>();
  std::counting_semaphore<> wake(0);
  Session session(Ports{files, pool, &devices, &store}, looper, SETTINGS,
                  [&wake] { wake.release(); });
  InputManager input(*looper);
  LooperThread thread(*looper, session);
  thread.start();

  REQUIRE(input.post(StartStream{"abc"}).has_value());
  uint64_t newestRun = 1U;
  uint64_t rowCount = 0U;
  uint32_t changeCount = 0U;
  bool stopped = false;
  bool finished = false;
  std::vector<Row> rows;
  bool fetched = false;
  const auto deadline = std::chrono::steady_clock::now() + PATIENCE;
  while (!fetched && std::chrono::steady_clock::now() < deadline) {
    [[maybe_unused]] const bool woken =
        wake.try_acquire_for(std::chrono::milliseconds(20));
    for (Event& event : session.drain()) {
      if (const auto* const change = std::get_if<StreamChanged>(&event)) {
        stopped = change->status == STREAM_STATUS_STOPPED;
      } else if (const auto* const counted =
                     std::get_if<RowCountChanged>(&event)) {
        if (counted->run == newestRun) {
          rowCount = counted->rowCount;
        }
        // New filters while the device is still sending.
        if (!stopped && changeCount < 6U && counted->rowCount > 200U) {
          REQUIRE(input
                      .post(SetFilters{hidingThoseEndingIn(
                          static_cast<char>('0' + changeCount))})
                      .has_value());
          ++changeCount;
          ++newestRun;
          finished = false;
        }
        if (changeCount > 0U) {
          REQUIRE(input.post(StartSearch{TextMatch{"7$", false}}).has_value());
        }
      } else if (const auto* const done = std::get_if<LoadFinished>(&event)) {
        if (done->run == newestRun) {
          finished = true;
          REQUIRE(input.post(FetchRows{uint64_t{0}, 10000U, 1U}).has_value());
        }
      } else if (auto* const ready = std::get_if<RowsReady>(&event)) {
        if (ready->run == newestRun && finished) {
          rows = std::move(ready->rows);
          fetched = true;
        }
      } else {
        CHECK_FALSE(std::holds_alternative<EngineError>(event));
      }
    }
  }
  thread.shutdown();
  pool.shutdown();

  REQUIRE(fetched);
  CHECK(changeCount > 0U);
  std::vector<std::string> shown = log.messages;
  const char hidden = static_cast<char>('0' + changeCount - 1U);
  std::erase_if(shown, [hidden](const std::string& i_message) {
    return i_message.back() == hidden;
  });
  CHECK(rowCount == shown.size());
  REQUIRE(rows.size() == std::min<size_t>(shown.size(), 10000U));
  size_t wrong = 0U;
  for (size_t index = 0U; index < rows.size(); ++index) {
    wrong +=
        RowText::of(rows[index], rows[index].message) != shown[index] ? 1U : 0U;
  }
  CHECK(wrong == 0U);

  // One capture, byte for byte what was sent.
  std::vector<std::filesystem::path> captures;
  for (const auto& entry : std::filesystem::directory_iterator(folder.path())) {
    captures.push_back(entry.path());
  }
  REQUIRE(captures.size() == 1U);
  CHECK(contentOf(captures.front()) == log.content);
}

}  // namespace
}  // namespace iv::logcat
