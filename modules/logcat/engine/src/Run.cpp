#include "Run.h"

#include <algorithm>
#include <cassert>
#include <chrono>
#include <utility>

#include "BlockProcessor.h"
#include "CaptureReader.h"
#include "EngineTask.h"
#include "RunTasks.h"
#include "cache/CacheCheck.h"
#include "iv/base/Log.h"
#include "iv/base/PathText.h"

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
      m_followPeriod(i_settings.followPeriod),
      m_paths(std::move(i_paths)),
      m_layers(std::move(i_layers)),
      m_capture(i_capture),
      m_fileCount(static_cast<uint32_t>(m_paths.size())),
      m_fileStarts(m_fileCount) {
  m_caches = std::make_shared<CacheFolders>(m_fileCount);
  m_fileCaches.resize(m_fileCount);
  assert(i_settings.bufferCount > 0U);
  if (m_capture) {
    assert(m_paths.size() == 1U);
    m_catchUpSize = m_capture->size;
    m_tails = i_settings.useCache && i_ports.caches != nullptr &&
              startCaptureCache(*i_ports.caches);
    m_reader = std::make_unique<CaptureReader>(i_ports.files, m_paths.front(),
                                               i_settings.blockSize, m_tails);
  } else if (m_paths.empty()) {
    m_blockCount = 0U;  // there is nothing to load
  } else {
    auto plans = std::make_unique<PlanSource>(i_ports.files, m_paths,
                                              i_settings.blockSize);
    m_plans = plans.get();
    m_reader = std::move(plans);
    m_usesCaches = i_settings.useCache && i_ports.caches != nullptr;
  }
  if (!m_paths.empty()) {
    m_rereader =
        std::make_unique<BlockRereader>(i_ports.files, m_paths, m_caches);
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

bool Run::startCaptureCache(ports::CacheStore& i_caches) {
  const std::filesystem::path& path = m_paths.front();
  const auto fileIdentity = m_ports.files.identity(path);
  if (!fileIdentity) {
    return false;
  }
  const std::string identity = CacheCheck::keyOf(*fileIdentity);
  std::shared_ptr<ports::CacheFolder> folder = i_caches.open(path, identity);
  if (!folder) {
    return false;
  }
  std::unique_ptr<ports::WriterLock> lock = folder->tryLock();
  if (!lock) {
    return false;
  }
  auto writer = CacheWriter::create(std::move(lock), *folder, identity);
  if (!writer) {
    IV_LOG_WARNING("no cache for the capture {}: {}",
                   base::PathText::utf8(path), writer.error().message);
    return false;
  }
  (*m_caches)[0] = std::move(folder);
  FileCache& cache = m_fileCaches[0];
  cache.state = CACHE_STATE_BUILT;
  cache.identity = identity;
  cache.writer = std::move(*writer);
  cache.writes = true;
  return true;
}

void Run::start() {
  publishProgress(PANEL_LOG);
  if (m_usesCaches) {
    checkNext();
  } else {
    if (m_plans != nullptr) {
      m_checked = m_fileCount;
      m_events->publish(CacheChecked{
          m_number, std::vector<CacheState>(m_fileCount, CACHE_STATE_TEXT)});
    }
    readNext();
  }
  advancePanels();
}

void Run::checkNext() {
  if (m_checked < m_fileCount) {
    m_events->publish(CacheChecking{m_number, m_checked, m_fileCount});
    m_loadWorkers->post(std::make_unique<CheckTask>(
        m_looper, shared_from_this(), m_ports.files, *m_ports.caches,
        m_paths[m_checked], m_checked));
    return;
  }
  std::vector<CacheState> states;
  for (const FileCache& cache : m_fileCaches) {
    states.push_back(cache.state);
  }
  m_events->publish(CacheChecked{m_number, std::move(states)});
  readNext();
}

void Run::on(FileChecked i_result) {
  const uint32_t file = i_result.fileIndex;
  FileCheck& check = i_result.check;
  FileCache& cache = m_fileCaches[file];
  cache.state = check.state;
  cache.identity = check.identity;
  cache.writer = std::move(check.writer);
  cache.writes = cache.writer != nullptr;
  (*m_caches)[file] = check.folder;

  FilePlan plan;
  plan.folder = check.folder;
  for (const BlockRecord& record : check.records) {
    plan.records.push_back(std::make_shared<const BlockRecord>(record));
  }
  if (check.state == CACHE_STATE_SEALED) {
    plan.textAfter = false;
  } else if (check.state == CACHE_STATE_FOLLOWED) {
    plan.following = true;
    plan.textAfter = false;
    cache.records = check.records;
    if (!m_watcher) {
      m_watcher =
          std::make_unique<JournalWatcher>(m_looper, m_number, m_followPeriod);
    }
    m_watcher->watch(file, check.folder, std::move(check.journal));
  } else if (cache.writes) {
    plan.splitDates = true;
  }
  m_plans->setPlan(file, std::move(plan));
  ++m_checked;
  checkNext();
  advancePanels();
}

void Run::on(JournalGrew i_input) {
  FileCache& cache = m_fileCaches.at(i_input.file);
  PlanUpdate& update = m_planUpdates[i_input.file];
  for (BlockRecord& record : i_input.records) {
    cache.records.push_back(record);
    update.records.push_back(
        std::make_shared<const BlockRecord>(std::move(record)));
  }
  update.sealed = update.sealed || i_input.sealed;
  m_waiting = false;
  readNext();
}

void Run::on(WriterGone i_input) {
  FileCache& cache = m_fileCaches.at(i_input.file);
  const std::shared_ptr<ports::CacheFolder>& folder =
      m_caches->at(i_input.file);
  IV_LOG_INFO("the writer of the cache of {} is gone: going on with it",
              base::PathText::utf8(m_paths.at(i_input.file)));
  auto writer = cache.records.empty()
                    ? CacheWriter::create(std::move(i_input.lock), *folder,
                                          cache.identity)
                    : CacheWriter::resume(std::move(i_input.lock), *folder,
                                          cache.identity, cache.records);
  if (writer) {
    cache.writer = std::move(*writer);
    cache.writes = true;
  } else {
    // The rest is read as text, and not kept.
    IV_LOG_WARNING("cannot go on with the cache of {}: {}",
                   base::PathText::utf8(m_paths.at(i_input.file)),
                   writer.error().message);
  }
  m_planUpdates[i_input.file].resume = true;
  m_waiting = false;
  readNext();
}

void Run::updatePlans() {
  if (m_plans == nullptr) {
    return;
  }
  for (auto& [file, update] : m_planUpdates) {
    m_plans->follow(file, std::move(update.records), update.sealed);
    if (update.resume) {
      m_plans->resume(file);
    }
  }
  m_planUpdates.clear();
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
      m_rereader =
          std::make_unique<BlockRereader>(m_ports.files, m_paths, m_caches);
    }
  }
  recheckNext();
  advancePanels();
}

