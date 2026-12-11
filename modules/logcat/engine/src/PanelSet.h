#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <vector>

#include "BlockList.h"
#include "PanelState.h"
#include "RunContext.h"
#include "WorkerResult.h"
#include "cache/CacheFolders.h"
#include "iv/base/Error.h"
#include "iv/logcat/api/Panel.h"
#include "iv/logcat/api/Request.h"
#include "iv/ports/Executor.h"
#include "iv/ports/FileSystem.h"

namespace iv::logcat {

// What a panel may still wait for, as the run is now.
struct PanelOutlook {
  bool loading = false;     // the load may still add blocks
  bool rechecking = false;  // stale blocks may still be checked
};

// The panels of a run. Each takes the blocks of the list that are current for
// its layers, in order, and serves fetches from the rows it has.
class PanelSet {
 public:
  // The panels start with no rows. i_context, i_blocks, i_files, i_paths and
  // i_workers must outlive this object.
  PanelSet(RunContext& i_context, const BlockList& i_blocks,
           ports::FileSystem& i_files,
           const std::vector<std::filesystem::path>& i_paths,
           std::shared_ptr<const CacheFolders> i_folders,
           ports::Executor& i_workers);
  PanelSet(const PanelSet&) = delete;
  PanelSet& operator=(const PanelSet&) = delete;

  // There is nothing to load: a panel has all it will ever have, and a fetch
  // of a line is not kept waiting for one.
  void finishAll();

  // The layers changed, from this one up: a panel that shows it starts again.
  // What it was doing is dropped with its events.
  void restart(const Layer i_changed);

  void publishProgress(const Panel i_panel);

  // A block was added to the list.
  void blockAdded(const BlockChange& i_change);

  // A capture's tail was replaced by a longer one.
  void tailReplaced(const BlockChange& i_change);

  // A block was checked again.
  void blockRechecked(const BlockChange& i_change);

  // Lets each panel take the blocks that are ready for it, say whether it has
  // finished, and answer a waiting fetch.
  void advance(const std::shared_ptr<Run>& i_owner,
               const PanelOutlook& i_outlook);

  // Answers with RowsReady, once no earlier fetch is being read and the line
  // asked for is there. It replaces a fetch of the panel that is still waiting.
  void fetch(const std::shared_ptr<Run>& i_owner, const FetchRows& i_request,
             const PanelOutlook& i_outlook);

  // Answers with CopyReady, with rows of a panel.
  void copy(const std::shared_ptr<Run>& i_owner, const FetchCopy& i_request,
            const PanelOutlook& i_outlook);

  void rowsRead(RowsRead i_result, const PanelOutlook& i_outlook);

  // Reports to each panel that shows i_from, or a layer above it, that blocks
  // of a file are missing from it.
  void publishError(const Layer i_from, const uint32_t i_file,
                    const base::Error& i_error);

  // Reports an error to each panel that has not finished.
  void publishUnfinished(const base::Error& i_error);

  // The number of blocks the log panel has taken.
  uint64_t shownBlocks() const;

 private:
  // The lines of a block that a panel has to check, if the block is ready for
  // it: those that passed the layer below its top layer.
  uint64_t readyLines(const Layer i_top, const LayeredBlock& i_block) const;

  // The panel as it starts: with no rows, and at this view.
  PanelState makePanel(const Panel i_panel, const uint64_t i_view) const;

  // Posts the next read of rows of a panel, if its view has one.
  void fetchNext(const std::shared_ptr<Run>& i_owner, const Panel i_panel,
                 const PanelOutlook& i_outlook);

  RunContext& m_context;
  const BlockList& m_blocks;
  ports::FileSystem& m_files;
  const std::vector<std::filesystem::path>& m_paths;
  std::shared_ptr<const CacheFolders> m_folders;
  ports::Executor& m_workers;
  std::vector<PanelState> m_panels;  // one per Panel
};

}  // namespace iv::logcat
