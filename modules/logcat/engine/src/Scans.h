#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "BlockList.h"
#include "BlockScanner.h"
#include "LayeredBlock.h"
#include "RunContext.h"
#include "WorkerResult.h"
#include "cache/CacheFolders.h"
#include "iv/base/Error.h"
#include "iv/logcat/api/Event.h"
#include "iv/ports/Executor.h"
#include "iv/ports/FileSystem.h"

namespace iv::logcat {

// Answers the scans of a run, one after another. One block of one scan is read
// at a time, so that a scan never holds up a load, a recheck or a fetch.
class Scans {
 public:
  // i_context, i_blocks, i_files, i_refs and i_workers must outlive this
  // object.
  Scans(RunContext& i_context, const BlockList& i_blocks,
        ports::FileSystem& i_files, const std::vector<ports::FileRef>& i_refs,
        std::shared_ptr<const CacheFolders> i_folders,
        ports::Executor& i_workers);
  Scans(const Scans&) = delete;
  Scans& operator=(const Scans&) = delete;

  // Answers with ScanDone, after the scans that wait already.
  void add(const std::shared_ptr<Run>& i_owner, ScanRequest i_request);

  // A block was scanned, or could not be read.
  void scanned(BlockScanned i_result);

  // A task could not do its work at all.
  void failed(const ScanFailed& i_result);

  // Answers every scan with an error, as the run is about to be replaced.
  void cancel();

 private:
  // The lines of a tag, of each ID.
  using IdLines = std::unordered_map<uint32_t, uint64_t>;

  // The scan under way.
  struct Active {
    uint64_t ticket = 0U;
    size_t limit = 0U;  // of FindLines, or 0
    // The blocks the run had when the scan started. They do not change.
    std::vector<std::shared_ptr<const LayeredBlock>> blocks;
    size_t next = 0U;  // the block to scan next
    uint64_t lineCount = 0U;
    std::unordered_map<std::string, IdLines> tags;
    std::vector<Row> rows;
  };

  // Goes on with the scan under way, or starts the next one.
  void next(const std::shared_ptr<Run>& i_owner);
  // The scan at its start. None if its request is wrong, which is answered.
  std::optional<Active> start(const ScanRequest& i_request);
  void add(BlockScan i_scan, Active& o_active);
  static bool isComplete(const Active& i_active);
  // Answers a scan with what it found.
  void answer(Active i_active);
  void answerError(const uint64_t i_ticket, base::Error i_error);

  static uint64_t ticketOf(const ScanRequest& i_request);
  // The counts in the order of the answer, without the smallest if there are
  // too many.
  static void putTags(const std::unordered_map<std::string, IdLines>& i_tags,
                      ScanDone& o_done);

  RunContext& m_context;
  const BlockList& m_blocks;
  ports::FileSystem& m_files;
  const std::vector<ports::FileRef>& m_refs;
  std::shared_ptr<const CacheFolders> m_folders;
  ports::Executor& m_workers;

  std::deque<ScanRequest> m_waiting;
  std::optional<Active> m_active;
  std::unique_ptr<BlockScanner> m_scanner;  // a task has it while it scans
};

}  // namespace iv::logcat
