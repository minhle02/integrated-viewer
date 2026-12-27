#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <format>
#include <string>
#include <thread>
#include <vector>

#include "../MemoryCacheStore.h"
#include "../SessionHarness.h"
#include "BlockRereader.h"
#include "RunTasks.h"
#include "cache/CacheCheck.h"
#include "cache/Journal.h"

namespace iv::logcat {
namespace {

// The fields of the rows of the log, which a cache keeps, but not its spacing.
std::vector<std::string> fieldsOf(const std::vector<Row>& i_rows) {
  std::vector<std::string> fields;
  for (const Row& row : i_rows) {
    const LogLine line = RowText::logLine(row);
    fields.push_back(std::format("{}:{}|{}|{}|{}|{}|{}|{}|{}", row.id.segment,
                                 row.id.line, line.date, line.clockTime,
                                 line.pid, line.tid, line.levelText, line.tag,
                                 line.message));
  }
  return fields;
}

// The last RowsReady of the log of a run.
const RowsReady& lastRows(const std::vector<Event>& i_events) {
  const RowsReady* found = nullptr;
  for (const Event& event : i_events) {
    if (const auto* const ready = std::get_if<RowsReady>(&event)) {
      if (ready->panel == PANEL_LOG) {
        found = ready;
      }
    }
  }
  REQUIRE(found != nullptr);
  return *found;
}

// What the run said of the caches.
std::vector<CacheState> statesOf(const std::vector<Event>& i_events,
                                 const uint64_t i_run) {
  const CacheChecked* found = nullptr;
  for (const Event& event : i_events) {
    if (const auto* const checked = std::get_if<CacheChecked>(&event);
        checked != nullptr && checked->run == i_run) {
      found = checked;
      break;
    }
  }
  INFO("no CacheChecked");
  REQUIRE(found != nullptr);
  return found->files;
}

// Opens the files, loads them, and gives the fields of every row.
std::vector<std::string> load(
    SessionHarness& o_harness,
    const std::vector<std::filesystem::path>& i_paths) {
  o_harness.open(i_paths);
  o_harness.runToEnd();
  o_harness.fetch(FetchRows{uint64_t{0}, 10000U});
  o_harness.runToEnd();
  return fieldsOf(lastRows(o_harness.events()).rows);
}

// The records of a journal.
JournalRead journalOf(const std::string& i_text) {
  MemoryByteSource source(i_text);
  JournalRead read;
  REQUIRE(Journal::read(source, read).has_value());
  return read;
}

constexpr std::array<CacheState, 3U> ALL_SEALED = {
    CACHE_STATE_SEALED, CACHE_STATE_SEALED, CACHE_STATE_SEALED};

TEST_CASE("Cache: a load builds the caches, and the next reads them") {
  ThreeFiles data;
  MemoryCacheStore caches;
  ManualExecutor executor;
  SessionHarness building(data.files(), executor, &caches);
  const std::vector<std::string> built = load(building, ThreeFiles::paths());
  CHECK(statesOf(building.events(), 1U) ==
        std::vector<CacheState>(3U, CACHE_STATE_BUILT));
  data.checkLoaded(outcomeOf(building.events(), 1U));
  CHECK(built.size() == data.rowCount());
  const JournalRead journal =
      journalOf(caches.content("first", ports::CACHE_FILE_JOURNAL));
  CHECK(journal.sealed);
  CHECK(journal.sealedSourceSize == data.first().content.size());

  data.files().resetReadCounts();
  SessionHarness reading(data.files(), executor, &caches);
  const std::vector<std::string> read = load(reading, ThreeFiles::paths());

  CHECK(statesOf(reading.events(), 1U) ==
        std::vector<CacheState>(ALL_SEALED.begin(), ALL_SEALED.end()));
  data.checkLoaded(outcomeOf(reading.events(), 1U));
  CHECK(read == built);
  // The file system knows the identity: no byte of the files is read.
  CHECK(data.files().readCount("first") == 0U);
  CHECK(data.files().readCount("last") == 0U);
}

TEST_CASE("Cache: the check opens no file, and an empty file's is sealed") {
  ThreeFiles data;
  MemoryCacheStore caches;
  ManualExecutor executor;
  SessionHarness harness(data.files(), executor, &caches);
  harness.open(ThreeFiles::paths());
  // Only the checks: the first read is posted once the last is done.
  for (size_t check = 0U; check < 3U; ++check) {
    REQUIRE(executor.waitingCount() == 1U);
    REQUIRE(dynamic_cast<const CheckTask*>(&executor.at(0U)) != nullptr);
    executor.run(0U);
    harness.handlePosted();
  }
  CHECK(data.files().readCount("first") == 0U);
  CHECK(data.files().readCount("last") == 0U);

  harness.runToEnd();
  data.checkLoaded(outcomeOf(harness.events(), 1U));
  // The empty file gave no block, but its end: its cache is sealed on it.
  const JournalRead empty =
      journalOf(caches.content("empty", ports::CACHE_FILE_JOURNAL));
  CHECK(empty.sealed);
  CHECK(empty.sealedSourceSize == 0U);
  CHECK(empty.records.empty());
}

TEST_CASE("Cache: a cache that holds its file, but is not sealed, is then") {
  ThreeFiles data;
  MemoryCacheStore caches;
  ManualExecutor executor;
  SessionHarness first(data.files(), executor, &caches);
  const std::vector<std::string> built = load(first, ThreeFiles::paths());
  // As a writer that died before its last record would leave it.
  const std::string journal =
      caches.content("first", ports::CACHE_FILE_JOURNAL);
  const size_t sealBytes = Journal::sealed(data.first().content.size()).size();
  caches.setContent("first", ports::CACHE_FILE_JOURNAL,
                    journal.substr(0U, journal.size() - sealBytes));
  REQUIRE_FALSE(
      journalOf(caches.content("first", ports::CACHE_FILE_JOURNAL)).sealed);

  data.files().resetReadCounts();
  SessionHarness second(data.files(), executor, &caches);
  const std::vector<std::string> read = load(second, ThreeFiles::paths());

  CHECK(statesOf(second.events(), 1U)[0] == CACHE_STATE_RESUMED);
  data.checkLoaded(outcomeOf(second.events(), 1U));
  CHECK(read == built);
  const JournalRead after =
      journalOf(caches.content("first", ports::CACHE_FILE_JOURNAL));
  CHECK(after.sealed);
  CHECK(after.sealedSourceSize == data.first().content.size());
  CHECK(after.records.size() ==
        journalOf(journal).records.size());  // no block written again
}

TEST_CASE("Cache: rows of a cached block are logcat lines rebuilt") {
  MemoryFileSystem files;
  files.add("log", "11-29 09:21:04.103 1 2 D Tag: one\nplain text\n");
  MemoryCacheStore caches;
  ManualExecutor executor;
  SessionHarness harness(files, executor, &caches);
  load(harness, {"log"});
  SessionHarness again(files, executor, &caches);
  load(again, {"log"});

  const RowsReady& rows = lastRows(again.events());
  REQUIRE(rows.rows.size() == 2U);
  CHECK(rows.rows[0].line == "11-29 09:21:04.103     1     2 D Tag     : one");
  CHECK(RowText::of(rows.rows[0], rows.rows[0].tag) == "Tag");
  CHECK(rows.rows[1].line == "plain text");
}

TEST_CASE("Cache: no row is shown past the newest block written") {
  ThreeFiles data;
  MemoryCacheStore caches;
  ManualExecutor executor;
  SessionHarness harness(data.files(), executor, &caches);
  harness.open(ThreeFiles::paths());
  // Every task runs but the writes.
  const auto notWrite = [&executor](const size_t i_count) {
    for (size_t index = 0U; index < i_count; ++index) {
      if (dynamic_cast<const WriteTask*>(&executor.at(index)) == nullptr) {
        return index;
      }
    }
    return i_count;
  };
  while (executor.waitingCount() > 0U) {
    const size_t pick = notWrite(executor.waitingCount());
    if (pick == executor.waitingCount()) {
      break;
    }
    harness.step([pick](size_t) { return pick; });
  }
  const Outcome held = outcomeOf(harness.events(), 1U);
  CHECK(held.progress.empty());
  CHECK(lastRowCount(held) == 0U);

  harness.runToEnd();
  data.checkLoaded(outcomeOf(harness.events(), 1U));
}

TEST_CASE("Cache: a cache cut short is resumed, and gives the same rows") {
  ThreeFiles data;
  MemoryCacheStore caches;
  ManualExecutor executor;
  SessionHarness first(data.files(), executor, &caches);
  const std::vector<std::string> built = load(first, ThreeFiles::paths());
  const std::string pack = caches.content("first", ports::CACHE_FILE_PACK);
  const JournalRead journal =
      journalOf(caches.content("first", ports::CACHE_FILE_JOURNAL));
  REQUIRE(journal.records.size() > 3U);
  // In the middle of the third block, as a writer that died would leave it.
  const BlockRecord& third = journal.records[2];
  caches.setContent(
      "first", ports::CACHE_FILE_PACK,
      pack.substr(
          0U, static_cast<size_t>(third.packOffset + third.packBytes() / 2U)));

  SessionHarness second(data.files(), executor, &caches);
  const std::vector<std::string> read = load(second, ThreeFiles::paths());

  CHECK(statesOf(second.events(), 1U)[0] == CACHE_STATE_RESUMED);
  data.checkLoaded(outcomeOf(second.events(), 1U));
  CHECK(read == built);
  const JournalRead after =
      journalOf(caches.content("first", ports::CACHE_FILE_JOURNAL));
  CHECK(after.sealed);
  CHECK(after.records.size() >= journal.records.size());
}

// Handles what the watcher posts, and runs tasks, until the run has finished.
void followToEnd(SessionHarness& o_harness, const uint64_t i_run) {
  const auto deadline =
      std::chrono::steady_clock::now() + std::chrono::seconds(10);
  while (outcomeOf(o_harness.events(), i_run).finishedCount == 0U) {
    REQUIRE(std::chrono::steady_clock::now() < deadline);
    o_harness.handlePosted();
    o_harness.runToEnd();
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
}

EngineSettings following() {
  EngineSettings settings = SETTINGS;
  settings.followPeriod = std::chrono::milliseconds(2);
  return settings;
}

TEST_CASE("Cache: one that another engine writes is followed to its end") {
  ThreeFiles data;
  MemoryCacheStore caches;
  ManualExecutor writerTasks;
  SessionHarness writer(data.files(), writerTasks, &caches);
  writer.open({"first"});
  // The writer has checked the file, and holds its lock.
  writer.step(oldest);
  CHECK(statesOf(writer.events(), 1U)[0] == CACHE_STATE_BUILT);

  ManualExecutor readerTasks;
  SessionHarness reader(data.files(), readerTasks, &caches, following());
  reader.open({"first"});
  reader.runToEnd();
  CHECK(statesOf(reader.events(), 1U)[0] == CACHE_STATE_FOLLOWED);
  // Nothing is shown before the writer writes.
  CHECK(outcomeOf(reader.events(), 1U).progress.empty());

  writer.runToEnd();
  followToEnd(reader, 1U);

  const Outcome followed = outcomeOf(reader.events(), 1U);
  CHECK(followed.errors.empty());
  CHECK(lastRowCount(followed) == data.first().rowCount);
  checkOrdered(followed);
  reader.fetch(FetchRows{uint64_t{0}, 10000U});
  reader.runToEnd();
  writer.fetch(FetchRows{uint64_t{0}, 10000U});
  writer.runToEnd();
  CHECK(fieldsOf(lastRows(reader.events()).rows) ==
        fieldsOf(lastRows(writer.events()).rows));
}

TEST_CASE("Cache: when its writer is gone, a follower goes on with it") {
  ThreeFiles data;
  MemoryCacheStore caches;
  const auto identity =
      data.files().identity({ports::VOLUME_ID_FILES, "first"});
  REQUIRE(identity.has_value());
  // Another engine holds the lock, and has written nothing.
  std::shared_ptr<void> other =
      caches.hold("first", CacheCheck::keyOf(*identity));

  ManualExecutor executor;
  SessionHarness harness(data.files(), executor, &caches, following());
  harness.open(ThreeFiles::paths());
  harness.runToEnd();
  CHECK(statesOf(harness.events(), 1U)[0] == CACHE_STATE_FOLLOWED);

  other.reset();  // it died
  followToEnd(harness, 1U);

  data.checkLoaded(outcomeOf(harness.events(), 1U));
  CHECK(journalOf(caches.content("first", ports::CACHE_FILE_JOURNAL)).sealed);
}

TEST_CASE("Cache: a changed file gets a new cache, and the old one goes") {
  ThreeFiles data;
  MemoryCacheStore caches;
  ManualExecutor executor;
  SessionHarness first(data.files(), executor, &caches);
  load(first, ThreeFiles::paths());
  const std::vector<std::string> before = caches.identities("first");
  REQUIRE(before.size() == 1U);

  data.files().add("first", data.first().content +
                                "11-29 09:21:05.000  1  2 "
                                "D Tag: added\n");
  SessionHarness second(data.files(), executor, &caches);
  load(second, ThreeFiles::paths());

  const std::vector<std::string> after = caches.identities("first");
  REQUIRE(after.size() == 1U);
  CHECK(after != before);
  CHECK(statesOf(second.events(), 1U)[0] == CACHE_STATE_BUILT);
}

TEST_CASE("Cache: off, or not possible, the files are read as text") {
  ThreeFiles data;
  MemoryCacheStore caches;
  ManualExecutor executor;
  EngineSettings off = SETTINGS;
  off.useCache = false;
  SessionHarness unused(data.files(), executor, &caches, off);
  const std::vector<std::string> text = load(unused, ThreeFiles::paths());
  CHECK(statesOf(unused.events(), 1U) ==
        std::vector<CacheState>(3U, CACHE_STATE_TEXT));
  CHECK(caches.identities("first").empty());

  caches.refuse();
  SessionHarness refused(data.files(), executor, &caches);
  CHECK(load(refused, ThreeFiles::paths()) == text);
  CHECK(statesOf(refused.events(), 1U) ==
        std::vector<CacheState>(3U, CACHE_STATE_TEXT));
}

TEST_CASE("Cache: a filter change reads the caches, not the files") {
  ThreeFiles data;
  MemoryCacheStore caches;
  ManualExecutor executor;
  SessionHarness first(data.files(), executor, &caches);
  load(first, ThreeFiles::paths());
  SessionHarness second(data.files(), executor, &caches);
  load(second, ThreeFiles::paths());
  data.files().resetReadCounts();
  const uint64_t packReads = caches.packReads();

  second.setFilters(hidingMessage("first"));
  second.runToEnd();

  CHECK(data.files().readCount("first") == 0U);
  CHECK(data.files().readCount("last") == 0U);
  CHECK(caches.packReads() > packReads);
  const Outcome outcome = outcomeOf(second.events(), Which{1U, PANEL_LOG, 1U});
  CHECK(lastRowCount(outcome) == data.last().rowCount + 15U);  // the markers
}

TEST_CASE("Cache: a level no line has reads none of the blocks") {
  ThreeFiles data;
  MemoryCacheStore caches;
  ManualExecutor executor;
  SessionHarness first(data.files(), executor, &caches);
  load(first, ThreeFiles::paths());
  SessionHarness second(data.files(), executor, &caches);
  load(second, ThreeFiles::paths());
  const uint64_t packReads = caches.packReads();

  // The lines are of one level, Debug, and some are not logcat.
  Predicate errors;
  errors.levels = static_cast<LevelMask>(1U << LOG_LEVEL_ERROR);
  second.setLayer(LAYER_QUICK,
                  {Filter{0U, FILTER_KIND_POSITIVE, true, errors}});
  second.runToEnd();
  CHECK(caches.packReads() == packReads);
  const Outcome none = outcomeOf(second.events(), Which{1U, PANEL_LOG, 1U});
  CHECK(none.errors.empty());
  CHECK(lastRowCount(none) == 0U);

  // A level they have is read, and its lines are the rows.
  Predicate debug;
  debug.levels = static_cast<LevelMask>(1U << LOG_LEVEL_DEBUG);
  second.setLayer(LAYER_QUICK, {Filter{0U, FILTER_KIND_POSITIVE, true, debug}});
  second.runToEnd();
  CHECK(caches.packReads() > packReads);
  const Outcome some = outcomeOf(second.events(), Which{1U, PANEL_LOG, 2U});
  CHECK(some.errors.empty());
  // Every line but the markers, which are not logcat, has the level.
  CHECK(lastRowCount(some) == data.rowCount() - 15U - 8U);
}

TEST_CASE("Cache: a file across midnight makes a block for each date") {
  MemoryFileSystem files;
  std::string text;
  for (uint32_t line = 0U; line < 6U; ++line) {
    text +=
        std::format("11-29 23:59:59.99{}  1  2 I Tag: late {}\n", line, line);
  }
  text += "--------- beginning of main\n";
  for (uint32_t line = 0U; line < 6U; ++line) {
    text +=
        std::format("11-30 00:00:00.00{}  1  2 I Tag: early {}\n", line, line);
  }
  files.add("log", text);
  MemoryCacheStore caches;
  ManualExecutor executor;
  EngineSettings big = SETTINGS;
  big.blockSize = 1U << 20U;  // one block, but for the date
  SessionHarness harness(files, executor, &caches, big);
  load(harness, {"log"});

  const JournalRead journal =
      journalOf(caches.content("log", ports::CACHE_FILE_JOURNAL));
  REQUIRE(journal.records.size() == 2U);
  CHECK(journal.records[0].date == "11-29");
  CHECK(journal.records[1].date == "11-30");
  CHECK(journal.records[0].lineCount == 7U);  // the marker stays with it
}

TEST_CASE(
    "Cache: a block is read again without its messages if none is needed") {
  MemoryFileSystem files;
  files.add("log", makeLog("log", 30U).content);
  MemoryCacheStore caches;
  ManualExecutor executor;
  SessionHarness harness(files, executor, &caches);
  load(harness, {"log"});
  const JournalRead journal =
      journalOf(caches.content("log", ports::CACHE_FILE_JOURNAL));
  REQUIRE_FALSE(journal.records.empty());
  const auto block = std::make_shared<LayeredBlock>();
  block->position.fileIndex = 0U;
  block->packed = std::make_shared<const BlockRecord>(journal.records[0]);
  const auto folders = std::make_shared<CacheFolders>(1U);
  (*folders)[0] = caches.open({ports::VOLUME_ID_FILES, "log"},
                              caches.identities("log").front());
  BlockRereader reader(files, {{ports::VOLUME_ID_FILES, "log"}}, folders);
  std::vector<std::byte> bytes;

  REQUIRE(reader.read(*block, DECODE_COLUMNS, bytes).has_value());
  CHECK(bytes.size() == BlockCodec::bytesFor(*block->packed, DECODE_COLUMNS));
  REQUIRE(reader.read(*block, DECODE_ALL, bytes).has_value());
  CHECK(bytes.size() == block->packed->packBytes());
}

}  // namespace
}  // namespace iv::logcat
