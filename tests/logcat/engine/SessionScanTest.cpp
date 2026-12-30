// The scans of a session: questions about all lines of a log.

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstdint>
#include <format>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "FakeGrowingFiles.h"
#include "MemoryCacheStore.h"
#include "SessionHarness.h"
#include "iv/logcat/api/RowText.h"
#include "support/Required.h"

namespace iv::logcat {
namespace {

// The lines of each tag and ID.
using Counts = std::map<std::pair<std::string, uint32_t>, uint64_t>;

// A log of a few tags and processes, and lines that are not logcat, with what
// a scan must find in it.
struct MixedLog {
  std::string content;
  Counts pids;
  Counts tids;
  std::vector<uint64_t> starts;  // the lines of "Start proc"
  uint64_t lineCount = 0U;
};

// Lines from the value of the shift on.
struct LogShape {
  uint32_t lineCount = 0U;
  uint32_t shift = 0U;
};

MixedLog mixedLog(const LogShape& i_shape) {
  MixedLog log;
  for (uint32_t line = 0U; line < i_shape.lineCount; ++line) {
    const uint32_t value = line + i_shape.shift;
    ++log.lineCount;
    if (line % 11U == 3U) {
      // Not logcat, though it says so.
      log.content += "ActivityManager: Start proc 1:none\n";
      continue;
    }
    const std::string tag = value % 3U == 0U ? "ActivityManager"
                            : value % 3U == 1U
                                ? "Wifi"
                                : std::format("Tag{}", value % 5U);
    const uint32_t pid = 100U + value % 4U;
    const uint32_t tid = 9000U + value % 7U;
    const bool start = value % 9U == 0U;
    const std::string message =
        start ? std::format("Start proc {}:com.app{}/u0a1", 500U + line, line)
              : std::format("line {}", line);
    log.content += std::format("11-29 09:21:04.103 {:5} {:5} I {:8}: {}\n", pid,
                               tid, tag, message);
    ++log.pids[{tag, pid}];
    ++log.tids[{tag, tid}];
    if (start) {
      log.starts.push_back(line);
    }
  }
  return log;
}

Counts countsOf(const ScanDone& i_done) {
  Counts counts;
  for (const TagCount& tag : i_done.tags) {
    REQUIRE(tag.ids.size() == tag.idLines.size());
    uint64_t sum = 0U;
    for (size_t index = 0U; index < tag.ids.size(); ++index) {
      counts[{tag.tag, tag.ids[index]}] += tag.idLines[index];
      sum += tag.idLines[index];
    }
    CHECK(sum == tag.lines);
    CHECK(std::ranges::is_sorted(tag.idLines, std::greater<>{}));
  }
  CHECK(
      std::ranges::is_sorted(i_done.tags, std::greater<>{}, &TagCount::lines));
  return counts;
}

std::vector<ScanDone> scansOf(const std::vector<Event>& i_events) {
  std::vector<ScanDone> scans;
  for (const Event& event : i_events) {
    if (const auto* const done = std::get_if<ScanDone>(&event)) {
      scans.push_back(*done);
    }
  }
  return scans;
}

FindLines startProcs(const uint64_t i_ticket, const uint32_t i_limit) {
  FindLines find{i_ticket, {}, i_limit};
  find.where.tag = TextMatch{"^ActivityManager$", false};
  find.where.message = TextMatch{"^Start proc ", false};
  return find;
}

// The numbers of the lines found, among those of all files.
std::vector<uint64_t> linesOf(const ScanDone& i_done) {
  std::vector<uint64_t> lines;
  lines.reserve(i_done.rows.size());
  for (const Row& row : i_done.rows) {
    lines.push_back(row.lineNumber);
  }
  return lines;
}

// Two files of a mixed log, loaded as text or from a cache that is there.
class Loaded {
 public:
  explicit Loaded(const bool i_cached)
      : m_first(mixedLog({200U, 0U})), m_second(mixedLog({90U, 1U})) {
    m_files.add("first", m_first.content);
    m_files.add("second", m_second.content);
    if (i_cached) {
      SessionHarness building(m_files, m_executor, &m_caches);
      building.open({"first", "second"});
      building.runToEnd();
    }
    m_harness.emplace(m_files, m_executor, i_cached ? &m_caches : nullptr);
    m_harness->open({"first", "second"});
  }

  SessionHarness& harness() { return testsupport::Required::of(m_harness); }

  Counts counts(const TagCountId i_id) const {
    const bool pid = i_id == TAG_COUNT_ID_PID;
    Counts all = pid ? m_first.pids : m_first.tids;
    for (const auto& [key, lines] : pid ? m_second.pids : m_second.tids) {
      all[key] += lines;
    }
    return all;
  }

  std::vector<uint64_t> starts() const {
    std::vector<uint64_t> lines = m_first.starts;
    for (const uint64_t line : m_second.starts) {
      lines.push_back(m_first.lineCount + line);
    }
    return lines;
  }

