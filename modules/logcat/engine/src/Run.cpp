#include "Run.h"

#include <algorithm>
#include <cassert>
#include <utility>

#include "BlockProcessor.h"
#include "CaptureReader.h"
#include "EngineTask.h"
#include "FileSetReader.h"
#include "RunTasks.h"

namespace iv::logcat {
namespace {

// Whether a panel with this limit covers the block at this index.
bool isCovered(const PanelState& i_panel, const size_t i_index) {
  return !i_panel.limit || i_index < *i_panel.limit;
}

}  // namespace

Run::Run(const uint64_t i_number, std::vector<std::filesystem::path> i_paths,
         std::shared_ptr<const LayerSet> i_layers, const Ports i_ports,
         std::shared_ptr<Looper> i_looper, EventSink& i_events,
         const EngineSettings& i_settings,
         const std::optional<CaptureExtent> i_capture)
    : m_number(i_number),
      m_ports(i_ports),
      m_looper(std::move(i_looper)),
      m_events(&i_events),
      m_loadWorkers(&i_ports.executor),
      m_recheckWorkers(&i_ports.executor),
      m_rowWorkers(&i_ports.executor),
      m_freeBuffers(i_settings.bufferCount),
      m_bufferCount(i_settings.bufferCount),
      m_paths(std::move(i_paths)),
      m_layers(std::move(i_layers)),
      m_capture(i_capture),
      m_fileCount(static_cast<uint32_t>(m_paths.size())),
      m_fileStarts(m_fileCount) {
  assert(i_settings.bufferCount > 0U);
  if (m_capture) {
    assert(m_paths.size() == 1U);
    m_catchUpSize = m_capture->size;
    m_reader = std::make_unique<CaptureReader>(i_ports.files, m_paths.front(),
                                               i_settings.blockSize);
  } else if (m_paths.empty()) {
    m_blockCount = 0U;  // there is nothing to load
  } else {
    m_reader = std::make_unique<FileSetReader>(i_ports.files, m_paths,
                                               i_settings.blockSize);
  }
  if (!m_paths.empty()) {
    m_rereader = std::make_unique<BlockRereader>(i_ports.files, m_paths);
  }
  for (uint8_t panel = 0U; panel < PANEL_MAX; ++panel) {
    m_panels.push_back(makePanel(static_cast<Panel>(panel), 0U));
  }
  // With nothing to load, a panel has all it will ever have: a fetch of a line
  // is not kept waiting for one.
  if (m_blockCount == 0U) {
    for (PanelState& panel : m_panels) {
      panel.finished = true;
    }
  }
}

void Run::start() {
  publishProgress(PANEL_LOG);
  readNext();
  advancePanels();
}

void Run::grow(const CaptureExtent& i_capture) {
  if (!m_capture) {
    return;
  }
  m_capture = i_capture;
  readNext();
  advancePanels();
}

void Run::detach() {
  m_events = &m_nullEvents;
  m_loadWorkers = &m_nullWorkers;
  m_recheckWorkers = &m_nullWorkers;
  m_rowWorkers = &m_nullWorkers;
}

void Run::fail(base::Error i_error) {
  m_loadWorkers = &m_nullWorkers;
  m_events->publish(EngineError{m_number, std::nullopt, std::move(i_error)});
  advancePanels();  // a fetch may be waiting for a line that will not come
}

void Run::copy(const FetchCopy& i_request) {
  m_panels[i_request.from].rows.copy(i_request);
  fetchNext(i_request.from);
}

void Run::fetch(const FetchRows& i_request) {
  m_panels[i_request.panel].rows.fetch(i_request);
  fetchNext(i_request.panel);
}

void Run::setLayer(std::shared_ptr<const LayerSet> i_layers) {
  const Layer changed = LayerSets::lowestChanged(*m_layers, *i_layers);
  m_layers = std::move(i_layers);
  // A panel that shows the layer, or one above it, starts again. What it was
  // doing is dropped with its events.
  for (uint8_t index = 0U; index < PANEL_MAX; ++index) {
    const Panel panel = static_cast<Panel>(index);
    if (Panels::topLayer(panel) >= changed) {
      m_panels[index] = makePanel(panel, m_panels[index].view + 1U);
      publishProgress(panel);
    }
  }
  // The blocks are looked at again, from the first. A failure ends with the
  // layers that met it.
  m_recheckNext = 0U;
  m_failedFile.reset();
  if (m_recheckFailed) {
    m_recheckFailed = false;
    m_recheckCount = 0U;
    m_recheckBuffers.clear();
    if (!m_paths.empty()) {
      m_rereader = std::make_unique<BlockRereader>(m_ports.files, m_paths);
    }
  }
  recheckNext();
  advancePanels();
}

uint64_t Run::shownBlocks() const { return m_panels[PANEL_LOG].added; }

void Run::on(BlockLoaded i_result) {
  m_reader = std::move(i_result.reader);
  // The number is given now, so that a read without a block leaves no gap.
  m_loadWorkers->post(std::make_unique<ParseTask>(
      m_looper, m_nextNumber++, std::move(i_result), m_layers));
  readNext();
}

void Run::on(ReadFailed i_result) {
  m_reader = std::move(i_result.reader);
  m_freeBuffers.push_back(std::move(i_result.buffer));
  m_events->publish(EngineError{m_number, i_result.error.fileIndex,
                                std::move(i_result.error.error)});
  // A capture that failed gives nothing more, so no line is waited for.
  m_catchUpSize = 0U;
  readNext();
  advancePanels();
}

void Run::on(ReadDone i_result) {
  m_freeBuffers.push_back(std::move(i_result.buffer));
  if (m_capture) {
    m_reader = std::move(i_result.reader);
    m_drainedSize = m_askedSize;
    readNext();
  } else {
    m_blockCount = m_nextNumber;
    finishIfComplete();
  }
  advancePanels();
}

void Run::on(BlockParsed i_result) {
  m_freeBuffers.push_back(std::move(i_result.buffer));
  m_early.emplace(i_result.number,
                  EarlyBlock{std::move(i_result.block), i_result.fileSize});
  while (m_early.contains(m_commitNumber)) {
    commit(std::move(m_early.extract(m_commitNumber).mapped()));
    ++m_commitNumber;
  }
  // The block may have been parsed with layers that are no longer the newest.
  recheckNext();
  advancePanels();
  finishIfComplete();
  readNext();
}

void Run::on(RowsRead i_result) {
  PanelState& panel = m_panels[i_result.panel];
  if (i_result.view != panel.view) {
    return;  // of a panel that has started again: nobody wants it
  }
  panel.rows.done(std::move(i_result.reader));
  const RowSelection& selection = i_result.selection;
  RowBatch& batch = i_result.batch;
  for (Row& row : batch.rows) {
    row.lineNumber = m_fileStarts[row.id.segment] + row.id.line;
  }
  if (batch.error) {
    if (i_result.panel == PANEL_LOG) {
      m_events->publish(EngineError{m_number, batch.error->fileIndex,
                                    std::move(batch.error->error)});
    } else {
      m_events->publish(PanelError{m_number, i_result.panel, panel.view,
                                   batch.error->fileIndex,
                                   std::move(batch.error->error)});
    }
  }
  if (selection.forCopy) {
    m_events->publish(
        CopyReady{m_number, selection.ticket, std::move(batch.rows)});
  } else {
    m_events->publish(RowsReady{m_number, i_result.panel, panel.view,
                                selection.firstRow, selection.rowCount,
                                selection.anchorRow, std::move(batch.rows),
                                selection.ticket});
  }
  fetchNext(i_result.panel);
}

void Run::on(const LoadFailed& i_result) { fail(i_result.error); }

void Run::on(RecheckRead i_result) {
  m_rereader = std::move(i_result.reader);
  m_recheckWorkers->post(
      std::make_unique<RecheckTask>(m_looper, std::move(i_result)));
  recheckNext();
  advancePanels();
}

void Run::on(RecheckReadFailed i_result) {
  m_rereader = std::move(i_result.reader);
  if (m_recheckCount > 0U) {
    --m_recheckCount;
  }
  m_recheckBuffers.push_back(std::move(i_result.buffer));
  // Unless newer layers came meanwhile, whose scan will look at it again.
  if (LayerSets::lowestChanged(*i_result.layers, *m_layers) == LAYER_MAX) {
    const LayeredBlock& block = *i_result.block;
    const Layer from = LayeredBlocks::firstStale(block, *m_layers);
    const uint32_t file = block.position.fileIndex;
    setUnread(i_result.index, block, *m_layers);
    // The rest of the file is passed over, so it is reported once.
    if (m_failedFile != file) {
      m_failedFile = file;
      for (uint8_t index = 0U; index < PANEL_MAX; ++index) {
        const Panel panel = static_cast<Panel>(index);
        if (Panels::topLayer(panel) >= from) {
          m_events->publish(PanelError{m_number, panel, m_panels[index].view,
                                       file, i_result.error});
        }
      }
    }
  }
  recheckNext();
  advancePanels();
}

void Run::on(BlockRechecked i_result) {
  if (m_recheckCount > 0U) {
    --m_recheckCount;
  }
  m_recheckBuffers.push_back(std::move(i_result.buffer));
  // A result of layers that have been replaced is dropped. The scan that came
  // with the newer ones looks at the block again.
  if (LayerSets::lowestChanged(*i_result.layers, *m_layers) == LAYER_MAX) {
    setBlock(i_result.index,
             std::make_shared<const LayeredBlock>(std::move(i_result.block)));
  }
  recheckNext();
  advancePanels();
}

void Run::on(const RecheckFailed& i_result) { failRechecks(i_result.error); }

void Run::readNext() {
  if (!m_reader) {
    return;  // a read is under way, or all is read
  }
  if (m_capture && m_drainedSize == m_capture->size) {
    if (m_capture->ended) {
      m_reader.reset();
      m_blockCount = m_nextNumber;
      finishIfComplete();
    }
    return;  // the capture may still grow
  }
  if (m_freeBuffers.empty()) {
    return;
  }
  if (m_capture) {
    m_askedSize = m_capture->size;
    m_reader->extendTo(m_askedSize);
  }
  ReadBuffer buffer = std::move(m_freeBuffers.back());
  m_freeBuffers.pop_back();
  m_loadWorkers->post(std::make_unique<ReadTask>(
      m_looper, shared_from_this(), std::move(m_reader), std::move(buffer)));
}

void Run::commit(EarlyBlock i_early) {
  LayeredBlock& block = i_early.block;
  // Files are added in order, so a new index means the next file.
  if (block.position.fileIndex != m_fileIndex) {
    m_fileIndex = block.position.fileIndex;
    m_fileLines = 0U;
    m_fileStarts[m_fileIndex] = m_lineCount;
  }
  block.position.firstLine = m_fileLines;
  m_fileLines += block.lines->lineCount();
  m_lineCount += block.lines->lineCount();
  m_addedSize = block.position.offset + block.byteCount;

  const LoadProgress progress{
      m_number,         m_fileIndex,
      m_fileCount,      block.position.offset + block.byteCount,
      i_early.fileSize, m_lineCount};
  const size_t index = m_blocks.size();
  m_blocks.push_back(std::make_shared<const LayeredBlock>(std::move(block)));
  for (uint8_t panel = 0U; panel < PANEL_MAX; ++panel) {
    PanelState& state = m_panels[panel];
    if (isCovered(state, index)) {
      state.linesToCheck += readyLines(
          Panels::topLayer(static_cast<Panel>(panel)), *m_blocks[index]);
    }
  }
  m_events->publish(progress);
}

void Run::finishIfComplete() {
  if (m_blockCount != m_commitNumber) {
    return;
  }
  // A finished load needs its rows, not the memory it read them with.
  m_freeBuffers.clear();
  m_freeBuffers.shrink_to_fit();
  m_events->publish(LoadFinished{m_number});
  advancePanels();  // the panels that were waiting for the end may finish
}

bool Run::isLoading() const {
  if (m_loadWorkers == &m_nullWorkers) {
    return false;
  }
  if (m_capture) {
    return m_addedSize < m_catchUpSize;
  }
  return m_blockCount != m_commitNumber;
}

void Run::recheckNext() {
  if (m_recheckFailed) {
    return;
  }
  while (m_recheckNext < m_blocks.size()) {
    const std::shared_ptr<const LayeredBlock> block = m_blocks[m_recheckNext];
    const Layer from = LayeredBlocks::firstStale(*block, *m_layers);
    if (from == LAYER_MAX) {
      ++m_recheckNext;
      continue;
    }
    const LayerRules rules = BlockProcessor::rulesOf(*m_layers, m_recheckNext);
    if (block->position.fileIndex == m_failedFile) {
      setUnread(m_recheckNext, *block, *m_layers);
    } else if (!BlockProcessor::needsBytes(*block, from, rules)) {
      // What the layers let through is known without reading the block.
      setBlock(m_recheckNext,
               std::make_shared<const LayeredBlock>(BlockProcessor::evaluate(
                   *block, {}, from, rules, m_layers->versions)));
    } else if (m_rereader && m_recheckCount < m_bufferCount) {
      ReadBuffer buffer;
      if (!m_recheckBuffers.empty()) {
        buffer = std::move(m_recheckBuffers.back());
        m_recheckBuffers.pop_back();
      }
      ++m_recheckCount;
      m_recheckWorkers->post(std::make_unique<RecheckReadTask>(
          m_looper, shared_from_this(), std::move(m_rereader),
          std::move(buffer), m_recheckNext, block, m_layers));
    } else {
      return;  // the reader or a buffer is busy: come back when it is free
    }
    ++m_recheckNext;
  }
  if (m_recheckCount == 0U) {
    // Nothing is being read again, so what it read with is not needed.
    m_recheckBuffers.clear();
    m_recheckBuffers.shrink_to_fit();
  }
}

void Run::setBlock(const size_t i_index,
                   std::shared_ptr<const LayeredBlock> i_block) {
  for (uint8_t panel = 0U; panel < PANEL_MAX; ++panel) {
    PanelState& state = m_panels[panel];
    if (isCovered(state, i_index)) {
      const Layer top = Panels::topLayer(static_cast<Panel>(panel));
      state.linesToCheck -= readyLines(top, *m_blocks[i_index]);
      state.linesToCheck += readyLines(top, *i_block);
    }
  }
  m_blocks[i_index] = std::move(i_block);
}

void Run::setUnread(const size_t i_index, const LayeredBlock& i_block,
                    const LayerSet& i_layers) {
  const Layer from = LayeredBlocks::firstStale(i_block, i_layers);
  LayerRules rules = BlockProcessor::rulesOf(i_layers, i_index);
  for (uint8_t layer = from; layer < LAYER_MAX; ++layer) {
    rules[layer].covers = false;
  }
  setBlock(i_index,
           std::make_shared<const LayeredBlock>(BlockProcessor::evaluate(
               i_block, {}, from, rules, i_layers.versions)));
}

void Run::failRechecks(const base::Error& i_error) {
  if (m_recheckFailed) {
    return;
  }
  m_recheckFailed = true;
  for (uint8_t index = 0U; index < PANEL_MAX; ++index) {
    const PanelState& panel = m_panels[index];
    if (!panel.finished) {
      m_events->publish(PanelError{m_number, static_cast<Panel>(index),
                                   panel.view, std::nullopt, i_error});
    }
  }
  advancePanels();  // fetches that waited for rows that will not come
}

uint64_t Run::readyLines(const Layer i_top, const LayeredBlock& i_block) const {
  // The block must be current for the layers below the top one.
  return LayeredBlocks::firstStale(i_block, *m_layers) >= i_top
             ? i_block.counts[i_top - 1U]
             : 0U;
}

PanelState Run::makePanel(const Panel i_panel, const uint64_t i_view) const {
  const Layer top = Panels::topLayer(i_panel);
  PanelState panel{.view = i_view,
                   .rows = RowView(m_fileCount, std::make_unique<RowReader>(
                                                    m_ports.files, m_paths)),
                   .limit = m_layers->limits[top]};
  for (size_t index = 0U; index < m_blocks.size(); ++index) {
    if (isCovered(panel, index)) {
      panel.linesToCheck += readyLines(top, *m_blocks[index]);
    }
  }
  return panel;
}

void Run::publishProgress(const Panel i_panel) const {
  const PanelState& panel = m_panels[i_panel];
  m_events->publish(PanelProgress{m_number, i_panel, panel.view,
                                  panel.rows.rowCount(), panel.linesChecked,
                                  panel.linesToCheck});
}

void Run::advancePanels() {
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
           LayeredBlocks::firstStale(*m_blocks[state.added], *m_layers) > top) {
      const LayeredBlock& block = *m_blocks[state.added];
      state.rows.add(std::make_shared<const FilteredBlock>(
          LayeredBlocks::filtered(block, top)));
      state.linesChecked += block.counts[top - 1U];
      ++state.added;
      publishProgress(panel);
    }
    // Done once nothing more can come: the limit is reached, or the load has
    // caught up with it. A stream goes on after, and so does the panel.
    const bool atLimit = state.limit && *state.limit <= m_blocks.size();
    if (!state.finished && state.added == end && (atLimit || !isLoading())) {
      state.finished = true;
      m_events->publish(PanelFinished{m_number, panel, state.view});
    }
    fetchNext(panel);
  }
}

void Run::fetchNext(const Panel i_panel) {
  PanelState& panel = m_panels[i_panel];
  std::optional<RowJob> job =
      panel.rows.next(mayGrow(panel) ? ROW_GROWTH_OPEN : ROW_GROWTH_DONE);
  if (job) {
    m_rowWorkers->post(std::make_unique<RowTask>(
        m_looper, shared_from_this(), std::move(job->reader),
        std::move(job->selection), i_panel, panel.view));
  }
}

bool Run::mayGrow(const PanelState& i_panel) const {
  return !i_panel.finished && !m_recheckFailed &&
         m_recheckWorkers != &m_nullWorkers;
}

}  // namespace iv::logcat
