#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <vector>

#include "BlockList.h"
#include "EventSink.h"
#include "GatedExecutor.h"
#include "LayerSet.h"
#include "LiveInput.h"
#include "LoadPipeline.h"
#include "Looper.h"
#include "PanelSet.h"
#include "Recheck.h"
#include "RunContext.h"
#include "Scans.h"
#include "WorkerResult.h"
#include "cache/FileCaches.h"
#include "iv/base/Error.h"
#include "iv/logcat/api/Request.h"
#include "iv/logcat/engine/EngineSettings.h"
#include "iv/logcat/engine/Ports.h"
#include "iv/ports/GrowingFiles.h"

namespace iv::logcat {

// One load of a list of files through the layers, the panels made of it, and
// the rows fetched from them. It lives on the session thread, and is kept alive
// by its tasks and their results. Create it with std::make_shared.
//
// The load may instead be of a capture, one file that grows: the run is told as
// it does, and finishes once the capture has ended and all of it is read.
//
// The run itself only passes each message to the part it is for, and from one
// part to the next:
//   FileCaches    the files' caches, which are checked first, one file after
//                 another, to say how each file is read
//   LoadPipeline  reads blocks, parses or decodes them, writes them to their
//                 caches, and gives them out in order
//   BlockList     the blocks it has given out
//   PanelSet      what each panel takes of those blocks, and its fetches
//   Recheck       the blocks that are stale for newer layers
//   Scans         the questions about all lines, answered one after another
//
// A new set of layers does not start a new load. It makes the committed blocks
// stale from its lowest changed layer, and the panels that show that layer or
// one above it start again.
class Run : public std::enable_shared_from_this<Run> {
 public:
  // A run without paths has nothing to load. i_events, and what i_ports refers
  // to, are used until the run is detached. With i_capture, i_refs is the one
  // file of that capture, and i_capture is how far it goes so far.
  Run(const uint64_t i_number, std::vector<ports::FileRef> i_refs,
      std::shared_ptr<const LayerSet> i_layers, const Ports i_ports,
      std::shared_ptr<Looper> i_looper, EventSink& i_events,
      const EngineSettings& i_settings,
      const std::optional<ports::FileExtent> i_capture);
  Run(const Run&) = delete;
  Run& operator=(const Run&) = delete;

  // Publishes a row count of 0 and starts loading.
  void start();

  uint64_t number() const { return m_context.number; }

  // The capture goes further now, or has ended. Does nothing for a run of
  // files.
  void grow(const ports::FileExtent& i_capture);

  // From now on, nothing leaves the run: its events and tasks are dropped. Its
  // scans are answered with an error first.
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

  // Answers with ScanDone.
  void scan(ScanRequest i_request);

  // Answers with DaysListed, from what is known of the blocks there are.
  void listDays(const ListDays& i_request);

  // Takes these layers, which differ from the last in at least one version.
  void setLayer(std::shared_ptr<const LayerSet> i_layers);

  // The number of blocks the log panel has taken: what a layer covers if it is
  // asked to cover what is shown.
  uint64_t shownBlocks() const;

  void on(FileChecked i_result);
  void on(UnitRead i_result);
  void on(BlockWritten i_result);
  // For the JournalWatcher, which follows caches another engine writes.
  void on(JournalPeriod i_input);
  void on(JournalLooked i_input);
  void on(ReadFailed i_result);
  void on(ReadDone i_result);
  void on(BlockParsed i_result);
  void on(RowsRead i_result);
  void on(const LoadFailed& i_result);
  void on(RecheckRead i_result);
  void on(RecheckReadFailed i_result);
  void on(BlockRechecked i_result);
  void on(const RecheckFailed& i_result);
  void on(BlockScanned i_result);
  void on(const ScanFailed& i_result);

 private:
  // Posts the check of the next file's cache, or starts reading once all are
  // checked.
  void checkOrRead();

  // Has the pipeline read on.
  void readNext();

  // What the JournalWatcher found of a cache another engine writes.
  void journalGrew(JournalGrew i_news);
  void writerGone(WriterGone i_news);

  // Adds to the list the blocks that the pipeline can give now, and lets the
  // panels and the rechecks know.
  void addReady();

  // Reports the end of the load, once everything is read and added.
  void finishIfComplete();

  // Goes on with the rechecks, then lets the panels take what is ready.
  void recheckAndAdvance();

  // Lets the panels take what is ready for them.
  void advancePanels();

  // What a panel may still wait for.
  PanelOutlook outlook() const;

  // Reports how far the load has got, in a file of i_fileSize bytes.
  void publishProgress(const uint64_t i_fileSize);

  uint32_t fileCount() const { return static_cast<uint32_t>(m_refs.size()); }

  // The parts refer to the members above them.
  RunContext m_context;
  Ports m_ports;
  // Apart, so that a failed load can still serve rows and recheck blocks.
  GatedExecutor m_loadWorkers;
  GatedExecutor m_recheckWorkers;
  GatedExecutor m_rowWorkers;
  GatedExecutor m_scanWorkers;
  GatedExecutor m_followWorkers;  // the tasks that follow caches
  std::vector<ports::FileRef> m_refs;
  FileCaches m_caches;
  BlockList m_blocks;
  PanelSet m_panels;
  LoadPipeline m_pipeline;
  Recheck m_recheck;
  Scans m_scans;
};

}  // namespace iv::logcat
