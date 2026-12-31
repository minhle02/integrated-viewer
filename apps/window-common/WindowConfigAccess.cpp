#include "WindowConfigAccess.h"

#include <utility>

#include "iv/config/app/ApplyPlan.h"
#include "iv/config/app/CatalogLookup.h"
#include "iv/config/app/ExportWriter.h"
#include "iv/config/app/PendingImport.h"

namespace iv::apps {

WindowConfigAccess::WindowConfigAccess(const config::ConfigCatalog& i_catalog,
                                       config::ConfigHost& o_host,
                                       kvstorage::Store* const o_store,
                                       plugin::PluginHost& o_plugins,
                                       Calls i_calls)
    : m_catalog(i_catalog),
      m_host(o_host),
      m_store(o_store),
      m_plugins(o_plugins),
      m_calls(std::move(i_calls)),
      m_revision(revision()) {
  m_plugins.setConfigAccess(this);
  m_plugins.setFilePicker(this);
}

WindowConfigAccess::~WindowConfigAccess() {
  m_plugins.setConfigAccess(nullptr);
  m_plugins.setFilePicker(nullptr);
}

std::string WindowConfigAccess::text() {
  return config::ExportWriter::write(
      config::ExportWriter::take(m_catalog, m_store));
}

uint64_t WindowConfigAccess::apply(plugin::ApplyRequest i_request) {
  m_queue.push_back(
      {.ticket = ++m_lastTicket, .request = std::move(i_request)});
  redraw(std::chrono::milliseconds{0});
  return m_lastTicket;
}

std::shared_ptr<plugin::PickJob> WindowConfigAccess::pick() {
  auto job = std::make_shared<plugin::PickJob>();
  if (*m_picking) {
    job->done = true;
    job->error = "busy";
    return job;
  }
  *m_picking = true;
  m_host.chooseFile(plugin::FilePicker::MOST_BYTES,
                    [job, picking = m_picking](config::ChosenFile i_file) {
                      job->content = std::move(i_file.content);
                      job->name = std::move(i_file.name);
                      job->error = std::move(i_file.error);
                      job->done = true;
                      *picking = false;
                    });
  return job;
}

void WindowConfigAccess::tick(
    const std::chrono::steady_clock::time_point i_now) {
  // Before a change of this frame: a new listener starts from what was there.
  if (m_plugins.needsConfigText()) {
    m_plugins.seeConfig(text());
  }
  if (m_sent) {
    plugin::ApplyDone done = std::move(*m_sent);
    m_sent.reset();
    finish(std::move(done));
  }
  while (!m_sent && !m_queue.empty()) {
    const Queued next = std::move(m_queue.front());
    m_queue.pop_front();
    run(next);
  }
  notify(i_now);
}

void WindowConfigAccess::run(const Queued& i_queued) {
  plugin::ApplyDone done{.ticket = i_queued.ticket,
                         .plugin = i_queued.request.plugin,
                         .error = {},
                         .skipped = {},
                         .before = text(),
                         .after = {}};
  auto plan = config::ApplyPlan::read(i_queued.request.text, m_catalog, m_store,
                                      i_queued.request.replaceAll);
  if (!plan) {
    done.error = std::move(plan.error());
    finish(std::move(done));
    return;
  }
  for (config::PlannedList& list : plan->lists) {
    if (const config::ListPart* const part =
            config::CatalogLookup::list(m_catalog, list.id)) {
      part->put(std::move(list.items), i_queued.request.replaceAll);
    }
  }
  if (!plan->settings.empty() && m_store != nullptr) {
    config::PendingImport::keep(*m_store, plan->settings);
    m_calls.settingsKept();
  }
  done.skipped = std::move(plan->skipped);
  if (plan->lists.empty()) {
    finish(std::move(done));
    return;
  }
  // The owners take the messages at their next step.
  m_sent = std::move(done);
  redraw(std::chrono::milliseconds{0});
}

void WindowConfigAccess::finish(plugin::ApplyDone i_done) {
  i_done.after = text();
  m_plugins.finishApply(i_done);
  redraw(std::chrono::milliseconds{0});
}

void WindowConfigAccess::notify(
    const std::chrono::steady_clock::time_point i_now) {
  const uint64_t now = revision();
  if (!m_plugins.listensConfig()) {
    m_revision = now;
    m_changedAt.reset();
    return;
  }
  if (now != m_revision) {
    m_revision = now;
    m_changedAt = i_now;
  }
  if (!m_changedAt) {
    return;
  }
  const auto still = i_now - *m_changedAt;
  if (still < QUIET) {
    redraw(std::chrono::ceil<std::chrono::milliseconds>(QUIET - still));
    return;
  }
  m_changedAt.reset();
  m_plugins.configChanged(text());
  redraw(std::chrono::milliseconds{0});
}

void WindowConfigAccess::redraw(
    const std::chrono::milliseconds i_within) const {
  if (m_calls.redrawWithin) {
    m_calls.redrawWithin(static_cast<uint32_t>(i_within.count()));
  }
}

uint64_t WindowConfigAccess::revision() const {
  return m_store != nullptr ? m_store->revision() : 0U;
}

}  // namespace iv::apps
