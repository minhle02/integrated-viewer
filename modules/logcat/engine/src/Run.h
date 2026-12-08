#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <vector>

#include "BlockRereader.h"
#include "CaptureExtent.h"
#include "EventSink.h"
#include "LayerSet.h"
#include "LayeredBlock.h"
#include "LiveInput.h"
#include "Looper.h"
#include "NullEventSink.h"
#include "NullExecutor.h"
#include "PanelState.h"
#include "ReadBuffer.h"
#include "UnitSource.h"
#include "WorkerResult.h"
#include "cache/CacheFolders.h"
#include "cache/CacheWriter.h"
#include "cache/JournalWatcher.h"
#include "cache/PlanSource.h"
#include "iv/base/Error.h"
#include "iv/logcat/api/Panel.h"
#include "iv/logcat/api/Request.h"
#include "iv/logcat/engine/EngineSettings.h"
#include "iv/logcat/engine/Ports.h"

namespace iv::logcat {

// One load of a list of files through the layers, the panels made of it, and
// the rows fetched from them. It lives on the session thread, and is kept alive
// by its tasks and their results. Create it with std::make_shared.
//
// The load may instead be of a capture, one file that grows: the run is told as
// it does, and finishes once the capture has ended and all of it is read.
//
// The files' caches are checked first, one file after another, which gives
// each file a plan: read from its cache, from its text while the cache is
// built, or both. Units are read one at a time and numbered: blocks of text,
// or blocks of a cache. Several are parsed or decoded at once, with every layer
// evaluated, and they are committed in number order. A block of text whose
// file has a cache being written is written to it first, one write at a time
// in number order, so no row is shown past the newest block of the cache. Each
// panel takes the committed blocks that are current for its layers, in order,
// and fetches are served from the rows it has.
//
// A new set of layers does not start a new load. It makes the committed blocks
// stale from its lowest changed layer, and the panels that show that layer or
// one above it start again. The stale blocks are read again, one after another,
// and only the layers they are stale for are evaluated, and only on lines that
// passed the layer below. A block with no such line is not read.
class Run : public std::enable_shared_from_this<Run> {
 public:
  // A run without paths has nothing to load. i_events, and what i_ports refers
  // to, are used until the run is detached. With i_capture, i_paths is the one
  // file of that capture, and i_capture is how far it goes so far.
  Run(const uint64_t i_number, std::vector<std::filesystem::path> i_paths,
      std::shared_ptr<const LayerSet> i_layers, const Ports i_ports,
      std::shared_ptr<Looper> i_looper, EventSink& i_events,
      const EngineSettings& i_settings,
      const std::optional<CaptureExtent> i_capture);
  Run(const Run&) = delete;
  Run& operator=(const Run&) = delete;

  // Publishes a row count of 0 and starts loading.
  void start();

  uint64_t number() const { return m_number; }

  // The capture goes further now, or has ended. Does nothing for a run of
  // files.
  void grow(const CaptureExtent& i_capture);

  // From now on, nothing leaves the run: its events and tasks are dropped.
  // Results still to come can be handled as before.
  void detach();

  // Stops loading and reports why. The rows loaded so far stay, and can still
  // be fetched.
  void fail(base::Error i_error);

  // Answers with RowsReady, once no earlier fetch is being read and the line
  // asked for is there. It replaces a fetch of the panel that is still waiting.
  void fetch(const FetchRows& i_request);

  // Answers with CopyReady, with rows of a panel.
  void copy(const FetchCopy& i_request);

  // Takes these layers, which differ from the last in at least one version.
  void setLayer(std::shared_ptr<const LayerSet> i_layers);

  // The number of blocks the log panel has taken: what a layer covers if it is
  // asked to cover what is shown.
  uint64_t shownBlocks() const;

