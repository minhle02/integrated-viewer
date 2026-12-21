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

#include "iv/bridge/LocalBridge.h"
#include "iv/logcat/api/Engine.h"
#include "iv/logcat/api/RowText.h"
#include "iv/logcat/capture/CaptureService.h"
#include "iv/logcat/engine/EngineSettings.h"
#include "iv/logcat/engine/Ports.h"
#include "iv/platform/DiskTempFileStore.h"
#include "iv/platform/RoutedFileSystem.h"
#include "iv/platform/StdFileSystem.h"
#include "iv/platform/ThreadPool.h"

namespace iv::logcat {
namespace {

// Small enough that the stream takes many blocks.
constexpr EngineSettings SETTINGS{4096U, 5U};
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
    // Not logcat, but a row too, whose message is its whole line. The filters
    // here hide messages by their last digit, so they never hide it.
    if (line % 11U == 0U) {
      log.content += "--------- beginning of main\n";
      log.messages.emplace_back("--------- beginning of main");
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

SetLayer hidingThoseEndingIn(const char i_last) {
  Predicate when;
  when.message = TextMatch{std::string{i_last, '$'}, false};
  return SetLayer{LAYER_FILTERS,
                  {Filter{1U, FILTER_KIND_NEGATIVE, true, when}},
                  LAYER_EXTENT_ALL};
}

// A search of the lines the log has, for lines that end in 7.
SetLayer searchingSevens() {
  Predicate when;
  when.line = TextMatch{"7$", false};
  return SetLayer{LAYER_SEARCH,
                  {Filter{0U, FILTER_KIND_POSITIVE, true, when}},
                  LAYER_EXTENT_SHOWN};
}

TEST_CASE("A stream is written whole and read right while filters change") {
  const Folder folder;
  const DeviceLog log = makeDeviceLog();
  platform::StdFileSystem files;
  platform::DiskTempFileStore store(folder.path(), "logcat");
  platform::RoutedFileSystem routed;
  routed.route(ports::VOLUME_ID_FILES, files);
  routed.route(ports::VOLUME_ID_CAPTURES, store);
  ReplayService devices(log.content);
  platform::ThreadPool pool(4U);
  std::counting_semaphore<> wake(0);
  // Before the engine, which follows its files.
  CaptureService streamer(devices, store, [&wake] { wake.release(); });
  auto engine = bridge::LocalBridge::connect(
      Ports{routed, pool, &streamer}, SETTINGS, [&wake] { wake.release(); });

  streamer.start({"abc", 1U, {}});
  // Filters start no load: the stream is run 1 throughout, and the log has a
  // new view for each change.
  uint64_t view = 0U;
  uint64_t rowCount = 0U;
  uint32_t changeCount = 0U;
  bool stopped = false;
  bool loadFinished = false;
  bool asked = false;
  // The rows that are shown when the last change has had its way with all of
  // the log.
  const auto shownCount = [&log](const uint32_t i_changes) {
    const char hidden = static_cast<char>('0' + i_changes - 1U);
    return static_cast<uint64_t>(std::ranges::count_if(
        log.messages, [hidden](const std::string& i_message) {
          return i_message.back() != hidden;
        }));
  };
  std::vector<Row> rows;
  bool fetched = false;
  const auto deadline = std::chrono::steady_clock::now() + PATIENCE;
  while (!fetched && std::chrono::steady_clock::now() < deadline) {
    [[maybe_unused]] const bool woken =
        wake.try_acquire_for(std::chrono::milliseconds(20));
    // As the app does: the capture is opened once it is made.
    for (const StreamEvent& event : streamer.drain()) {
      if (const auto* const change = std::get_if<StreamChanged>(&event)) {
        stopped = change->status == STREAM_STATUS_STOPPED;
        if (change->status == STREAM_STATUS_STARTING) {
          REQUIRE(engine->post(OpenFiles{{change->file}}).has_value());
        }
      }
    }
    for (Event& event : engine->drain()) {
      if (const auto* const counted = std::get_if<PanelProgress>(&event)) {
        if (counted->panel != PANEL_LOG || counted->view != view) {
          continue;  // of the search, or of a view the log has left
        }
        rowCount = counted->rowCount;
        // New filters while the device is still sending.
        if (!stopped && changeCount < 6U && counted->rowCount > 200U) {
          REQUIRE(engine
                      ->post(hidingThoseEndingIn(
                          static_cast<char>('0' + changeCount)))
                      .has_value());
          ++changeCount;
          ++view;
        }
        if (changeCount > 0U) {
          REQUIRE(engine->post(searchingSevens()).has_value());
        }
      } else if (const auto* const done = std::get_if<LoadFinished>(&event)) {
        loadFinished = done->run == 1U;
      } else if (auto* const ready = std::get_if<RowsReady>(&event)) {
        if (ready->panel == PANEL_LOG && ready->view == view && asked) {
          rows = std::move(ready->rows);
          fetched = true;
        }
      } else {
        CHECK_FALSE(std::holds_alternative<EngineError>(event));
      }
    }
    // The stream has ended and the log has all it shows: read it.
    if (loadFinished && changeCount > 0U &&
        rowCount == shownCount(changeCount) && !asked) {
      asked = true;
      REQUIRE(engine->post(FetchRows{uint64_t{0}, 10000U, 1U}).has_value());
    }
  }
  engine.reset();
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
