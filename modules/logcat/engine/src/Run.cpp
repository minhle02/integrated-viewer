#include "Run.h"

#include <algorithm>
#include <utility>
#include <variant>

#include "RunTasks.h"

namespace iv::logcat {

Run::Run(const uint64_t i_number, std::vector<ports::FileRef> i_refs,
         std::shared_ptr<const LayerSet> i_layers, const Ports i_ports,
         std::shared_ptr<Looper> i_looper, EventSink& i_events,
         const EngineSettings& i_settings,
         const std::optional<ports::FileExtent> i_capture)
    : m_context{i_number, std::move(i_looper), std::move(i_layers),
                GatedEventSink(i_events)},
      m_ports(i_ports),
      m_loadWorkers(i_ports.executor),
      m_recheckWorkers(i_ports.executor),
      m_rowWorkers(i_ports.executor),
      m_scanWorkers(i_ports.executor),
      m_followWorkers(i_ports.executor),
      m_refs(std::move(i_refs)),
      m_caches(i_ports.files, i_settings.useCache ? i_ports.caches : nullptr,
               m_refs, i_capture.has_value(), m_context.looper, m_followWorkers,
               i_number, i_settings.followPeriod),
      m_blocks(fileCount()),
      m_panels(m_context, m_blocks, i_ports.files, m_refs, m_caches.folders(),
               m_rowWorkers),
      m_pipeline(m_context, m_caches, i_ports.files, m_refs, m_loadWorkers,
                 i_settings, i_capture),
      m_recheck(m_context, m_blocks, m_panels, i_ports.files, m_refs,
                m_caches.folders(), m_recheckWorkers, i_settings.bufferCount),
      m_scans(m_context, m_blocks, i_ports.files, m_refs, m_caches.folders(),
              m_scanWorkers) {
  if (m_refs.empty()) {
    m_panels.finishAll();  // there is nothing to load
  }
}

void Run::start() {
  m_panels.publishProgress(PANEL_LOG);
  checkOrRead();
  advancePanels();
}

void Run::grow(const ports::FileExtent& i_capture) {
  if (!m_pipeline.isCapture()) {
    return;
  }
  m_pipeline.grow(i_capture);
  readNext();
  advancePanels();
}

void Run::detach() {
  m_scans.cancel();  // who asked waits for an answer
  m_context.events.close();
  m_loadWorkers.stop();
  m_recheckWorkers.stop();
  m_rowWorkers.stop();
  m_scanWorkers.stop();
  m_followWorkers.stop();
}

void Run::fail(base::Error i_error) {
  m_loadWorkers.stop();
  m_context.events.publish(
      EngineError{m_context.number, std::nullopt, std::move(i_error)});
  advancePanels();  // a fetch may be waiting for a line that will not come
}

void Run::fetch(const FetchRows& i_request) {
  m_panels.fetch(shared_from_this(), i_request, outlook());
}

void Run::copy(const FetchCopy& i_request) {
  m_panels.copy(shared_from_this(), i_request, outlook());
}

void Run::scan(ScanRequest i_request) {
  m_scans.add(shared_from_this(), std::move(i_request));
}

void Run::listDays(const ListDays& i_request) {
  DaysListed listed{m_context.number, i_request.ticket, {}};
  for (size_t index = 0U; index < m_blocks.size(); ++index) {
    for (const DayTimes& each :
         LayeredBlocks::timesOf(*m_blocks.at(index)).days) {
      if (std::ranges::find(listed.days, each.day) == listed.days.end()) {
        listed.days.push_back(each.day);
      }
    }
  }
  m_context.events.publish(std::move(listed));
}

void Run::setLayer(std::shared_ptr<const LayerSet> i_layers) {
  const Layer changed = LayerSets::lowestChanged(*m_context.layers, *i_layers);
  m_context.layers = std::move(i_layers);
  m_panels.restart(changed);
  m_recheck.restart();
  recheckAndAdvance();
}

uint64_t Run::shownBlocks() const { return m_panels.shownBlocks(); }

void Run::on(FileChecked i_result) {
  const uint32_t file = i_result.fileIndex;
  m_pipeline.setPlan(file, m_caches.checked(file, std::move(i_result.check)));
  checkOrRead();
  advancePanels();
}

void Run::on(UnitRead i_result) {
  m_pipeline.unitRead(std::move(i_result));
  readNext();
}

void Run::on(BlockWritten i_result) {
  m_pipeline.written(std::move(i_result));
  addReady();
  recheckAndAdvance();
  finishIfComplete();
  readNext();
}

void Run::on(JournalPeriod) { m_caches.journalPeriod(); }

void Run::on(JournalLooked i_input) {
  for (JournalNews& news : m_caches.journalLooked(std::move(i_input))) {
    if (JournalGrew* const grew = std::get_if<JournalGrew>(&news)) {
      journalGrew(std::move(*grew));
    } else {
      writerGone(std::get<WriterGone>(std::move(news)));
    }
  }
}

void Run::journalGrew(JournalGrew i_news) {
  m_caches.at(i_news.file).grew(i_news.records, i_news.sealed);
  m_pipeline.follow(i_news.file, std::move(i_news.records), i_news.sealed);
  readNext();
}

void Run::writerGone(WriterGone i_news) {
  m_caches.writerGone(i_news.file, std::move(i_news.lock));
  m_pipeline.resume(i_news.file);
  readNext();
}

void Run::on(ReadFailed i_result) {
  m_context.events.publish(EngineError{m_context.number,
                                       i_result.error.fileIndex,
                                       std::move(i_result.error.error)});
  m_pipeline.readFailed(std::move(i_result));
  readNext();
  advancePanels();
}

void Run::on(ReadDone i_result) {
  if (m_pipeline.readDone(std::move(i_result))) {
    readNext();
  } else {
    finishIfComplete();
  }
  advancePanels();
}

void Run::on(BlockParsed i_result) {
  m_pipeline.parsed(std::move(i_result));
  addReady();
  // The block may have been parsed with layers that are no longer the newest.
  recheckAndAdvance();
  finishIfComplete();
  readNext();
}

void Run::on(RowsRead i_result) {
  m_panels.rowsRead(std::move(i_result), outlook());
}

void Run::on(const LoadFailed& i_result) { fail(i_result.error); }

void Run::on(RecheckRead i_result) {
  m_recheck.read(std::move(i_result));
  recheckAndAdvance();
}

void Run::on(RecheckReadFailed i_result) {
  m_recheck.readFailed(std::move(i_result));
  recheckAndAdvance();
}

void Run::on(BlockRechecked i_result) {
  m_recheck.done(std::move(i_result));
  recheckAndAdvance();
}

void Run::on(const RecheckFailed& i_result) {
  if (m_recheck.fail(i_result.error)) {
    advancePanels();  // fetches that waited for rows that will not come
  }
}

void Run::on(BlockScanned i_result) { m_scans.scanned(std::move(i_result)); }

void Run::on(const ScanFailed& i_result) { m_scans.failed(i_result); }

void Run::checkOrRead() {
  if (const std::optional<uint32_t> file = m_caches.nextUnchecked()) {
    m_context.events.publish(
        CacheChecking{m_context.number, *file, fileCount()});
    m_loadWorkers.post(std::make_unique<CheckTask>(
        m_context.looper, shared_from_this(), m_ports.files, *m_ports.caches,
        m_refs[*file], *file));
    return;
  }
  if (m_pipeline.readsFiles()) {
    m_context.events.publish(CacheChecked{m_context.number, m_caches.found()});
  }
  readNext();
}

void Run::readNext() {
  if (m_pipeline.readNext(shared_from_this())) {
    finishIfComplete();
  }
}

void Run::addReady() {
  while (std::optional<EarlyBlock> early =
             m_pipeline.takeReady(shared_from_this())) {
    const BlockChange change =
        m_blocks.commit(std::move(early->block), early->tail);
    if (!change.before) {
      m_panels.blockAdded(change);
      publishProgress(early->fileSize);
      continue;
    }
    // A capture's tail was replaced.
    m_panels.tailReplaced(change);
    // It may be stale for layers that changed since it was built.
    m_recheck.rewindTo(change.index);
    if (change.after->lines->lineCount() > change.before->lines->lineCount()) {
      publishProgress(early->fileSize);
    }
  }
}

void Run::finishIfComplete() {
  if (!m_pipeline.isComplete()) {
    return;
  }
  // A capture whose end was in a block written before it ended: its cache, if
  // it has one, is sealed now.
  if (m_pipeline.isCapture()) {
    m_caches.seal(0U, m_blocks.addedSize());
  }
  // A finished load needs its rows, not the memory it read them with.
  m_pipeline.releaseBuffers();
  m_context.events.publish(LoadFinished{m_context.number});
  advancePanels();  // the panels that were waiting for the end may finish
}

void Run::recheckAndAdvance() {
  m_recheck.next(shared_from_this());
  advancePanels();
}

void Run::advancePanels() { m_panels.advance(shared_from_this(), outlook()); }

PanelOutlook Run::outlook() const {
  return PanelOutlook{
      .loading = !m_loadWorkers.stopped() &&
                 m_pipeline.isLoading(m_blocks.addedSize()),
      .rechecking = !m_recheck.failed() && !m_recheckWorkers.stopped()};
}

void Run::publishProgress(const uint64_t i_fileSize) {
  m_context.events.publish(LoadProgress{m_context.number, m_blocks.lastFile(),
                                        fileCount(), m_blocks.addedSize(),
                                        i_fileSize, m_blocks.lineCount()});
}

}  // namespace iv::logcat
