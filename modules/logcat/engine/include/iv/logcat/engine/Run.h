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
#include "iv/logcat/engine/BlockSource.h"
#include "iv/logcat/engine/CaptureExtent.h"
#include "iv/logcat/engine/EventSink.h"
#include "iv/logcat/engine/Looper.h"
#include "iv/logcat/engine/NullEventSink.h"
#include "iv/logcat/engine/NullExecutor.h"
#include "iv/logcat/engine/Ports.h"
#include "iv/logcat/engine/ReadBuffer.h"
#include "iv/logcat/engine/Request.h"
#include "iv/logcat/engine/RowView.h"
#include "iv/logcat/engine/Search.h"
#include "iv/logcat/engine/SessionSettings.h"
#include "iv/logcat/engine/WorkerResult.h"

namespace iv::logcat {

// One load of a list of files through one filter set, and the rows fetched
// from it. It lives on the session thread, and is kept alive by its tasks and
// their results. Create it with std::make_shared.
//
// The load may instead be of a capture, one file that grows: the run is told as
// it does, and finishes once the capture has ended and all of it is read.
//
// Blocks are read one at a time and numbered. Several are parsed at once, and
// they are added to the rows in number order. Fetches are served from a
// RowView of those rows. The run has one search of them, which is never null:
// before the first, and after one is cleared, it is one that finds nothing.
class Run : public std::enable_shared_from_this<Run> {
 public:
  // A run without paths has nothing to load. i_events, and what i_ports refers
  // to, are used until the run is detached. With i_capture, i_paths is the one
  // file of that capture, and i_capture is how far it goes so far.
  Run(const uint64_t i_number, std::vector<std::filesystem::path> i_paths,
      std::shared_ptr<const FilterSet> i_filters, const Ports i_ports,
      std::shared_ptr<Looper> i_looper, EventSink& i_events,
      const SessionSettings& i_settings,
      const std::optional<CaptureExtent> i_capture);
  Run(const Run&) = delete;
  Run& operator=(const Run&) = delete;

  // Publishes a row count of 0 and starts loading.
  void start();

  // The capture goes further now, or has ended. Does nothing for a run of
  // files.
  void grow(const CaptureExtent& i_capture);

  // From now on, nothing leaves the run or its search: their events and tasks
  // are dropped. Results still to come can be handled as before.
  void detach();

  // Stops loading and reports why. The rows loaded so far stay, and can still
  // be fetched.
  void fail(base::Error i_error);

  // Answers with RowsReady, once no earlier fetch is being read and the line
  // asked for is there. It replaces a fetch that is still waiting.
  void fetch(const FetchRows& i_request);

  // Replaces the search with one of the rows there are now.
  void search(const TextMatch& i_pattern);

  // Replaces the search with an empty one.
  void clearSearch();

  // Answers with CopyReady, with rows of the log or of the search results.
  void copy(const FetchCopy& i_request);

  // Like fetch, of what the search found.
  void fetchResults(const FetchRows& i_request);

  void on(BlockLoaded i_result);
  void on(ReadFailed i_result);
  void on(ReadDone i_result);
  void on(BlockParsed i_result);
  void on(RowsRead i_result);
  void on(const LoadFailed& i_result);

 private:
  // A parsed block waiting for those before it.
  struct EarlyBlock {
    FilteredBlock block;
    uint64_t fileSize = 0U;
  };

  // Reads the next block, if the reader is here, a buffer is free and there is
  // more to read.
  void readNext();

  // Adds the block that comes next in number order to the rows.
  void commit(EarlyBlock i_early);

  // Reports the end of the load, once everything is read and added.
  void finishIfComplete();

  // Whether a fetch of a line should wait for it. For a capture, that is until
  // the run has caught up with what there was when it began: what comes later
  // may be long in coming.
  bool isLoading() const;

  // Posts the next read of rows, if the view has one.
  void fetchNext();

  // Detaches the search and takes a new one with this plan.
  void replaceSearch(SearchPlan i_plan);

  uint64_t m_number;
  Ports m_ports;
  std::shared_ptr<Looper> m_looper;
  NullEventSink m_nullEvents;
  NullExecutor m_nullWorkers;
  EventSink* m_events;
  // Apart, so that a failed load can still serve rows.
  ports::Executor* m_loadWorkers;
  ports::Executor* m_rowWorkers;

  // Null while a read task has it, and once everything is read.
  std::unique_ptr<BlockSource> m_reader;
  std::vector<ReadBuffer> m_freeBuffers;
  uint32_t m_bufferCount;  // also for each search
  std::vector<std::filesystem::path> m_paths;
  std::shared_ptr<const FilterSet> m_filters;
  uint64_t m_nextNumber = 0U;            // number of the next block to be read
  uint64_t m_commitNumber = 0U;          // number of the next block to be added
  std::optional<uint64_t> m_blockCount;  // set once everything is read
  std::map<uint64_t, EarlyBlock> m_early;

  std::optional<CaptureExtent> m_capture;  // if the run is of one
  uint64_t m_askedSize = 0U;    // of the capture, as the reader was last told
  uint64_t m_drainedSize = 0U;  // all of it up to here has been read
  uint64_t m_catchUpSize = 0U;  // its size when the run began
  uint64_t m_addedSize = 0U;    // bytes of it added to the rows

  uint32_t m_fileCount;
  RowView m_view;             // the rows loaded, and the fetches of them
  uint32_t m_fileIndex = 0U;  // file of the last block added
  uint64_t m_fileLines = 0U;  // lines added of that file
  uint64_t m_lineCount = 0U;  // lines added of all files
  // The number of lines before each file, set once the file has blocks.
  std::vector<uint64_t> m_fileStarts;

  uint64_t m_searchNumber = 0U;
  std::shared_ptr<Search> m_search;  // never null
};

}  // namespace iv::logcat
