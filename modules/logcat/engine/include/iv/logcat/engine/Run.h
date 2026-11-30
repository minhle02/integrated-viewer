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
#include "iv/logcat/engine/EventSink.h"
#include "iv/logcat/engine/FileSetReader.h"
#include "iv/logcat/engine/Looper.h"
#include "iv/logcat/engine/NullEventSink.h"
#include "iv/logcat/engine/NullExecutor.h"
#include "iv/logcat/engine/Ports.h"
#include "iv/logcat/engine/ReadBuffer.h"
#include "iv/logcat/engine/Request.h"
#include "iv/logcat/engine/RowMap.h"
#include "iv/logcat/engine/RowReader.h"
#include "iv/logcat/engine/SessionSettings.h"
#include "iv/logcat/engine/WorkerResult.h"

namespace iv::logcat {

// One load of a list of files through one filter set, and the rows fetched
// from it. It lives on the
// session thread, and is kept alive by its tasks and their results. Create it
// with std::make_shared.
//
// Blocks are read one at a time and numbered. Several are parsed at once, and
// they are added to the rows in number order. Rows are read for one fetch at
// a time, so that answers come in the order asked.
class Run : public std::enable_shared_from_this<Run> {
 public:
  // A run without paths has nothing to load. i_events, and what i_ports refers
  // to, are used until the run is detached.
  Run(const uint64_t i_number, std::vector<std::filesystem::path> i_paths,
      std::shared_ptr<const FilterSet> i_filters, const Ports i_ports,
      std::shared_ptr<Looper> i_looper, EventSink& i_events,
      const SessionSettings& i_settings);
  Run(const Run&) = delete;
  Run& operator=(const Run&) = delete;

  // Publishes a row count of 0 and starts loading.
  void start();

  // From now on, nothing leaves the run: its events and tasks are dropped.
  // Results still to come can be handled as before.
  void detach();

  // Stops loading and reports why. The rows loaded so far stay, and can still
  // be fetched.
  void fail(base::Error i_error);

  // Answers with RowsReady, once no earlier fetch is being read and the line
  // asked for is there. It replaces a fetch that is still waiting.
  void fetch(const FetchRows& i_request);

  void on(BlockLoaded i_result);
  void on(ReadFailed i_result);
  void on(const ReadDone& i_result);
  void on(BlockParsed i_result);
  void on(RowsRead i_result);
  void on(const LoadFailed& i_result);

 private:
  // A parsed block waiting for those before it.
  struct EarlyBlock {
    FilteredBlock block;
    uint64_t fileSize = 0U;
  };

  // Reads the next block, if the reader is here and a buffer is free.
  void readNext();

  // Adds the block that comes next in number order to the rows.
  void commit(EarlyBlock i_early);

  // Reports the end of the load, once everything is read and added.
  void finishIfComplete();

  // Whether more blocks may still be added.
  bool isLoading() const;

  // Starts reading for the waiting fetch, if the reader is here and its rows
  // are known.
  void fetchNext();

  // The rows that answer i_request, or nothing if it has to wait for them.
  std::optional<RowSelection> select(const FetchRows& i_request) const;

  uint64_t m_number;
  std::shared_ptr<Looper> m_looper;
  NullEventSink m_nullEvents;
  NullExecutor m_nullWorkers;
  EventSink* m_events;
  // Apart, so that a failed load can still serve rows.
  ports::Executor* m_loadWorkers;
  ports::Executor* m_rowWorkers;

  // Null while a read task has it, and once everything is read.
  std::unique_ptr<FileSetReader> m_reader;
  std::vector<ReadBuffer> m_freeBuffers;
  std::shared_ptr<const FilterSet> m_filters;
  uint64_t m_nextNumber = 0U;            // number of the next block to be read
  uint64_t m_commitNumber = 0U;          // number of the next block to be added
  std::optional<uint64_t> m_blockCount;  // set once everything is read
  std::map<uint64_t, EarlyBlock> m_early;

  uint32_t m_fileCount;
  RowMap m_rows;
  uint32_t m_fileIndex = 0U;  // file of the last block added
  uint64_t m_fileLines = 0U;  // lines added of that file
  uint64_t m_lineCount = 0U;  // lines added of all files
  // The number of lines before each file, set once the file has blocks.
  std::vector<uint64_t> m_fileStarts;

  // Null while a row task has it.
  std::unique_ptr<RowReader> m_rowReader;
  std::optional<FetchRows> m_fetch;  // not yet handed to a task
};

}  // namespace iv::logcat
