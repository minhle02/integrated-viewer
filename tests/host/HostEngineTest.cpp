#include <atomic>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <variant>
#include <vector>

#include "TempFolder.h"
#include "iv/host/Frame.h"
#include "iv/host/HostEngine.h"
#include "iv/host/RootedCacheStore.h"
#include "iv/logcat/wire/Wire.h"
#include "iv/platform/DiskCacheStore.h"
#include "iv/platform/StdFileSystem.h"
#include "iv/ports/FileRefs.h"

namespace iv::host {
namespace {

using namespace std::chrono_literals;
using logcat::Event;

// A HostEngine driven as a host drives one: bytes in, bytes out, drained when
// it wakes.
class Viewer {
 public:
  explicit Viewer(VirtualFileSystem& i_files,
                  ports::CacheStore* i_caches = nullptr,
                  const HostEngineExtras& i_extras = {})
      : m_engine(
            i_files, i_caches, logcat::EngineSettings{}, 3U,
            [this] {
              {
                const std::scoped_lock lock(m_mutex);
                ++m_wakes;
              }
              m_woken.notify_all();
            },
            i_extras) {}

  // From now on the events are drained as frames of at most this many bytes.
  void limitFrames(const uint32_t i_maxBytes) { m_maxFrame = i_maxBytes; }

  // The sizes of the batches drained so far, in order.
  const std::vector<size_t>& batchSizes() const { return m_batchSizes; }

  std::optional<std::vector<std::byte>> post(const logcat::Request& i_request) {
    return m_engine.post(logcat::Wire::encode(i_request));
  }

  std::optional<std::vector<std::byte>> postBytes(
      const std::vector<std::byte>& i_bytes) {
    return m_engine.post(i_bytes);
  }

  // Drains as it wakes until i_done holds for the events so far, or 10 s.
  bool waitFor(const std::function<bool(const std::vector<Event>&)>& i_done) {
    const auto deadline = std::chrono::steady_clock::now() + 10s;
    while (true) {
      // Before the drain, so that a wake during it is not missed.
      const uint64_t seen = wakes();
      for (const auto& batch : m_engine.drainFrames(m_maxFrame)) {
        m_batchSizes.push_back(batch.size());
        auto events = logcat::Wire::decodeEvents(batch);
        REQUIRE(events.has_value());
        m_events.insert(m_events.end(), events->begin(), events->end());
      }
      if (i_done(m_events)) {
        return true;
      }
      std::unique_lock lock(m_mutex);
      if (!m_woken.wait_until(lock, deadline,
                              [&] { return m_wakes != seen; })) {
        return false;
      }
    }
  }

  // Waits until a load has finished, then fetches the log's rows: their count.
  uint64_t rowsWhenLoaded() {
    REQUIRE(waitFor([](const std::vector<Event>& i_events) {
      return has<logcat::LoadFinished>(i_events);
    }));
    return rowsNow();
  }

  // The rows the log has now.
  uint64_t rowsNow() {
    const size_t before = m_events.size();
    REQUIRE_FALSE(post(logcat::FetchRows{uint64_t{0}, 10000U}).has_value());
    REQUIRE(waitFor([before](const std::vector<Event>& i_events) {
      for (size_t index = before; index < i_events.size(); ++index) {
        if (std::holds_alternative<logcat::RowsReady>(i_events[index])) {
          return true;
        }
      }
      return false;
    }));
    for (size_t index = m_events.size(); index-- > before;) {
      if (const auto* const rows =
              std::get_if<logcat::RowsReady>(&m_events[index])) {
        return rows->rowCount;
      }
    }
    return 0U;
  }

  const std::vector<Event>& events() const { return m_events; }

  uint64_t wakes() {
    const std::scoped_lock lock(m_mutex);
    return m_wakes;
  }

  template <typename T>
  static bool has(const std::vector<Event>& i_events) {
    for (const Event& event : i_events) {
      if (std::holds_alternative<T>(event)) {
        return true;
      }
    }
    return false;
  }

