#include "PanelSet.h"

#include <algorithm>
#include <utility>

#include "EngineTask.h"

namespace iv::logcat {
namespace {

// Whether a panel with this limit covers the block at this index.
bool isCovered(const PanelState& i_panel, const size_t i_index) {
  return !i_panel.limit || i_index < *i_panel.limit;
}

}  // namespace

PanelSet::PanelSet(RunContext& i_context, const BlockList& i_blocks,
                   ports::FileSystem& i_files,
                   const std::vector<std::filesystem::path>& i_paths,
                   std::shared_ptr<const CacheFolders> i_folders,
                   ports::Executor& i_workers)
    : m_context(i_context),
      m_blocks(i_blocks),
      m_files(i_files),
      m_paths(i_paths),
      m_folders(std::move(i_folders)),
      m_workers(i_workers) {
  for (uint8_t panel = 0U; panel < PANEL_MAX; ++panel) {
    m_panels.push_back(makePanel(static_cast<Panel>(panel), 0U));
  }
}

void PanelSet::finishAll() {
  for (PanelState& panel : m_panels) {
    panel.finished = true;
  }
}

void PanelSet::restart(const Layer i_changed) {
  for (uint8_t index = 0U; index < PANEL_MAX; ++index) {
    const Panel panel = static_cast<Panel>(index);
    if (Panels::topLayer(panel) >= i_changed) {
      m_panels[index] = makePanel(panel, m_panels[index].view + 1U);
      publishProgress(panel);
    }
  }
}

void PanelSet::publishProgress(const Panel i_panel) {
  const PanelState& panel = m_panels[i_panel];
  m_context.events.publish(PanelProgress{
      m_context.number, i_panel, panel.view, panel.rows.rowCount(),
      panel.linesChecked, panel.linesToCheck});
}

void PanelSet::blockAdded(const BlockChange& i_change) {
  for (uint8_t panel = 0U; panel < PANEL_MAX; ++panel) {
    PanelState& state = m_panels[panel];
    if (isCovered(state, i_change.index)) {
      state.linesToCheck += readyLines(
          Panels::topLayer(static_cast<Panel>(panel)), *i_change.after);
    }
  }
}

void PanelSet::tailReplaced(const BlockChange& i_change) {
  const size_t index = i_change.index;
  const LayeredBlock& next = *i_change.after;
  for (uint8_t panel = 0U; panel < PANEL_MAX; ++panel) {
    PanelState& state = m_panels[panel];
    const Layer top = Panels::topLayer(static_cast<Panel>(panel));
    if (isCovered(state, index)) {
      state.linesToCheck -= readyLines(top, *i_change.before);
      state.linesToCheck += readyLines(top, next);
    }
    if (state.added <= index) {
      continue;
    }
    if (LayeredBlocks::firstStale(next, *m_context.layers) > top) {
      // A panel that took the old one takes this one in its place.
      state.rows.replaceLast(std::make_shared<const FilteredBlock>(
          LayeredBlocks::filtered(next, top)));
      state.linesChecked =
          state.linesChecked - state.lastChecked + next.counts[top - 1U];
      state.lastChecked = next.counts[top - 1U];
    } else {
      // The panel has the tail as it was checked for its layers, and this one
      // was checked for older ones. The panel gives its tail back, and takes
      // the new one when it has been checked again: it would else be left with
      // the lines of before, and the blocks after it would not follow.
      state.rows.removeLast(next.position.fileIndex);
      state.linesChecked -= state.lastChecked;
      state.lastChecked = 0U;
      state.added = index;
    }
    publishProgress(static_cast<Panel>(panel));
  }
}

void PanelSet::blockRechecked(const BlockChange& i_change) {
  for (uint8_t panel = 0U; panel < PANEL_MAX; ++panel) {
    PanelState& state = m_panels[panel];
    if (isCovered(state, i_change.index)) {
      const Layer top = Panels::topLayer(static_cast<Panel>(panel));
      state.linesToCheck -= readyLines(top, *i_change.before);
      state.linesToCheck += readyLines(top, *i_change.after);
    }
  }
}

void PanelSet::advance(const std::shared_ptr<Run>& i_owner,
                       const PanelOutlook& i_outlook) {
  for (uint8_t index = 0U; index < PANEL_MAX; ++index) {
    const Panel panel = static_cast<Panel>(index);
    PanelState& state = m_panels[index];
    const Layer top = Panels::topLayer(panel);
    // A panel takes no block that starts at or after its limit.
    // The limit is below the block count here, so it fits a size_t.
    const size_t end = state.limit ? static_cast<size_t>(std::min<uint64_t>(
                                         *state.limit, m_blocks.size()))
                                   : m_blocks.size();
    while (state.added < end &&
           LayeredBlocks::firstStale(*m_blocks.at(state.added),
                                     *m_context.layers) > top) {
      const LayeredBlock& block = *m_blocks.at(state.added);
      state.rows.add(std::make_shared<const FilteredBlock>(
          LayeredBlocks::filtered(block, top)));
      state.linesChecked += block.counts[top - 1U];
      state.lastChecked = block.counts[top - 1U];
      ++state.added;
      publishProgress(panel);
    }
    // Done once nothing more can come: the limit is reached, or the load has
    // caught up with it. A stream goes on after, and so does the panel.
    const bool atLimit = state.limit && *state.limit <= m_blocks.size();
    if (!state.finished && state.added == end &&
        (atLimit || !i_outlook.loading)) {
      state.finished = true;
      m_context.events.publish(
          PanelFinished{m_context.number, panel, state.view});
    }
    fetchNext(i_owner, panel, i_outlook);
  }
}

void PanelSet::fetch(const std::shared_ptr<Run>& i_owner,
                     const FetchRows& i_request,
                     const PanelOutlook& i_outlook) {
  m_panels[i_request.panel].rows.fetch(i_request);
  fetchNext(i_owner, i_request.panel, i_outlook);
}

void PanelSet::copy(const std::shared_ptr<Run>& i_owner,
                    const FetchCopy& i_request, const PanelOutlook& i_outlook) {
  m_panels[i_request.from].rows.copy(i_request);
  fetchNext(i_owner, i_request.from, i_outlook);
}

void PanelSet::rowsRead(RowsRead i_result, const PanelOutlook& i_outlook) {
  PanelState& panel = m_panels[i_result.panel];
  if (i_result.view != panel.view) {
    return;  // of a panel that has started again: nobody wants it
  }
  panel.rows.done(std::move(i_result.reader));
  const RowSelection& selection = i_result.selection;
  RowBatch& batch = i_result.batch;
  for (Row& row : batch.rows) {
    row.lineNumber = m_blocks.fileStart(row.id.segment) + row.id.line;
  }
  if (batch.error) {
    if (i_result.panel == PANEL_LOG) {
      m_context.events.publish(EngineError{m_context.number,
                                           batch.error->fileIndex,
                                           std::move(batch.error->error)});
    } else {
      m_context.events.publish(PanelError{m_context.number, i_result.panel,
                                          panel.view, batch.error->fileIndex,
                                          std::move(batch.error->error)});
    }
  }
  if (selection.forCopy) {
    m_context.events.publish(
        CopyReady{m_context.number, selection.ticket, std::move(batch.rows)});
  } else {
    m_context.events.publish(
        RowsReady{m_context.number, i_result.panel, panel.view,
                  selection.firstRow, selection.rowCount, selection.anchorRow,
                  std::move(batch.rows), selection.ticket});
  }
  fetchNext(i_result.owner, i_result.panel, i_outlook);
}

void PanelSet::publishError(const Layer i_from, const uint32_t i_file,
                            const base::Error& i_error) {
  for (uint8_t index = 0U; index < PANEL_MAX; ++index) {
    const Panel panel = static_cast<Panel>(index);
    if (Panels::topLayer(panel) >= i_from) {
      m_context.events.publish(PanelError{
          m_context.number, panel, m_panels[index].view, i_file, i_error});
    }
  }
}

void PanelSet::publishUnfinished(const base::Error& i_error) {
  for (uint8_t index = 0U; index < PANEL_MAX; ++index) {
    const PanelState& panel = m_panels[index];
    if (!panel.finished) {
      m_context.events.publish(PanelError{m_context.number,
                                          static_cast<Panel>(index), panel.view,
                                          std::nullopt, i_error});
    }
  }
}

uint64_t PanelSet::shownBlocks() const { return m_panels[PANEL_LOG].added; }

uint64_t PanelSet::readyLines(const Layer i_top,
                              const LayeredBlock& i_block) const {
  // The block must be current for the layers below the top one.
  return LayeredBlocks::firstStale(i_block, *m_context.layers) >= i_top
             ? i_block.counts[i_top - 1U]
             : 0U;
}

PanelState PanelSet::makePanel(const Panel i_panel,
                               const uint64_t i_view) const {
  const Layer top = Panels::topLayer(i_panel);
  PanelState panel{
      .view = i_view,
      .rows = RowView(static_cast<uint32_t>(m_paths.size()),
                      std::make_unique<RowReader>(m_files, m_paths, m_folders)),
      .limit = m_context.layers->limits[top]};
  for (size_t index = 0U; index < m_blocks.size(); ++index) {
    if (isCovered(panel, index)) {
      panel.linesToCheck += readyLines(top, *m_blocks.at(index));
    }
  }
  return panel;
}

void PanelSet::fetchNext(const std::shared_ptr<Run>& i_owner,
                         const Panel i_panel, const PanelOutlook& i_outlook) {
  PanelState& panel = m_panels[i_panel];
  // Whether rows may still be added to the panel, so that a fetch of a line
  // waits for it.
  const bool mayGrow = !panel.finished && i_outlook.rechecking;
  std::optional<RowJob> job =
      panel.rows.next(mayGrow ? ROW_GROWTH_OPEN : ROW_GROWTH_DONE);
  if (job) {
    m_workers.post(std::make_unique<RowTask>(
        m_context.looper, i_owner, std::move(job->reader),
        std::move(job->selection), i_panel, panel.view));
  }
}

}  // namespace iv::logcat
