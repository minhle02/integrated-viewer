// Times a load and row fetches of generated logs, and checks the rows.
//
//   iv_bench [options] <folder made by scripts/log_gen.py>
//
// A quick filter change, if asked for, runs after the load and its fetches, and
// then a search, if asked for.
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

#include "FilterSets.h"
#include "RowChecker.h"
#include "iv/bridge/LocalBridge.h"
#include "iv/logcat/api/Engine.h"
#include "iv/logcat/api/RowText.h"
#include "iv/logcat/core/LogLineReconstructor.h"
#include "iv/logcat/core/TextMatcher.h"
#include "iv/logcat/engine/EngineSettings.h"
#include "iv/logcat/engine/Ports.h"
#include "iv/platform/DiskCacheStore.h"
#include "iv/platform/StdFileSystem.h"
#include "iv/platform/ThreadPool.h"
#include "iv/ports/FileRefs.h"

namespace iv::bench {
namespace {

using Clock = std::chrono::steady_clock;

constexpr const char* const USAGE =
    "usage: iv_bench [options] <folder of .log files>\n"
    "  --workers N     pool threads (default 6)\n"
    "  --buffers N     blocks in memory at once (default 7)\n"
    "  --block-size N  bytes read at a time (default 1048576)\n"
    "  --no-cache      read the files as text, without their caches\n"
    "  --fetches N     row fetches after the load (default 1000)\n"
    "  --seed N        which rows are fetched (default 1)\n"
    "  --rows N        rows per fetch, about a screen (default 60)\n"
    "  --filters NAME  none, plain, mixed or sparse (default none)\n"
    "  --quick RE      then time a quick filter on the message, case ignored\n"
    "  --quick-tag RE  the same, on the tag; these four go together\n"
    "  --quick-pid RE  the same, on the PID\n"
    "  --quick-tid RE  the same, on the TID\n"
    "  --quick-repeat N  apply the quick filter N times, with it off between,\n"
    "                  and report the fastest and the median (default 1)\n"
    "  --quick-levels N  the same, on the levels: a mask with a bit for each,\n"
    "                  1 << level, from Verbose 1 to Silent 7 (Error is 32)\n"
    "  --search RE     then time a search for this pattern\n"
    "  --search-repeat N  do the search N times, with it off between, and\n"
    "                  report the fastest and the median (default 1)\n"
    "  --scans N       then time the scans N times: the lines of each tag and\n"
    "                  PID, those of each tag and TID, the first 10,000\n"
    "                  \"Start proc\" lines, and lines that are not there\n";

// While loading, the next fetch is sent no sooner than a frame after the last.
constexpr std::chrono::milliseconds FRAME{16};
constexpr std::chrono::seconds STALLED_AFTER{60};

struct Settings {
  uint32_t workers = 6U;
  logcat::EngineSettings session;
  uint32_t fetches = 1000U;
  uint64_t seed = 1U;
  uint32_t rows = 60U;  // per fetch
  std::string filterName = "none";
  logcat::FilterSet filters;
  // The quick filter to time, if any of its options was given.
  std::optional<logcat::Predicate> quick;
  uint32_t quickRepeat = 1U;
  std::optional<logcat::TextMatch> search;
  uint32_t searchRepeat = 1U;
  uint32_t scans = 0U;  // how many times each scan is timed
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
    if (name == "--no-cache") {
      settings.session.useCache = false;
      --index;  // it takes no value
      continue;
    }
    if (name == "--filters") {
      settings.filterName = i_arguments[index + 1U];
      std::optional<logcat::FilterSet> set =
          FilterSets::named(settings.filterName);
      if (!set) {
        return std::nullopt;
      }
      settings.filters = std::move(*set);
      continue;
    }
    if (name == "--search") {
      settings.search = logcat::TextMatch{i_arguments[index + 1U], false};
      continue;
    }
    if (name == "--quick" || name == "--quick-tag" || name == "--quick-pid" ||
        name == "--quick-tid") {
      logcat::Predicate& when =
          settings.quick.emplace(settings.quick.value_or(logcat::Predicate{}));
      const logcat::TextMatch match{i_arguments[index + 1U], true};
      (name == "--quick"       ? when.message
       : name == "--quick-tag" ? when.tag
       : name == "--quick-pid" ? when.pid
                               : when.tid) = match;
      continue;
    }
    const std::optional<uint64_t> value = toNumber(i_arguments[index + 1U]);
    if (!value) {
      return std::nullopt;
    }
    if (name == "--search-repeat") {
      settings.searchRepeat = static_cast<uint32_t>(*value);
    } else if (name == "--scans") {
      settings.scans = static_cast<uint32_t>(*value);
    } else if (name == "--quick-repeat") {
      settings.quickRepeat = static_cast<uint32_t>(*value);
    } else if (name == "--quick-levels") {
      logcat::Predicate& when =
          settings.quick.emplace(settings.quick.value_or(logcat::Predicate{}));
      when.levels = static_cast<logcat::LevelMask>(*value);
    } else if (name == "--workers") {
      settings.workers = static_cast<uint32_t>(*value);
    } else if (name == "--buffers") {
      settings.session.bufferCount = static_cast<uint32_t>(*value);
    } else if (name == "--block-size") {
      settings.session.blockSize = static_cast<size_t>(*value);
    } else if (name == "--fetches") {
      settings.fetches = static_cast<uint32_t>(*value);
    } else if (name == "--seed") {
      settings.seed = *value;
    } else if (name == "--rows") {
      settings.rows = static_cast<uint32_t>(*value);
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

struct Timed {
  std::string_view name;
  uint32_t rows = 0U;  // per fetch
};

void printTimes(const Timed& i_what, std::vector<double> i_times) {
  const std::string_view name = i_what.name;
  if (i_times.empty()) {
    std::println("{}: none", name);
    return;
  }
  std::ranges::sort(i_times);
  std::println("{}: {} of {} rows, median {:.2f} ms, p99 {:.2f}, max {:.2f}",
               name, i_times.size(), i_what.rows, i_times[i_times.size() / 2U],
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
        m_engine(bridge::LocalBridge::connect(
            logcat::Ports{m_files, m_pool, nullptr, &m_caches},
            i_settings.session, [this] { m_wake.release(); })),
        m_random(i_settings.seed) {}

  // Returns false if anything is not as it should be.
  bool run() {
    bool loaded =
        post(logcat::SetLayer{logcat::LAYER_FILTERS, m_settings.filters.filters,
                              logcat::LAYER_EXTENT_ALL}) &&
        load();
    if (loaded) {
      fetchAfterLoad();
      loaded = (!m_settings.quick || quickRepeated()) &&
               (!m_settings.search || searchRepeated()) && scansRepeated();
    }
    m_engine.reset();
    m_pool.shutdown();
    return loaded && report();
  }

 private:
  bool load() {
    m_start = Clock::now();
    m_lastEvent = m_start;
    if (!post(logcat::OpenFiles{
            ports::FileRefs::of(ports::VOLUME_ID_FILES, m_paths)})) {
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

  // Applies the quick filter as many times as asked, taking it off between,
  // and keeps the time of each application.
  bool quickRepeated() {
    for (uint32_t time = 0U; time < m_settings.quickRepeat; ++time) {
      if (time > 0U) {
        m_quickTime.reset();
        if (!quick(false)) {
          return false;
        }
      }
      m_quickTime.reset();
      if (!quick(true) || !m_quickTime) {
        return false;
      }
      m_quickTimes.push_back(*m_quickTime);
    }
    return true;
  }

  // Changes the quick filter of what is loaded, or takes it off, and times how
  // long the log takes to be built again: from the request to the last block
  // checked.
  bool quick(const bool i_apply) {
    if (!m_settings.quick) {
      return false;
    }
    const logcat::Predicate& when = *m_settings.quick;
    const auto start = Clock::now();
    m_lastEvent = start;
    std::vector<logcat::Filter> filters;
    if (i_apply) {
      filters.push_back(
          logcat::Filter{0U, logcat::FILTER_KIND_POSITIVE, true, when});
    }
    if (!post(logcat::SetLayer{logcat::LAYER_QUICK, std::move(filters),
                               logcat::LAYER_EXTENT_ALL})) {
      return false;
    }
    while (!m_quickTime) {
      if (!m_wake.try_acquire_for(std::chrono::milliseconds(100))) {
        if (Clock::now() - m_lastEvent > STALLED_AFTER) {
          std::println(stderr, "iv_bench: no answer from the engine");
          return false;
        }
        continue;
      }
      m_lastEvent = Clock::now();
      for (const logcat::Event& event : m_engine->drain()) {
        const auto* const progress = std::get_if<logcat::PanelProgress>(&event);
        if (progress != nullptr && progress->panel == logcat::PANEL_LOG) {
          m_quickRows = progress->rowCount;
        } else if (const auto* const finished =
                       std::get_if<logcat::PanelFinished>(&event);
                   finished != nullptr &&
                   finished->panel == logcat::PANEL_LOG &&
                   finished->view > 0U) {
          m_quickTime = millisecondsSince(start);
        } else if (const auto* const failure =
                       std::get_if<logcat::PanelError>(&event)) {
          std::println(stderr, "iv_bench: {}", failure->error.message);
          return false;
        }
      }
    }
    return true;
  }

  // Does the search as many times as asked, taking it off between, and keeps
  // the time of each.
  bool searchRepeated() {
    for (uint32_t time = 0U; time < m_settings.searchRepeat; ++time) {
      if (time > 0U && !search(false)) {
        return false;
      }
      m_searchTime.reset();
      m_firstHits.reset();
      m_hitCount = 0U;
      if (!search(true) || !m_searchTime) {
        return false;
      }
      m_searchTimes.push_back(*m_searchTime);
    }
    return true;
  }

  // Times each scan as many times as asked.
  bool scansRepeated() {
    logcat::FindLines starts{0U, {}, 10000U};
    starts.where.tag = logcat::TextMatch{"^ActivityManager$", false};
    starts.where.message = logcat::TextMatch{"^Start proc ", false};
    // It reads the whole log, as a search below its limit does.
    logcat::FindLines none = starts;
    none.where.message = logcat::TextMatch{"^Start proc x", false};
    for (uint32_t time = 0U; time < m_settings.scans; ++time) {
      if (!scan("lines by tag and PID",
                logcat::CountLinesByTag{0U, logcat::TAG_COUNT_ID_PID}) ||
          !scan("lines by tag and TID",
                logcat::CountLinesByTag{0U, logcat::TAG_COUNT_ID_TID}) ||
          !scan("Start proc lines", starts) ||
          !scan("lines that are not there", none)) {
        return false;
      }
    }
    return true;
  }

  // Posts one scan, and prints how long its answer took.
  bool scan(const std::string_view i_name, logcat::Request i_request) {
    const auto start = Clock::now();
    if (!post(std::move(i_request))) {
      return false;
    }
    while (Clock::now() - start < STALLED_AFTER) {
      if (!m_wake.try_acquire_for(std::chrono::milliseconds(100))) {
        continue;
      }
      for (const logcat::Event& event : m_engine->drain()) {
        const auto* const done = std::get_if<logcat::ScanDone>(&event);
        if (done == nullptr) {
          continue;
        }
        if (done->error) {
          std::println(stderr, "iv_bench: {}", done->error->message);
          return false;
        }
        uint64_t pairs = 0U;
        for (const logcat::TagCount& tag : done->tags) {
          pairs += tag.ids.size();
        }
        std::println("{}: {:.0f} ms, tags: {}, pairs: {}, rows: {}, cut: {}",
                     i_name, millisecondsSince(start), done->tags.size(), pairs,
                     done->rows.size(), done->cut);
        return true;
      }
    }
    std::println(stderr, "iv_bench: no answer from the engine");
    return false;
  }

  // Searches what is loaded, fetching the first screen of hits as soon as there
  // is one, and checks those rows. Or takes the search off, and waits for the
  // panel to say so.
  bool search(const bool i_apply) {
    auto matcher =
        logcat::TextMatcher::create(std::span(&*m_settings.search, 1U));
    const auto start = Clock::now();
    m_lastEvent = start;
    // The views of the search panel before this one are finished.
    const uint64_t before = m_searchView;
    std::vector<logcat::Filter> filters;
    if (i_apply) {
      logcat::Predicate when;
      when.line = m_settings.search;
      filters.push_back(
          logcat::Filter{0U, logcat::FILTER_KIND_POSITIVE, true, when});
    }
    if (!post(logcat::SetLayer{logcat::LAYER_SEARCH, std::move(filters),
                               logcat::LAYER_EXTENT_ALL}) ||
        !matcher) {
      return false;
    }
    bool asked = false;
    bool answered = false;
    bool finishedNow = false;
    while (!finishedNow || (i_apply && m_hitCount > 0U && !answered)) {
      if (!m_wake.try_acquire_for(std::chrono::milliseconds(100))) {
        if (Clock::now() - m_lastEvent > STALLED_AFTER) {
          std::println(stderr, "iv_bench: no answer from the engine");
          return false;
        }
        continue;
      }
      m_lastEvent = Clock::now();
      for (const logcat::Event& event : m_engine->drain()) {
        // The search is the panel's view after the load's first.
        const auto* const progress = std::get_if<logcat::PanelProgress>(&event);
        if (progress != nullptr && progress->panel == logcat::PANEL_SEARCH &&
            progress->view > before) {
          m_hitCount = progress->rowCount;
        } else if (const auto* const finished =
                       std::get_if<logcat::PanelFinished>(&event);
                   finished != nullptr &&
                   finished->panel == logcat::PANEL_SEARCH &&
                   finished->view > before) {
          finishedNow = true;
          m_searchView = finished->view;
          if (i_apply) {
            m_searchTime = millisecondsSince(start);
          }
        } else if (const auto* const found =
                       std::get_if<logcat::RowsReady>(&event);
                   found != nullptr && found->panel == logcat::PANEL_SEARCH &&
                   i_apply) {
          answered = true;
          if (!found->rows.empty()) {
            m_firstHits = millisecondsSince(start);
          }
          check(found->rows, *matcher);
        } else if (const auto* const failure =
                       std::get_if<logcat::PanelError>(&event)) {
          std::println(stderr, "iv_bench: {}", failure->error.message);
          return false;
        }
      }
      if (i_apply && m_hitCount > 0U && !asked) {
        asked = post(logcat::FetchRows{uint64_t{0}, m_settings.rows, 0U,
                                       logcat::PANEL_SEARCH});
        if (!asked) {
          return false;
        }
      }
    }
    return true;
  }

  // A hit must be a right row whose line holds the pattern.
  void check(const std::vector<logcat::Row>& i_rows,
             const logcat::TextMatcher& i_pattern) {
    m_checkedRows += i_rows.size();
    m_wrongRows += static_cast<uint64_t>(
        std::ranges::count_if(i_rows, [&i_pattern](const logcat::Row& i_row) {
          // The search matches the search line.
          std::string shown;
          logcat::LogLineReconstructor::build(logcat::RowText::logLine(i_row),
                                              shown);
          return !RowChecker::isRight(i_row) || !i_pattern.matchesAny(shown);
        }));
  }

  // Asks for a screen of rows at a random row, or now and then at a line.
  void fetchSomewhere() {
    logcat::FetchRows request{uint64_t{0}, m_settings.rows};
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
    for (const logcat::Event& event : m_engine->drain()) {
      if (const auto* const progress =
              std::get_if<logcat::LoadProgress>(&event)) {
        m_lineCount = progress->lineCount;
      } else if (const auto* const rows =
                     std::get_if<logcat::PanelProgress>(&event)) {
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
    const auto posted = m_engine->post(std::move(i_request));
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
    std::println("filters: {}", m_settings.filterName);
    std::println("lines: {}", m_lineCount);
    std::println("rows: {} ({:.2f}% of lines)", m_rowCount,
                 100.0 * static_cast<double>(m_rowCount) /
                     static_cast<double>(std::max<uint64_t>(m_lineCount, 1U)));
    if (m_firstRows) {
      std::println("first rows: {:.1f} ms", *m_firstRows);
    } else {
      std::println("first rows: none");
    }
    const double seconds = m_loadTime.value_or(0.0) / 1000.0;
    std::println("load: {:.2f} s, {:.2f} GB/s", seconds, gigabytes / seconds);
    printTimes({"fetches during the load", m_settings.rows}, m_duringLoad);
    printTimes({"fetches after the load", m_settings.rows}, m_afterLoad);
    if (!m_quickTimes.empty()) {
      std::vector<double> sorted = m_quickTimes;
      std::ranges::sort(sorted);
      std::println("quick filter: {:.2f} ms, rows: {}", sorted.front(),
                   m_quickRows);
      if (sorted.size() > 1U) {
        std::println(
            "quick filter, {} times: fastest {:.2f} ms, median {:.2f} "
            "ms, slowest {:.2f} ms",
            sorted.size(), sorted.front(), sorted[sorted.size() / 2U],
            sorted.back());
      }
    }
    if (m_searchTime) {
      std::println("search: {:.2f} s, hits: {}", *m_searchTime / 1000.0,
                   m_hitCount);
      if (m_firstHits) {
        std::println("first hits: {:.1f} ms", *m_firstHits);
      }
      if (m_searchTimes.size() > 1U) {
        std::vector<double> sorted = m_searchTimes;
        std::ranges::sort(sorted);
        std::println(
            "search, {} times: fastest {:.0f} ms, median {:.0f} ms, "
            "slowest {:.0f} ms",
            sorted.size(), sorted.front(), sorted[sorted.size() / 2U],
            sorted.back());
      }
    }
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
    // Filters hide rows, and the generator does not know which.
    const bool match =
        expected["files"] == m_paths.size() &&
        expected["lines"] == m_lineCount &&
        (!m_settings.filters.filters.empty() || expected["rows"] == m_rowCount);
    std::println("counts: {} the generator's", match ? "match" : "DIFFER from");
    return match;
  }

  const Settings& m_settings;
  std::vector<std::filesystem::path> m_paths;
  platform::StdFileSystem m_files;
  platform::DiskCacheStore m_caches;
  platform::ThreadPool m_pool;
  std::counting_semaphore<> m_wake{0};
  std::unique_ptr<logcat::Engine> m_engine;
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
  std::optional<double> m_firstHits;  // milliseconds from the search
  std::optional<double> m_searchTime;
  std::vector<double> m_searchTimes;  // of each search
  uint64_t m_searchView = 0U;         // the newest view of the search panel
  std::optional<double> m_quickTime;  // milliseconds
  std::vector<double> m_quickTimes;   // of each application
  uint64_t m_quickRows = 0U;
  uint64_t m_hitCount = 0U;
  std::vector<double> m_duringLoad;  // milliseconds per fetch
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