uint64_t Run::shownBlocks() const { return m_panels[PANEL_LOG].added; }

void Run::on(UnitRead i_result) {
  m_reader = std::move(i_result.reader);
  if (i_result.byteCount == 0U) {
    // The end of a file that gave no block of text, so none of it is being
    // written: its cache is sealed now, and it adds no block.
    m_freeBuffers.push_back(std::move(i_result.buffer));
    sealCache(m_fileCaches.at(i_result.fileIndex), i_result.offset,
              m_paths.at(i_result.fileIndex));
    readNext();
    return;
  }
  // The number is given now, so that a read without a block leaves no gap.
  const uint64_t number = m_nextNumber++;
  // A tail takes the place of the block it covers, and a whole block that comes
  // after one takes it too. The next place is of the one after a whole block.
  const uint64_t index = m_nextIndex;
  if (!i_result.tail) {
    ++m_nextIndex;
  }
  if (i_result.packed) {
    m_loadWorkers->post(std::make_unique<DecodeTask>(
        m_looper, number, index, std::move(i_result), m_layers));
  } else {
    // A capture's tail is not kept: what comes after it, which has its lines
    // too, will be.
    const bool encode = !i_result.tail &&
                        i_result.fileIndex < m_fileCaches.size() &&
                        m_fileCaches[i_result.fileIndex].writes;
    m_loadWorkers->post(std::make_unique<BuildTask>(
        m_looper, number, index, std::move(i_result), m_layers, encode));
  }
  readNext();
}