 private:
  std::mutex m_mutex;
  std::condition_variable m_woken;
  uint64_t m_wakes = 0U;
  std::vector<Event> m_events;
  uint32_t m_maxFrame = iv::host::MAX_FRAME_BYTES;
  std::vector<size_t> m_batchSizes;
  HostEngine m_engine;  // last: its threads call the members above
};

TEST_CASE("HostEngine: requests as bytes load files, and events come back") {
  const TempFolder folder;
  VirtualFileSystem files;
  files.add("T1/a.log", {folder.write("a.log", logLines("a", 300)), "a"});
  files.add("T1/b.log", {folder.write("b.log", logLines("b", 200)), "b"});
  files.complete("T1/a.log");
  files.complete("T1/b.log");

  Viewer viewer(files);
  CHECK_FALSE(viewer.post(logcat::OpenFiles{
      ports::FileRefs::of(ports::VOLUME_ID_HOST, {"T1/a.log", "T1/b.log"})}));
  CHECK(viewer.rowsWhenLoaded() == 500U);
  CHECK(viewer.wakes() > 0U);
  CHECK_FALSE(Viewer::has<logcat::EngineError>(viewer.events()));
}

TEST_CASE("HostEngine: a refused request comes back as an error's bytes") {
  VirtualFileSystem files;
  Viewer viewer(files);

  const auto wrong = viewer.post(logcat::FetchRows{uint64_t{0}, 0U});
  REQUIRE(wrong.has_value());
  const auto error = logcat::Wire::decodeRequestError(
      wrong.value_or(std::vector<std::byte>{}));
  REQUIRE(error.has_value());
  CHECK(error->error.code == base::ERROR_CODE_INVALID_ARGUMENT);

  const auto garbage = viewer.postBytes({std::byte{1}, std::byte{2}});
  REQUIRE(garbage.has_value());
  CHECK(logcat::Wire::decodeRequestError(
            garbage.value_or(std::vector<std::byte>{}))
            .has_value());

  // A name the host does not serve: the load reports it.
  CHECK_FALSE(viewer.post(logcat::OpenFiles{
      ports::FileRefs::of(ports::VOLUME_ID_HOST, {"T1/unknown.log"})}));
  CHECK(viewer.waitFor([](const std::vector<Event>& i_events) {
    return Viewer::has<logcat::EngineError>(i_events);
  }));
}

TEST_CASE(
    "HostEngine: files of the machine are named only if the host allows") {
  const TempFolder folder;
  const auto path = folder.write("own.log", logLines("own", 120));
  const logcat::OpenFiles open{
      ports::FileRefs::of(ports::VOLUME_ID_FILES, {path})};
  VirtualFileSystem files;

  SECTION("without a file system of the disk, they are refused") {
    Viewer viewer(files);
    CHECK_FALSE(viewer.post(open));
    CHECK(viewer.waitFor([](const std::vector<Event>& i_events) {
      return Viewer::has<logcat::EngineError>(i_events);
    }));
    for (const Event& event : viewer.events()) {
      if (const auto* const error = std::get_if<logcat::EngineError>(&event)) {
        CHECK(error->error.message.contains("not a file of the host"));
      }
    }
  }
  SECTION("with one, they are read") {
    platform::StdFileSystem disk;
    Viewer viewer(files, nullptr, {.disk = &disk});
    CHECK_FALSE(viewer.post(open));
    CHECK(viewer.rowsWhenLoaded() == 120U);
  }
}

TEST_CASE(
    "HostEngine: the logs of streams are read only if the host gives them") {
  const TempFolder folder;
  const auto path = folder.write("logcat-1.log", logLines("cap", 90));
  const logcat::OpenFiles open{
      ports::FileRefs::of(ports::VOLUME_ID_CAPTURES, {path})};
  VirtualFileSystem files;

  SECTION("without a file system for them, they are refused") {
    platform::StdFileSystem disk;
    Viewer viewer(files, nullptr, {.disk = &disk});  // the disk is not them
    CHECK_FALSE(viewer.post(open));
    CHECK(viewer.waitFor([](const std::vector<Event>& i_events) {
      return Viewer::has<logcat::EngineError>(i_events);
    }));
    for (const Event& event : viewer.events()) {
      if (const auto* const error = std::get_if<logcat::EngineError>(&event)) {
        CHECK(error->error.message.contains("not a file of the host"));
      }
    }
  }
  SECTION("with one, they are read") {
    platform::StdFileSystem captures;
    Viewer viewer(files, nullptr, {.captures = &captures});
    CHECK_FALSE(viewer.post(open));
    CHECK(viewer.rowsWhenLoaded() == 90U);
  }
}

TEST_CASE("HostEngine: the events come out in batches that fit a frame") {
  const TempFolder folder;
  VirtualFileSystem files;
  files.add("T1/a.log", {folder.write("a.log", logLines("a", 400)), "a"});
  files.complete("T1/a.log");

  SECTION("many events are split between batches, in order") {
    Viewer viewer(files);
    viewer.limitFrames(300U);
    CHECK_FALSE(viewer.post(logcat::OpenFiles{
        ports::FileRefs::of(ports::VOLUME_ID_HOST, {"T1/a.log"})}));
    CHECK(viewer.rowsWhenLoaded() == 400U);
    for (const size_t size : viewer.batchSizes()) {
      CHECK(size <= 300U);
    }
    CHECK(viewer.batchSizes().size() > 1U);
  }
  SECTION("an event of rows that alone is too large goes without its rows") {
    Viewer viewer(files);
    CHECK_FALSE(viewer.post(logcat::OpenFiles{
        ports::FileRefs::of(ports::VOLUME_ID_HOST, {"T1/a.log"})}));
    REQUIRE(viewer.waitFor([](const std::vector<Event>& i_events) {
      return Viewer::has<logcat::LoadFinished>(i_events);
    }));
    viewer.limitFrames(2000U);  // the 400 rows are far more than this
    CHECK_FALSE(viewer.post(logcat::FetchRows{uint64_t{0}, 400U}));
    REQUIRE(viewer.waitFor([](const std::vector<Event>& i_events) {
      return Viewer::has<logcat::RowsReady>(i_events);
    }));
    for (const Event& event : viewer.events()) {
      if (const auto* const ready = std::get_if<logcat::RowsReady>(&event)) {
        CHECK(ready->rows.empty());
        CHECK(ready->rowCount == 400U);
      }
    }
    for (const size_t size : viewer.batchSizes()) {
      CHECK(size <= 2000U);
    }
  }
}

TEST_CASE("HostEngine: logs come one by one, and are shown as they do") {
  const TempFolder folder;
  VirtualFileSystem files;
  std::atomic<int> opens{0};
  files.onOpen([&opens](const std::filesystem::path&) { ++opens; });
  files.add("T1/a.log", {folder.write("a.log", logLines("a", 300)), "a"});
  files.add("T1/b.log", {folder.path() / "b.log", "b"});  // on its way
  files.complete("T1/a.log");

  Viewer viewer(files);
  CHECK_FALSE(viewer.post(logcat::OpenFiles{
      ports::FileRefs::of(ports::VOLUME_ID_HOST, {"T1/a.log", "T1/b.log"})}));
  // All of the first is shown while the second is waited for.
  REQUIRE(viewer.waitFor([](const std::vector<Event>& i_events) {
    for (const Event& event : i_events) {
      const auto* const progress = std::get_if<logcat::LoadProgress>(&event);
      if (progress != nullptr && progress->lineCount == 300U) {
        return true;
      }
    }
    return false;
  }));
  // The engine asks for the second, as a host waits to be asked.
  const auto deadline = std::chrono::steady_clock::now() + 10s;
  while (opens == 0 && std::chrono::steady_clock::now() < deadline) {
    std::this_thread::sleep_for(1ms);
  }
  REQUIRE(opens == 1);
  CHECK(viewer.rowsNow() == 300U);
  CHECK_FALSE(Viewer::has<logcat::LoadFinished>(viewer.events()));

  folder.write("b.log", logLines("b", 200));
  files.complete("T1/b.log");
  CHECK(viewer.rowsWhenLoaded() == 500U);
  // Only the log that was on its way is asked for, once, though the engine
  // opens both again for their rows.
  CHECK(opens == 1);
}

TEST_CASE("HostEngine: a ticket opened again reads its caches, no log") {
  const TempFolder folder;
  platform::DiskCacheStore disk;
  RootedCacheStore caches(disk, folder.path() / "caches");
  const std::filesystem::path a = folder.write("a.log", logLines("a", 300));
  const std::filesystem::path b = folder.write("b.log", logLines("b", 200));
  {
    VirtualFileSystem files;
    files.add("T1/a.log", {a, "T1:a"});
    files.add("T1/b.log", {b, "T1:b"});
    files.complete("T1/a.log");
    files.complete("T1/b.log");
    Viewer first(files, &caches);
    CHECK_FALSE(first.post(logcat::OpenFiles{
        ports::FileRefs::of(ports::VOLUME_ID_HOST, {"T1/a.log", "T1/b.log"})}));
    CHECK(first.rowsWhenLoaded() == 500U);
  }
  CHECK(std::filesystem::exists(folder.path() / "caches" / "T1" / ".iv_cache"));

  // Known again by name and identity, and never got.
  VirtualFileSystem files;
  std::atomic<int> opens{0};
  files.onOpen([&opens](const std::filesystem::path&) { ++opens; });
  files.add("T1/a.log", {folder.path() / "never-a.log", "T1:a"});
  files.add("T1/b.log", {folder.path() / "never-b.log", "T1:b"});
  Viewer again(files, &caches);
  CHECK_FALSE(again.post(logcat::OpenFiles{
      ports::FileRefs::of(ports::VOLUME_ID_HOST, {"T1/a.log", "T1/b.log"})}));
  CHECK(again.rowsWhenLoaded() == 500U);
  CHECK(opens == 0);
}

TEST_CASE("HostEngine: going away while a log is waited for") {
  VirtualFileSystem files;
  files.add("T1/a.log", {"/nowhere/a.log", "a"});  // never comes
  std::atomic<int> opens{0};
  files.onOpen([&opens](const std::filesystem::path&) { ++opens; });
  {
    Viewer viewer(files);
    CHECK_FALSE(viewer.post(logcat::OpenFiles{
        ports::FileRefs::of(ports::VOLUME_ID_HOST, {"T1/a.log"})}));
    const auto deadline = std::chrono::steady_clock::now() + 10s;
    while (opens == 0 && std::chrono::steady_clock::now() < deadline) {
      std::this_thread::sleep_for(1ms);
    }
    REQUIRE(opens == 1);
  }  // must not hang
  SUCCEED();
}

TEST_CASE("RootedCacheStore: no cache for a name that leaves its folder") {
  const TempFolder folder;
  platform::DiskCacheStore disk;
  RootedCacheStore caches(disk, folder.path() / "caches");
  CHECK(caches.open({ports::VOLUME_ID_HOST, "T1/a.log"}, "0123456789abcdef") !=
        nullptr);
  CHECK(caches.open({ports::VOLUME_ID_HOST, "../a.log"}, "0123456789abcdef") ==
        nullptr);
  CHECK(caches.open({ports::VOLUME_ID_HOST, "T1/../../a.log"},
                    "0123456789abcdef") == nullptr);
  CHECK(caches.open({ports::VOLUME_ID_HOST, "/etc/a.log"},
                    "0123456789abcdef") == nullptr);
  CHECK(caches.open({ports::VOLUME_ID_HOST, ""}, "0123456789abcdef") ==
        nullptr);
  CHECK_FALSE(std::filesystem::exists(folder.path() / ".iv_cache"));
}

}  // namespace
}  // namespace iv::host
