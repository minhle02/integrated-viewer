// Times a load and row fetches of generated logs, and checks the rows.
//
//   iv_bench [options] <folder made by scripts/log_gen.py>
//
// For a load from the disk, first drop the files from the cache with
// scripts/evict_cache.py. Peak memory is measured from outside, on macOS with
// /usr/bin/time -l.

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <optional>
#include <print>
#include <random>
#include <semaphore>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <variant>
#include <vector>

#include "RowChecker.h"
#include "iv/logcat/engine/InputManager.h"
#include "iv/logcat/engine/LooperThread.h"
#include "iv/logcat/engine/Session.h"
#include "iv/platform/StdFileSystem.h"
#include "iv/platform/ThreadPool.h"

namespace iv::bench {
namespace {

using Clock = std::chrono::steady_clock;

constexpr const char* const USAGE =
    "usage: iv_bench [options] <folder of .log files>\n"
    "  --workers N     pool threads (default 4)\n"
    "  --buffers N     blocks in memory at once (default 5)\n"
    "  --block-size N  bytes read at a time (default 4194304)\n"
    "  --fetches N     row fetches after the load (default 1000)\n"
    "  --seed N        which rows are fetched (default 1)\n";

// About one screen.
constexpr uint32_t FETCH_ROWS = 60U;
// While loading, the next fetch is sent no sooner than a frame after the last.
constexpr std::chrono::milliseconds FRAME{16};
constexpr std::chrono::seconds STALLED_AFTER{60};

struct Settings {
  uint32_t workers = 4U;
  logcat::SessionSettings session;
  uint32_t fetches = 1000U;
  uint64_t seed = 1U;
  std::filesystem::path folder;
};

// All of i_text as a number above 0, or nothing.
std::optional<uint64_t> toNumber(const std::string_view i_text) {
  uint64_t value = 0U;
  const char* const begin = std::to_address(i_text.begin());
  const char* const end = std::to_address(i_text.end());
  const auto [stop, error] = std::from_chars(begin, end, value);
  if (error != std::errc{} || stop != end || value == 0U) {
    return std::nullopt;
  }
  return value;
}

std::optional<Settings> parse(const std::span<const char* const> i_arguments) {
  Settings settings;
  size_t index = 0U;
  for (; index + 1U < i_arguments.size(); index += 2U) {
    const std::string_view name = i_arguments[index];
    const std::optional<uint64_t> value = toNumber(i_arguments[index + 1U]);
    if (!value) {
      return std::nullopt;
    }
    if (name == "--workers") {
      settings.workers = static_cast<uint32_t>(*value);
    } else if (name == "--buffers") {
      settings.session.bufferCount = static_cast<uint32_t>(*value);
    } else if (name == "--block-size") {
      settings.session.blockSize = static_cast<size_t>(*value);
    } else if (name == "--fetches") {
      settings.fetches = static_cast<uint32_t>(*value);
    } else if (name == "--seed") {
      settings.seed = *value;
    } else {
      return std::nullopt;
    }
  }
  if (index + 1U != i_arguments.size()) {
    return std::nullopt;
  }
  settings.folder = i_arguments[index];
  return settings;
}

// The .log files of a folder, in name order.
std::vector<std::filesystem::path> logsIn(
    const std::filesystem::path& i_folder) {
  std::vector<std::filesystem::path> paths;
  for (const auto& entry : std::filesystem::directory_iterator(i_folder)) {
    if (entry.path().extension() == ".log") {
      paths.push_back(entry.path());
    }
  }
  std::ranges::sort(paths);
  return paths;
}

double millisecondsSince(const Clock::time_point i_start) {
  return std::chrono::duration<double, std::milli>(Clock::now() - i_start)
      .count();
}

void printTimes(const std::string_view i_name, std::vector<double> i_times) {
  if (i_times.empty()) {
    std::println("{}: none", i_name);
    return;
  }
  std::ranges::sort(i_times);
  std::println("{}: {} of {} rows, median {:.2f} ms, p99 {:.2f}, max {:.2f}",
               i_name, i_times.size(), FETCH_ROWS, i_times[i_times.size() / 2U],
               i_times[i_times.size() * 99U / 100U], i_times.back());
}

// One load and the fetches made of it, as an app would drive the engine.
class LoadRun {
 public:
  LoadRun(const Settings& i_settings,
          std::vector<std::filesystem::path> i_paths)
      : m_settings(i_settings),
        m_paths(std::move(i_paths)),
        m_pool(i_settings.workers),
        m_looper(std::make_shared<logcat::Looper>()),
        m_session(logcat::Ports{m_files, m_pool}, m_looper, i_settings.session,
                  [this] { m_wake.release(); }),
        m_input(*m_looper),
        m_thread(*m_looper, m_session),
        m_random(i_settings.seed) {}