void Run::on(BlockWritten i_result) {
  FileCache& cache = m_fileCaches.at(i_result.fileIndex);
  EarlyBlock& early = m_early.at(i_result.number);
  early.writing = false;
  early.encoded.reset();
  if (i_result.record) {
    early.block.packed =
        std::make_shared<const BlockRecord>(std::move(*i_result.record));
    if (i_result.sealed) {
      cache.writes = false;  // done: its lock is let go with the writer
    } else {
      cache.writer = std::move(i_result.writer);
    }
  } else {
    // The block is added from its text, and so is the rest of the file.
    IV_LOG_WARNING("cannot write the cache of {}: {}",
                   base::PathText::utf8(m_paths.at(i_result.fileIndex)),
                   i_result.record.error().message);
    cache.writes = false;
  }
  commitReady();
  recheckNext();
  advancePanels();
  finishIfComplete();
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
  if (i_result.reader->isWaiting()) {
    m_reader = std::move(i_result.reader);
    m_waiting = m_planUpdates.empty();
    readNext();
  } else if (m_capture) {
    m_reader = std::move(i_result.reader);
    m_drainedSize = m_askedSize;
    m_drainedEnded = m_askedEnded;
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
                  EarlyBlock{std::move(i_result.block), i_result.fileSize,
                             std::move(i_result.encoded), i_result.endsFile,
                             false, i_result.tail});
  commitReady();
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
  // Unless newer layers came meanwhile, whose scan will look at it again, or
  // the block was a capture's tail that has been replaced.
  if (LayerSets::lowestChanged(*i_result.layers, *m_layers) == LAYER_MAX &&
      isCurrent(i_result.index, *i_result.block)) {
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
  // with the newer ones looks at the block again. So is one of a capture's
  // tail that has been replaced since, which is looked at again too.
  if (LayerSets::lowestChanged(*i_result.layers, *m_layers) == LAYER_MAX &&
      isCurrent(i_result.index, i_result.block)) {
    setBlock(i_result.index,
             std::make_shared<const LayeredBlock>(std::move(i_result.block)));
  }
  recheckNext();
  advancePanels();
}

void Run::on(const RecheckFailed& i_result) { failRechecks(i_result.error); }

void Run::commitReady() {
  while (true) {
    const auto found = m_early.find(m_commitNumber);
    if (found == m_early.end()) {
      return;
    }
    EarlyBlock& early = found->second;
    if (early.writing) {
      return;
    }
    if (early.encoded) {
      FileCache& cache = m_fileCaches.at(early.block.position.fileIndex);
      if (cache.writes && cache.writer) {
        const LayeredBlock& block = early.block;
        const std::optional<uint64_t> sealAt =
            early.endsFile
                ? std::optional(block.position.offset + block.byteCount)
                : std::nullopt;
        early.writing = true;
        m_loadWorkers->post(std::make_unique<WriteTask>(
            m_looper, shared_from_this(), std::move(cache.writer),
            m_commitNumber, block.position.fileIndex, std::move(*early.encoded),
            sealAt));
        return;
      }
      if (cache.writes) {
        return;  // the writer is busy with a block before
      }
      early.encoded.reset();  // the cache was given up
    } else if (!early.block.packed && !early.tail) {
      // A block of text that was not encoded: the cache, which must have no
      // gap, ends before it.
      FileCache& cache = m_fileCaches.at(early.block.position.fileIndex);
      cache.writes = false;
    }
    commit(std::move(m_early.extract(m_commitNumber).mapped()));
    ++m_commitNumber;
  }
}

void Run::readNext() {
  if (!m_reader) {
    return;  // a read is under way, or all is read
  }
  if (m_usesCaches && m_checked < m_fileCount) {
    return;  // the plans are not all known yet
  }
  updatePlans();
  if (m_waiting) {
    return;  // until a followed cache grows
  }
  if (m_capture && m_drainedSize == m_capture->size &&
      (m_drainedEnded || !m_capture->ended)) {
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
    if (m_capture->ended) {
      m_reader->end();
      m_askedEnded = true;
    }
  }
  ReadBuffer buffer = std::move(m_freeBuffers.back());
  m_freeBuffers.pop_back();
  m_loadWorkers->post(std::make_unique<ReadTask>(
      m_looper, shared_from_this(), std::move(m_reader), std::move(buffer)));
}

void Run::commit(EarlyBlock i_early) {
  // A capture's tail is replaced by what comes after it: the same lines and
  // more.
  const bool replaces = m_lastIsTail;
  m_lastIsTail = i_early.tail;
  if (replaces) {
    replaceLast(std::move(i_early));
    return;
  }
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

void Run::replaceLast(EarlyBlock i_early) {
  LayeredBlock& block = i_early.block;
  const size_t index = m_blocks.size() - 1U;
  const std::shared_ptr<const LayeredBlock> old = m_blocks[index];
  assert(block.position.offset == old->position.offset);
  block.position.firstLine = old->position.firstLine;
  const uint64_t added = block.lines->lineCount() - old->lines->lineCount();
  m_fileLines += added;
  m_lineCount += added;
  m_addedSize = block.position.offset + block.byteCount;
  const auto next = std::make_shared<const LayeredBlock>(std::move(block));
  m_blocks[index] = next;
  for (uint8_t panel = 0U; panel < PANEL_MAX; ++panel) {
    PanelState& state = m_panels[panel];
    const Layer top = Panels::topLayer(static_cast<Panel>(panel));
    if (isCovered(state, index)) {
      state.linesToCheck -= readyLines(top, *old);
      state.linesToCheck += readyLines(top, *next);
    }
    if (state.added <= index) {
      continue;
    }
    if (LayeredBlocks::firstStale(*next, *m_layers) > top) {
      // A panel that took the old one takes this one in its place.
      state.rows.replaceLast(std::make_shared<const FilteredBlock>(
          LayeredBlocks::filtered(*next, top)));
      state.linesChecked =
          state.linesChecked - state.lastChecked + next->counts[top - 1U];
      state.lastChecked = next->counts[top - 1U];
    } else {
      // The panel has the tail as it was checked for its layers, and this one
      // was checked for older ones. The panel gives its tail back, and takes
      // the new one when it has been checked again: it would else be left with
      // the lines of before, and the blocks after it would not follow.
      state.rows.removeLast(next->position.fileIndex);
      state.linesChecked -= state.lastChecked;
      state.lastChecked = 0U;
      state.added = index;
    }
    publishProgress(static_cast<Panel>(panel));
  }
  // It may be stale for layers that changed since it was built.
  m_recheckNext = std::min(m_recheckNext, index);
  if (added > 0U) {
    m_events->publish(LoadProgress{m_number, m_fileIndex, m_fileCount,
                                   m_addedSize, i_early.fileSize, m_lineCount});
  }
}

void Run::sealCache(FileCache& o_cache, const uint64_t i_size,
                    const std::filesystem::path& i_path) {
  if (!o_cache.writes || !o_cache.writer) {
    return;
  }
  if (auto sealed = o_cache.writer->seal(i_size); !sealed) {
    IV_LOG_WARNING("cannot seal the cache of {}: {}",
                   base::PathText::utf8(i_path), sealed.error().message);
  }
  o_cache.writer.reset();  // which lets go of its lock
  o_cache.writes = false;
}

bool Run::isCurrent(const size_t i_index, const LayeredBlock& i_block) const {
  const LayeredBlock& now = *m_blocks.at(i_index);
  return now.position.offset == i_block.position.offset &&
         now.byteCount == i_block.byteCount;
}

void Run::finishIfComplete() {
  if (m_blockCount != m_commitNumber) {
    return;
  }
  // A capture whose end was in a block written before it ended: its cache is
  // sealed now.
  if (m_tails) {
    sealCache(m_fileCaches[0], m_addedSize, m_paths.front());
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
    LayerRules rules = BlockProcessor::rulesOf(*m_layers, m_recheckNext);
    if (block->packed) {
      // The levels of a block of the cache are in its record: a layer that
      // none of its lines can pass, by them, needs no read of the block.
      BlockProcessor::excludeByLevels(*m_layers, *block->packed, rules);
    }
    if (block->position.fileIndex == m_failedFile) {
      setUnread(m_recheckNext, *block, *m_layers);
    } else if (!BlockProcessor::needsBytes(*block, from, rules)) {
      // What the layers let through is known without reading the block.
      setBlock(m_recheckNext,
               std::make_shared<const LayeredBlock>(BlockProcessor::evaluate(
                   *block, std::span<const std::byte>{}, from, rules,
                   m_layers->versions)));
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
           std::make_shared<const LayeredBlock>(
               BlockProcessor::evaluate(i_block, std::span<const std::byte>{},
                                        from, rules, i_layers.versions)));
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
  PanelState panel{
      .view = i_view,
      .rows = RowView(m_fileCount, std::make_unique<RowReader>(
                                       m_ports.files, m_paths, m_caches)),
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
      state.lastChecked = block.counts[top - 1U];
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