  void on(FileChecked i_result);
  void on(UnitRead i_result);
  void on(BlockWritten i_result);
  // From the JournalWatcher, about a cache another engine writes.
  void on(JournalGrew i_input);
  void on(WriterGone i_input);
  void on(ReadFailed i_result);
  void on(ReadDone i_result);
  void on(BlockParsed i_result);
  void on(RowsRead i_result);
  void on(const LoadFailed& i_result);
  void on(RecheckRead i_result);
  void on(RecheckReadFailed i_result);
  void on(BlockRechecked i_result);
  void on(const RecheckFailed& i_result);

 private:
  // A parsed block waiting for those before it, and to be written.
  struct EarlyBlock {
    LayeredBlock block;
    uint64_t fileSize = 0U;
    std::optional<EncodedBlock> encoded;  // until it is written
    bool endsFile = false;
    bool writing = false;  // a WriteTask has it
    bool tail = false;     // the open tail of a capture
  };

  // The cache of one file.
  struct FileCache {
    CacheState state = CACHE_STATE_TEXT;
    std::string identity;
    // While the cache is written, between writes: blocks of text of the file
    // are encoded while writes is true.
    std::unique_ptr<CacheWriter> writer;
    bool writes = false;
    std::vector<BlockRecord> records;  // of a followed cache, so far
  };

  // Checks the cache of the next file, or starts reading once all are.
  void checkNext();

  // Commits the blocks that come next in number order, writing them first if
  // they are to be.
  void commitReady();

  // Gives the reader what came of the caches it follows.
  void updatePlans();

  // Makes the cache of a capture, to write as it arrives. False if it cannot
  // be kept, or another writes it.
  bool startCaptureCache(ports::CacheStore& i_caches);

  // Seals the cache of the file at i_path, if it is written, as covering
  // i_size bytes of it. On the session thread: it is one record.
  void sealCache(FileCache& o_cache, uint64_t i_size,
                 const std::filesystem::path& i_path);

  // Puts a capture's block in place of its tail, which it covers and more.
  void replaceLast(EarlyBlock i_early);

  // Whether the block at the index is still the one i_block was made from:
  // a capture's tail may have been replaced since.
  bool isCurrent(const size_t i_index, const LayeredBlock& i_block) const;

  // Reads the next block, if the reader is here, a buffer is free and there is
  // more to read.
  void readNext();

  // Adds the block that comes next in number order to those of the run.
  void commit(EarlyBlock i_early);

  // Reports the end of the load, once everything is read and added.
  void finishIfComplete();

  // Whether the load may still add blocks that a fetch of a line should wait
  // for. For a capture, that is until the run has caught up with what there was
  // when it began: what comes later may be long in coming.
  bool isLoading() const;

  // Starts the checking of stale blocks where it left off, as far as readers
  // and buffers allow. Blocks that need no reading are done at once.
  void recheckNext();

  // Replaces the block at an index with a rechecked one.
  void setBlock(const size_t i_index,
                std::shared_ptr<const LayeredBlock> i_block);

  // Makes a block whose layers from the first stale one up have no line set,
  // because it cannot be read, and takes it in place of the old one.
  void setUnread(const size_t i_index, const LayeredBlock& i_block,
                 const LayerSet& i_layers);

  // Stops the rechecks and tells the panels that are not finished.
  void failRechecks(const base::Error& i_error);

  // The lines of a block that a panel has to check, if the block is ready for
  // it: those that passed the layer below its top layer.
  uint64_t readyLines(const Layer i_top, const LayeredBlock& i_block) const;

  // The panel as it starts: with no rows, and at this view.
  PanelState makePanel(const Panel i_panel, const uint64_t i_view) const;

  void publishProgress(const Panel i_panel) const;

  // Lets each panel take the blocks that are ready for it, say whether it has
  // finished, and answer a waiting fetch.
  void advancePanels();

  // Posts the next read of rows of a panel, if its view has one.
  void fetchNext(const Panel i_panel);

  // Whether rows may still be added to the panel, so that a fetch of a line
  // waits for it.
  bool mayGrow(const PanelState& i_panel) const;