  uint64_t lineCount() const { return m_first.lineCount + m_second.lineCount; }

  MemoryFileSystem& files() { return m_files; }

 private:
  MixedLog m_first;
  MixedLog m_second;
  MemoryFileSystem m_files;
  MemoryCacheStore m_caches;
  ManualExecutor m_executor;
  std::optional<SessionHarness> m_harness;
};

TEST_CASE("Scan: counts and lines are the same on text and on a cache") {
  Loaded log(GENERATE(false, true));
  SessionHarness& harness = log.harness();
  harness.runToEnd();
  // What the filters hide counts as well.
  harness.setFilters(hidingMessage("line"));
  harness.runToEnd();

  harness.postUnchecked(CountLinesByTag{1U, TAG_COUNT_ID_PID});
  harness.postUnchecked(CountLinesByTag{2U, TAG_COUNT_ID_TID});
  harness.postUnchecked(startProcs(3U, 10000U));
  harness.runToEnd();

  const std::vector<ScanDone> scans = scansOf(harness.events());
  REQUIRE(scans.size() == 3U);
  for (uint32_t index = 0U; index < 3U; ++index) {
    CHECK(scans[index].run == 1U);
    CHECK(scans[index].ticket == index + 1U);
    CHECK(scans[index].lineCount == log.lineCount());
    CHECK_FALSE(scans[index].cut);
    CHECK_FALSE(scans[index].error.has_value());
  }
  CHECK(countsOf(scans[0]) == log.counts(TAG_COUNT_ID_PID));
  CHECK(countsOf(scans[1]) == log.counts(TAG_COUNT_ID_TID));
  CHECK(scans[2].tags.empty());
  CHECK(linesOf(scans[2]) == log.starts());
  for (const Row& row : scans[2].rows) {
    CHECK(RowText::of(row, row.tag) == "ActivityManager");
    CHECK(RowText::of(row, row.message).starts_with("Start proc "));
    CHECK(RowText::time(row) == "11-29 09:21:04.103");
  }
}

TEST_CASE("Scan: a search for lines stops at its limit, and says so") {
  Loaded log(GENERATE(false, true));
  SessionHarness& harness = log.harness();
  harness.runToEnd();
  const std::vector<uint64_t> all = log.starts();
  const auto count = static_cast<uint32_t>(all.size());

  harness.postUnchecked(startProcs(1U, 5U));
  harness.postUnchecked(startProcs(2U, count));
  harness.postUnchecked(startProcs(3U, count - 1U));
  harness.runToEnd();

  const std::vector<ScanDone> scans = scansOf(harness.events());
  REQUIRE(scans.size() == 3U);
  CHECK(linesOf(scans[0]) ==
        std::vector<uint64_t>(all.begin(), all.begin() + 5));
  CHECK(scans[0].cut);
  CHECK(linesOf(scans[1]) == all);
  CHECK_FALSE(scans[1].cut);
  CHECK(scans[2].rows.size() == count - 1U);
  CHECK(scans[2].cut);
}

TEST_CASE("Scan: a search for levels passes over blocks without them") {
  Loaded log(GENERATE(false, true));
  SessionHarness& harness = log.harness();
  harness.runToEnd();
  FindLines errors{1U, {}, 100U};
  errors.where.levels = 1U << LOG_LEVEL_ERROR;
  FindLines infos{2U, {}, 100U};
  infos.where.levels = 1U << LOG_LEVEL_INFO;
  infos.where.pid = TextMatch{"^101$", false};

  harness.postUnchecked(errors);
  harness.postUnchecked(infos);
  harness.runToEnd();

  const std::vector<ScanDone> scans = scansOf(harness.events());
  REQUIRE(scans.size() == 2U);
  CHECK(scans[0].rows.empty());
  CHECK_FALSE(scans[1].rows.empty());
  CHECK(std::ranges::all_of(scans[1].rows, [](const Row& i_row) {
    return RowText::of(i_row, i_row.pid) == "101";
  }));
}

TEST_CASE("Scan: one during a load covers what is loaded, and the load ends") {
  Loaded log(GENERATE(false, true));
  SessionHarness& harness = log.harness();
  while (outcomeOf(harness.events(), 1U).progress.size() < 2U) {
    REQUIRE(harness.step(oldest));
  }
  const uint64_t loaded =
      outcomeOf(harness.events(), 1U).progress.back().lineCount;

  harness.postUnchecked(CountLinesByTag{1U, TAG_COUNT_ID_PID});
  harness.runToEnd();

  const std::vector<ScanDone> scans = scansOf(harness.events());
  REQUIRE(scans.size() == 1U);
  CHECK(scans[0].lineCount == loaded);
  CHECK(loaded < log.lineCount());
  const Outcome outcome = outcomeOf(harness.events(), 1U);
  CHECK(outcome.finishedCount == 1U);
  CHECK(outcome.progress.back().lineCount == log.lineCount());
}

TEST_CASE("Scan: a load that replaces the log answers its scans first") {
  Loaded log(false);
  SessionHarness& harness = log.harness();
  harness.runToEnd();
  harness.postUnchecked(CountLinesByTag{1U, TAG_COUNT_ID_PID});
  harness.postUnchecked(startProcs(2U, 10U));
  REQUIRE(harness.step(oldest));  // under way

  harness.open({"second"});
  harness.runToEnd();
  harness.postUnchecked(CountLinesByTag{3U, TAG_COUNT_ID_PID});
  harness.runToEnd();
  harness.close();
  harness.postUnchecked(CountLinesByTag{4U, TAG_COUNT_ID_PID});

  const std::vector<ScanDone> scans = scansOf(harness.events());
  REQUIRE(scans.size() == 4U);
  for (const size_t index : {0U, 1U, 3U}) {
    CHECK(scans[index].ticket == index + 1U);
    CHECK(testsupport::Required::of(scans[index].error).code ==
          base::ERROR_CODE_NOT_FOUND);
  }
  CHECK_FALSE(scans[2].error.has_value());
  CHECK(scans[2].run == 2U);
  CHECK(scans[2].lineCount == 90U);
}

TEST_CASE("Scan: a file that is gone fails it, and the next one runs") {
  const std::string content = makeLog("log", 100U).content;
  ThrowingFileSystem files(content);
  ManualExecutor executor;
  SessionHarness harness(files, executor);
  harness.open({"a"});
  harness.runToEnd();
  // The lines after 1000 bytes threw, so only those before are there.
  harness.postUnchecked(CountLinesByTag{1U, TAG_COUNT_ID_PID});
  harness.runToEnd();
  FindLines wrong{2U, {}, 10U};
  wrong.where.tag = TextMatch{"(", false};
  harness.postUnchecked(wrong);
  harness.postUnchecked(CountLinesByTag{3U, TAG_COUNT_ID_TID});
  harness.runToEnd();

  const std::vector<ScanDone> scans = scansOf(harness.events());
  REQUIRE(scans.size() == 3U);
  CHECK_FALSE(scans[0].error.has_value());
  CHECK(scans[1].error.has_value());
  CHECK_FALSE(scans[2].error.has_value());
  CHECK(scans[2].lineCount == scans[0].lineCount);
}

TEST_CASE("Scan: too many pairs leave out those with the fewest lines") {
  std::string content;
  for (uint32_t line = 0U; line < 50010U; ++line) {
    content += std::format("11-29 09:21:04.103 {:5} 1 I Many: m\n", line + 1U);
  }
  content += "11-29 09:21:04.103 7 1 I Many: m\n";
  MemoryFileSystem files;
  files.add("many", content);
  ManualExecutor executor;
  SessionHarness harness(files, executor, nullptr,
                         EngineSettings{1U << 20U, 3U});
  harness.open({"many"});
  harness.runToEnd();
  harness.postUnchecked(CountLinesByTag{1U, TAG_COUNT_ID_PID});
  harness.runToEnd();

  const std::vector<ScanDone> scans = scansOf(harness.events());
  REQUIRE(scans.size() == 1U);
  CHECK(scans[0].cut);
  REQUIRE(scans[0].tags.size() == 1U);
  CHECK(scans[0].tags[0].lines == 50011U);
  CHECK(scans[0].tags[0].ids.size() == 50000U);
  CHECK(scans[0].tags[0].ids[0] == 7U);
  CHECK(scans[0].tags[0].idLines[0] == 2U);
}

TEST_CASE("Scan: a stream that grows is covered as far as it went") {
  FakeGrowingFiles captures;
  ManualExecutor executor;
  auto looper = std::make_shared<Looper>();
  Session session(Ports{captures, executor, &captures, nullptr}, looper,
                  SETTINGS, [] {});
  std::vector<Event> events;
  const auto run = [&] {
    while (true) {
      while (looper->loopOnce(session)) {
        std::ranges::move(session.drain(), std::back_inserter(events));
      }
      if (executor.waitingCount() == 0U) {
        return;
      }
      executor.run(0U);
    }
  };
  looper->post(Request{OpenFiles{{captures.add("logcat-1.log")}}});
  const MixedLog first = mixedLog({50U, 0U});
  captures.send(first.content);
  run();
  looper->post(Request{CountLinesByTag{1U, TAG_COUNT_ID_PID}});
  run();
  captures.send(mixedLog({40U, 0U}).content);
  run();
  looper->post(Request{CountLinesByTag{2U, TAG_COUNT_ID_PID}});
  run();

  const std::vector<ScanDone> scans = scansOf(events);
  REQUIRE(scans.size() == 2U);
  CHECK(scans[0].lineCount == 50U);
  CHECK(countsOf(scans[0]) == first.pids);
  CHECK(scans[1].lineCount == 90U);
}

}  // namespace
}  // namespace iv::logcat