  // Returns false if anything is not as it should be.
  bool run() {
    m_thread.start();
    const bool loaded = load();
    if (loaded) {
      fetchAfterLoad();
    }
    m_thread.shutdown();
    m_pool.shutdown();
    return loaded && report();
  }

 private:
  bool load() {
    m_start = Clock::now();
    m_lastEvent = m_start;
    if (!post(logcat::OpenFiles{m_paths})) {
      return false;
    }
    while (!m_loadTime) {
      if (!handleEvents(std::chrono::milliseconds(1))) {
        return false;
      }
      // Fetch while loading, as a user who scrolls would.
      if (m_firstRows && !m_loadTime && !m_fetchSent &&
          Clock::now() - m_lastFetch >= FRAME) {
        fetchSomewhere();
      }
    }
    // The last fetch of the load may still be on its way.
    return waitForFetch();
  }

  void fetchAfterLoad() {
    for (uint32_t number = 0U; number < m_settings.fetches; ++number) {
      fetchSomewhere();
      if (!waitForFetch()) {
        return;
      }
    }
  }

  // Asks for a screen of rows at a random row, or now and then at a line.
  void fetchSomewhere() {
    logcat::FetchRows request{uint64_t{0}, FETCH_ROWS};
    if (m_loadTime && m_random() % 10U == 0U && m_lineCount > 0U) {
      const auto file = static_cast<uint32_t>(m_random() % m_paths.size());
      request.start = logcat::LineId{
          file, m_random() % (m_lineCount / m_paths.size() + 1U)};
    } else if (m_rowCount > 0U && m_firstRows) {
      request.start = uint64_t{m_random() % m_rowCount};
    }
    m_asked = request;
    m_askedDuringLoad = !m_loadTime;
    m_lastFetch = Clock::now();
    m_fetchSent = post(request);
  }

  bool waitForFetch() {
    while (m_fetchSent) {
      if (!handleEvents(std::chrono::milliseconds(100))) {
        return false;
      }
    }
    return true;
  }

  // Waits a little for events and takes them. Returns false once nothing more
  // can be expected: the load stopped, or the engine has gone quiet.
  bool handleEvents(const std::chrono::milliseconds i_wait) {
    if (!m_wake.try_acquire_for(i_wait)) {
      const bool waiting = !m_loadTime || m_fetchSent;
      if (waiting && Clock::now() - m_lastEvent > STALLED_AFTER) {
        std::println(stderr, "iv_bench: no answer from the engine");
        return false;
      }
      return true;
    }
    m_lastEvent = Clock::now();
    for (const logcat::Event& event : m_session.drain()) {
      if (const auto* const progress =
              std::get_if<logcat::LoadProgress>(&event)) {
        m_lineCount = progress->lineCount;
      } else if (const auto* const rows =
                     std::get_if<logcat::RowCountChanged>(&event)) {
        m_rowCount = rows->rowCount;
        // The first rows are asked for as soon as there are any.
        if (m_rowCount > 0U && !m_firstRows && !m_fetchSent) {
          fetchSomewhere();
        }
      } else if (std::holds_alternative<logcat::LoadFinished>(event)) {
        m_loadTime = millisecondsSince(m_start);
      } else if (const auto* const ready =
                     std::get_if<logcat::RowsReady>(&event)) {
        take(*ready);
      } else if (const auto* const failure =
                     std::get_if<logcat::EngineError>(&event)) {
        std::println(stderr, "iv_bench: {}", failure->error.message);
        ++m_errorCount;
        if (!failure->fileIndex) {
          return false;
        }
      }
    }
    return true;
  }

  void take(const logcat::RowsReady& i_ready) {
    const double time = millisecondsSince(m_lastFetch);
    m_fetchSent = false;
    if (!m_firstRows) {
      m_firstRows = millisecondsSince(m_start);
    } else if (m_askedDuringLoad) {
      m_duringLoad.push_back(time);
    } else {
      m_afterLoad.push_back(time);
    }

    m_checkedRows += i_ready.rows.size();
    m_wrongRows += static_cast<uint64_t>(std::ranges::count_if(
        i_ready.rows,
        [](const logcat::Row& i_row) { return !RowChecker::isRight(i_row); }));
    // A fetch by line must start at that line, or the next one shown.
    const auto* const line = std::get_if<logcat::LineId>(&m_asked.start);
    if (line != nullptr && i_ready.anchorRow &&
        (i_ready.rows.empty() ||
         i_ready.rows.front().id.segment < line->segment ||
         (i_ready.rows.front().id.segment == line->segment &&
          i_ready.rows.front().id.line < line->line))) {
      ++m_wrongRows;
    }
  }

