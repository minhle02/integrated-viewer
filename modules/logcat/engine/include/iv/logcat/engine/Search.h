#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <vector>

#include "iv/base/Error.h"
#include "iv/logcat/core/Filter.h"
#include "iv/logcat/core/TextMatch.h"
#include "iv/logcat/engine/EventSink.h"
#include "iv/logcat/engine/FilteredBlock.h"
#include "iv/logcat/engine/Looper.h"
#include "iv/logcat/engine/NullEventSink.h"
#include "iv/logcat/engine/NullExecutor.h"
#include "iv/logcat/engine/Ports.h"
#include "iv/logcat/engine/ReadBuffer.h"
#include "iv/logcat/engine/Request.h"
#include "iv/logcat/engine/RowView.h"
#include "iv/logcat/engine/SearchReader.h"
#include "iv/logcat/engine/WorkerResult.h"

namespace iv::logcat {

// What a search looks for, and in what. It does not change.
struct SearchPlan {
  uint64_t run = 0U;
  uint64_t search = 0U;                      // number within the run
  std::shared_ptr<const TextMatch> pattern;  // not used if there are no blocks
  std::vector<std::filesystem::path> paths;
  std::shared_ptr<const FilterSet> filters;  // those of the run
  // The blocks to search: by file, and then in file order.
  std::vector<std::shared_ptr<const FilteredBlock>> blocks;
  std::vector<uint64_t> fileStarts;  // lines before each file
};

// One search of the rows of a run, and the rows fetched from what it found. It
// lives on the session thread, and is kept alive by its tasks and their
// results. Create it with std::make_shared.
//
// It works as a run does: blocks are read one at a time, several are searched
// at once, and they are added to the results in order. Blocks without rows are
// not read.
class Search : public std::enable_shared_from_this<Search> {
 public:
  // A plan without blocks makes a search that finds nothing. i_events, and what
  // i_ports refers to, are used until the search is detached.
  Search(SearchPlan i_plan, const Ports i_ports,
         std::shared_ptr<Looper> i_looper, EventSink& i_events,
         const uint32_t i_bufferCount);
  Search(const Search&) = delete;
  Search& operator=(const Search&) = delete;

  // Publishes how much is to be searched and starts. A search that is never
  // started publishes nothing about itself, but still answers fetches.
  void start();

  // From now on, nothing leaves the search: its events and tasks are dropped.
  void detach();

  // Stops searching and reports why. What was found can still be fetched.
  void fail(base::Error i_error);

  // Answers with ResultsReady, as Run::fetch does for the log.
  void fetch(const FetchRows& i_request);

  // Answers with CopyReady, as Run::copy does for the log.
  void copy(const FetchCopy& i_request);

  void on(SearchBlockRead i_result);
  void on(SearchReadFailed i_result);
  void on(BlockSearched i_result);
  void on(ResultsRead i_result);
  void on(const SearchFailed& i_result);

 private:
  // Takes the search as far as it can go now: adds what comes next in order,
  // reads the next block, and serves a waiting fetch.
  void advance();

  // Whether a block is added without being read.
  bool isSkipped(const FilteredBlock& i_block) const;

  // Adds the next block in order to the results.
  void commit(FilteredBlock i_found);

  bool isSearching() const;

  // Posts the next read of results, if the view has one.
  void fetchNext();

  SearchPlan m_plan;
  std::shared_ptr<Looper> m_looper;
  NullEventSink m_nullEvents;
  NullExecutor m_nullWorkers;
  EventSink* m_events;
  // Apart, so that a failed search can still serve its results.
  ports::Executor* m_searchWorkers;
  ports::Executor* m_rowWorkers;

  // Null while a read task has it, and once everything is searched.
  std::unique_ptr<SearchReader> m_reader;
  std::vector<SearchBuffer> m_freeBuffers;
  size_t m_nextBlock = 0U;    // the next block to be read or skipped
  size_t m_commitBlock = 0U;  // the next block to be added
  std::map<size_t, FilteredBlock> m_early;
  std::optional<uint32_t> m_failedFile;  // the last file that could not be read

  RowView m_view;  // the results, and the fetches of them
  uint64_t m_rowsCovered = 0U;
  uint64_t m_rowsSearched = 0U;
};

}  // namespace iv::logcat
