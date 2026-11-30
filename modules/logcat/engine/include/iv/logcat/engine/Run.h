#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <vector>

#include "iv/base/Error.h"
#include "iv/logcat/engine/EventSink.h"
#include "iv/logcat/engine/FileSetReader.h"
#include "iv/logcat/engine/Looper.h"
#include "iv/logcat/engine/NullEventSink.h"
#include "iv/logcat/engine/NullExecutor.h"
#include "iv/logcat/engine/Ports.h"
#include "iv/logcat/engine/RowMap.h"
#include "iv/logcat/engine/SessionSettings.h"
#include "iv/logcat/engine/WorkerResult.h"

namespace iv::logcat {

// One load of a list of files. It lives on the session thread, and is kept
// alive by its tasks and their results. Create it with std::make_shared.
//
// Blocks are read one at a time and numbered. Several are parsed at once, and
// they are added to the rows in number order.
class Run : public std::enable_shared_from_this<Run> {
 public:
  // A run without paths has nothing to load. i_events, and what i_ports refers
  // to, are used until the run is detached.
  Run(const uint64_t i_number, std::vector<std::filesystem::path> i_paths,
      const Ports i_ports, std::shared_ptr<Looper> i_looper,
      EventSink& i_events, const SessionSettings& i_settings);
  Run(const Run&) = delete;
  Run& operator=(const Run&) = delete;

  // Publishes a row count of 0 and starts loading.
  void start();

  // From now on, nothing leaves the run: its events and tasks are dropped.
  // Results still to come can be handled as before.
  void detach();

  // Stops loading and reports why. The rows loaded so far stay.
  void fail(base::Error i_error);

  void on(BlockLoaded i_result);
  void on(ReadFailed i_result);
  void on(const ReadDone& i_result);
  void on(BlockParsed i_result);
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

  uint64_t m_number;
  std::shared_ptr<Looper> m_looper;
  NullEventSink m_nullEvents;
  NullExecutor m_nullWorkers;
  EventSink* m_events;
  ports::Executor* m_workers;

  // Null while a read task has it, and once everything is read.
  std::unique_ptr<FileSetReader> m_reader;
  std::vector<std::vector<std::byte>> m_freeBuffers;
  uint64_t m_nextNumber = 0U;            // number of the next block to be read
  uint64_t m_commitNumber = 0U;          // number of the next block to be added
  std::optional<uint64_t> m_blockCount;  // set once everything is read
  std::map<uint64_t, EarlyBlock> m_early;

  uint32_t m_fileCount;
  RowMap m_rows;
  uint32_t m_fileIndex = 0U;  // file of the last block added
  uint64_t m_fileLines = 0U;  // lines added of that file
  uint64_t m_lineCount = 0U;  // lines added of all files
};

}  // namespace iv::logcat