  uint64_t m_number;
  Ports m_ports;
  std::shared_ptr<Looper> m_looper;
  NullEventSink m_nullEvents;
  NullExecutor m_nullWorkers;
  EventSink* m_events;
  // Apart, so that a failed load can still serve rows and recheck blocks.
  ports::Executor* m_loadWorkers;
  ports::Executor* m_recheckWorkers;
  ports::Executor* m_rowWorkers;

  // Null while a read task has it, and once everything is read.
  std::unique_ptr<UnitSource> m_reader;
  // The reader, as a reader of plans, if it is one. Used only while it is
  // here.
  PlanSource* m_plans = nullptr;
  bool m_waiting = false;  // it waits for a followed cache to grow

  // The caches of the files, used if there is a store and they are wanted.
  bool m_usesCaches = false;
  std::shared_ptr<CacheFolders> m_caches;  // shared with the readers
  std::vector<FileCache> m_fileCaches;     // one per file
  uint32_t m_checked = 0U;                 // files checked
  // What a followed cache brought, for the reader when it is back.
  struct PlanUpdate {
    std::vector<std::shared_ptr<const BlockRecord>> records;
    bool sealed = false;
    bool resume = false;
  };
  std::map<uint32_t, PlanUpdate> m_planUpdates;
  std::unique_ptr<JournalWatcher> m_watcher;  // while caches are followed
  std::vector<ReadBuffer> m_freeBuffers;
  uint32_t m_bufferCount;  // also for the rechecks
  std::chrono::milliseconds m_followPeriod;
  std::vector<std::filesystem::path> m_paths;
  std::shared_ptr<const LayerSet> m_layers;
  uint64_t m_nextNumber = 0U;            // number of the next block to be read
  // The place in the load of the next block to be read, which the limits of the
  // layers count. It is the number, but for a capture's tail: that is read again
  // as it grows, each time with a number of its own, and keeps one place.
  uint64_t m_nextIndex = 0U;
  uint64_t m_commitNumber = 0U;          // number of the next block to be added
  std::optional<uint64_t> m_blockCount;  // set once everything is read
  std::map<uint64_t, EarlyBlock> m_early;

  std::optional<CaptureExtent> m_capture;  // if the run is of one
  uint64_t m_askedSize = 0U;    // of the capture, as the reader was last told
  uint64_t m_drainedSize = 0U;  // all of it up to here has been read
  bool m_askedEnded = false;    // the reader was told it ended
  bool m_drainedEnded = false;  // and has read all of it since
  // It is cached as it arrives, in whole blocks, and its tail is replaced as
  // it grows.
  bool m_tails = false;
  bool m_lastIsTail = false;    // the last block added is the tail
  uint64_t m_catchUpSize = 0U;  // its size when the run began
  uint64_t m_addedSize = 0U;    // bytes of it added to the blocks

  uint32_t m_fileCount;
  // The blocks committed, so that the block of number n is at index n.
  std::vector<std::shared_ptr<const LayeredBlock>> m_blocks;
  std::vector<PanelState> m_panels;  // one per Panel
  uint32_t m_fileIndex = 0U;         // file of the last block added
  uint64_t m_fileLines = 0U;         // lines added of that file
  uint64_t m_lineCount = 0U;         // lines added of all files
  // The number of lines before each file, set once the file has blocks.
  std::vector<uint64_t> m_fileStarts;

  // The rechecks: one reader, which a read task has while it reads, and as many
  // buffers as there are blocks being read or evaluated at once.
  std::unique_ptr<BlockRereader> m_rereader;
  std::vector<ReadBuffer> m_recheckBuffers;  // free ones, made as needed
  uint32_t m_recheckCount = 0U;              // buffers lent to tasks
  size_t m_recheckNext = 0U;                 // the next block to look at
  bool m_recheckFailed = false;
  // The last file whose blocks could not be read again: the rest of it is
  // passed over, so that it is reported once.
  std::optional<uint32_t> m_failedFile;
};

}  // namespace iv::logcat