  bool post(logcat::Request i_request) {
    const auto posted = m_input.post(std::move(i_request));
    if (!posted) {
      std::println(stderr, "iv_bench: {}", posted.error().error.message);
    }
    return posted.has_value();
  }

  // Prints the results. Returns false if a count or a row is wrong.
  bool report() const {
    uint64_t byteCount = 0U;
    for (const std::filesystem::path& path : m_paths) {
      byteCount += std::filesystem::file_size(path);
    }
    const double gigabytes = static_cast<double>(byteCount) / 1e9;
    std::println("files: {}, {:.2f} GB", m_paths.size(), gigabytes);
    std::println("workers: {}, buffers: {}, block size: {}", m_settings.workers,
                 m_settings.session.bufferCount, m_settings.session.blockSize);
    std::println("lines: {}", m_lineCount);
    std::println("rows: {}", m_rowCount);
    std::println("first rows: {:.1f} ms", m_firstRows.value_or(0.0));
    const double seconds = m_loadTime.value_or(0.0) / 1000.0;
    std::println("load: {:.2f} s, {:.2f} GB/s", seconds, gigabytes / seconds);
    printTimes("fetches during the load", m_duringLoad);
    printTimes("fetches after the load", m_afterLoad);
    std::println("rows checked: {}, wrong: {}", m_checkedRows, m_wrongRows);

    const bool countsMatch = checkTotals();
    return countsMatch && m_wrongRows == 0U && m_errorCount == 0U;
  }

  // Compares the counts with the generator's, if the folder has them.
  bool checkTotals() const {
    std::ifstream totals(m_settings.folder / "totals.txt");
    std::map<std::string, uint64_t> expected;
    std::string name;
    uint64_t value = 0U;
    while (totals >> name >> value) {
      expected[name] = value;
    }
    if (expected.empty()) {
      std::println("counts: no totals.txt to compare with");
      return true;
    }
    const bool match = expected["files"] == m_paths.size() &&
                       expected["lines"] == m_lineCount &&
                       expected["rows"] == m_rowCount;
    std::println("counts: {} the generator's", match ? "match" : "DIFFER from");
    return match;
  }

  const Settings& m_settings;
  std::vector<std::filesystem::path> m_paths;
  platform::StdFileSystem m_files;
  platform::ThreadPool m_pool;
  std::counting_semaphore<> m_wake{0};
  std::shared_ptr<logcat::Looper> m_looper;
  logcat::Session m_session;
  logcat::InputManager m_input;
  logcat::LooperThread m_thread;
  std::mt19937_64 m_random;

  Clock::time_point m_start;
  Clock::time_point m_lastEvent;
  Clock::time_point m_lastFetch;
  bool m_askedDuringLoad = false;
  logcat::FetchRows m_asked;
  bool m_fetchSent = false;
  uint64_t m_lineCount = 0U;
  uint64_t m_rowCount = 0U;
  std::optional<double> m_firstRows;  // milliseconds from the start
  std::optional<double> m_loadTime;   // milliseconds
  std::vector<double> m_duringLoad;   // milliseconds per fetch
  std::vector<double> m_afterLoad;
  uint64_t m_checkedRows = 0U;
  uint64_t m_wrongRows = 0U;
  uint64_t m_errorCount = 0U;
};

int32_t run(const Settings& i_settings) {
  std::vector<std::filesystem::path> paths = logsIn(i_settings.folder);
  if (paths.empty()) {
    std::println(stderr, "iv_bench: no .log files in {}",
                 i_settings.folder.string());
    return EXIT_FAILURE;
  }
  LoadRun load(i_settings, std::move(paths));
  return load.run() ? EXIT_SUCCESS : EXIT_FAILURE;
}

}  // namespace
}  // namespace iv::bench

// `int` appears only because the language requires it for main().
int main(const int argc, const char* const argv[]) {
  // Nothing may escape main(). fputs is used because it cannot throw.
  try {
    const auto settings = iv::bench::parse({argv + 1, argv + argc});
    if (!settings) {
      std::fputs(iv::bench::USAGE, stderr);
      return EXIT_FAILURE;
    }
    return iv::bench::run(*settings);
  } catch (const std::exception& error) {
    std::fputs("iv_bench: ", stderr);
    std::fputs(error.what(), stderr);
    std::fputs("\n", stderr);
  } catch (...) {
    std::fputs("iv_bench: unknown error\n", stderr);
  }
  return EXIT_FAILURE;
}
