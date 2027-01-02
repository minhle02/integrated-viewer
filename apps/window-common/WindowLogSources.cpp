#include "WindowLogSources.h"

#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <filesystem>
#include <format>
#include <utility>

#include "iv/base/PathText.h"

namespace iv::apps {
namespace {

// How many times, one in each frame or less, a file in use is tried again.
constexpr uint32_t DELETE_TRIES = 60U;

}  // namespace

WindowLogSources::WindowLogSources(Window i_window)
    : m_window(std::move(i_window)) {
  m_window.host.setLogSources(this);
}

WindowLogSources::~WindowLogSources() {
  m_window.host.setLogSources(nullptr);
  try {
    for (const auto& [number, source] : m_sources) {
      if (source.engine) {
        m_window.engines.removeRemote(source.engine->engine(), "the app ends");
      }
    }
  } catch (...) {
    std::fputs("iv: an engine of a plugin did not end well\n", stderr);
  }
}

std::expected<std::vector<ports::FileRef>, std::string>
WindowLogSources::localFiles(const plugin::LogSourceSpec& i_spec) const {
  std::vector<ports::FileRef> files;
  for (const std::string& text : i_spec.files) {
    if (auto file =
            m_window.tempFiles.refOf({.plugin = i_spec.plugin, .path = text})) {
      files.push_back(std::move(*file));
      continue;
    }
    std::filesystem::path path = base::PathText::fromUtf8(text);
    if (!m_window.opensPaths) {
      return std::unexpected(std::string(NOT_OWN));
    }
    if (!path.is_absolute()) {
      return std::unexpected("not a full path: " + text);
    }
    files.push_back({ports::VOLUME_ID_FILES, std::move(path)});
  }
  return files;
}

std::expected<uint64_t, std::string> WindowLogSources::add(
    plugin::LogSourceSpec i_spec) {
  Source source;
  source.plugin = i_spec.plugin;
  source.names = i_spec.files;
  if (i_spec.engine) {
    for (const std::string& name : i_spec.files) {
      source.files.push_back(
          {ports::VOLUME_ID_HOST, base::PathText::fromUtf8(name)});
    }
    source.engine = std::make_unique<HelperEngine>(
        std::move(i_spec.engine), std::move(i_spec.log), m_window.wake);
  } else {
    auto files = localFiles(i_spec);
    if (!files) {
      return std::unexpected(std::move(files.error()));
    }
    source.files = std::move(*files);
  }
  source.title = std::move(i_spec.title);
  source.canSave = i_spec.canSave;
  ++m_lastSource;
  m_sources.emplace(m_lastSource, std::move(source));
  m_changed = true;
  m_window.wake();
  return m_lastSource;
}

std::expected<void, std::string> WindowLogSources::open(
    const uint64_t i_source) {
  const auto found = m_sources.find(i_source);
  if (found == m_sources.end()) {
    return std::unexpected(
        std::string(m_removed.contains(i_source) ? REMOVED : LOST));
  }
  show(i_source, found->second.files);
  return {};
}

void WindowLogSources::show(const uint64_t i_id,
                            const std::vector<ports::FileRef>& i_files) {
  // What was not told yet of this source is old now.
  std::erase_if(m_closed, [i_id](const plugin::LogSourceClosed& i_closed) {
    return i_closed.source == i_id;
  });
  if (m_shown && m_shown->source != i_id) {
    m_closed.push_back({m_shown->source, plugin::LOG_SOURCE_END_REPLACED});
  }
  const Source& source = m_sources.at(i_id);
  if (source.engine) {
    m_window.engines.setRemote(source.engine->engine());
  }
  ++m_lastOpen;
  m_shown = Shown{i_id, m_lastOpen};
  m_window.send(logcat::SourceOpened{i_id, m_lastOpen, source.title, i_files,
                                     source.canSave});
  m_window.showLog();
}

void WindowLogSources::end(const std::map<uint64_t, Source>::iterator i_source,
                           const std::string& i_why) {
  const uint64_t id = i_source->first;
  if (m_shown && m_shown->source == id) {
    m_window.send(logcat::SourceClosed{m_shown->number});
    m_shown.reset();
  }
  if (const auto& engine = i_source->second.engine) {
    m_window.engines.removeRemote(engine->engine(), i_why);
    engine->logErrors();
  }
  m_sources.erase(i_source);
  m_changed = true;
  m_window.wake();
  // After SourceClosed: the note stays when the log closes.
  failSave(id, "the source was removed");
}

void WindowLogSources::remove(const uint64_t i_source) {
  const auto found = m_sources.find(i_source);
  if (found != m_sources.end()) {
    end(found, "the plugin removed it");
  }
}

void WindowLogSources::openFiles(const logcat::SourceFiles& i_files) {
  m_openAsked = i_files;
  m_window.wake();
}

void WindowLogSources::saveFiles(const logcat::SourceFiles& i_files) {
  m_saveAsked = i_files;
  m_window.wake();
}

void WindowLogSources::removeSource(const uint64_t i_source) {
  m_removeAsked.push_back(i_source);
  m_window.wake();
}

void WindowLogSources::removeAsked() {
  for (const uint64_t id : std::exchange(m_removeAsked, {})) {
    const auto found = m_sources.find(id);
    if (found == m_sources.end()) {
      continue;
    }
    const Source& source = found->second;
    for (size_t at = 0U; at < source.files.size(); ++at) {
      if (source.files[at].volume == ports::VOLUME_ID_TEMP) {
        m_deletions.push_back(
            {.file = {.plugin = source.plugin, .path = source.names[at]}});
      }
    }
    end(found, "the user removed it");
    m_removed.insert(id);
    std::erase_if(m_closed, [id](const plugin::LogSourceClosed& i_closed) {
      return i_closed.source == id;
    });
    m_closed.push_back({id, plugin::LOG_SOURCE_END_REMOVED});
  }
}

void WindowLogSources::deleteFiles() {
  for (auto at = m_deletions.begin(); at != m_deletions.end();) {
    if (at->job && at->job->done) {
      const std::string& error = at->job->error;
      if (error.empty() || at->tries == DELETE_TRIES) {
        if (!error.empty()) {
          m_window.send(logcat::ToExplorer{logcat::SourceDeleteFailed{
              {base::ERROR_CODE_IO,
               std::format(
                   "{} is not deleted: {}",
                   base::PathText::utf8(
                       base::PathText::fromUtf8(at->file.path).filename()),
                   error)}}});
        }
        at = m_deletions.erase(at);
        continue;
      }
      at->job.reset();
    }
    if (!at->job) {
      // The engine may close the file a little later than the app closes the
      // log. Windows then says that the file is in use.
      ++at->tries;
      at->job = m_window.tempFiles.remove(at->file);
    }
    m_window.wake();
    ++at;
  }
}

void WindowLogSources::tellSources() {
  if (!std::exchange(m_changed, false)) {
    return;
  }
  std::vector<logcat::SourceEntry> entries;
  entries.reserve(m_sources.size());
  for (const auto& [id, source] : m_sources) {
    entries.push_back({.id = id,
                       .title = source.title,
                       .files = source.files,
                       .canSave = source.canSave});
  }
  m_window.send(logcat::ToExplorer{logcat::SourcesListed{std::move(entries)}});
}

void WindowLogSources::dropLost() {
  for (auto at = m_sources.begin(); at != m_sources.end();) {
    const auto& engine = at->second.engine;
    const std::optional<std::string> why =
        engine ? engine->poll() : std::nullopt;
    if (!why) {
      ++at;
      continue;
    }
    m_window.engines.removeRemote(engine->engine(), *why);
    if (m_shown && m_shown->source == at->first) {
      m_shown.reset();
    }
    m_closed.push_back({at->first, plugin::LOG_SOURCE_END_LOST});
    failSave(at->first, *why);
    at = m_sources.erase(at);
    m_changed = true;
  }
}

void WindowLogSources::checkShown() {
  if (!m_shown) {
    return;
  }
  const logcat::AppState& state = m_window.read();
  if (state.sourcesOpened < m_shown->number ||
      (state.source && state.source->number == m_shown->number)) {
    return;  // the app opens it at its next step, or shows it
  }
  m_closed.push_back({m_shown->source, plugin::LOG_SOURCE_END_REPLACED});
  m_shown.reset();
}

void WindowLogSources::startSave() {
  const auto asked = std::exchange(m_saveAsked, std::nullopt);
  if (!asked) {
    return;
  }
  const auto found = m_sources.find(asked->source);
  if (found == m_sources.end()) {
    sendSave({logcat::SourceNotSaved{
        {base::ERROR_CODE_NOT_FOUND, "the source of this log is gone"}}});
    return;
  }
  const uint64_t source = asked->source;
  std::vector<std::string> names;
  for (const ports::FileRef& file : asked->files) {
    const std::vector<ports::FileRef>& all = found->second.files;
    const auto at = std::ranges::find(all, file);
    if (at != all.end()) {
      names.push_back(
          found->second.names.at(static_cast<size_t>(at - all.begin())));
    }
  }
  m_save = plugin::LogSaveStart{
      .source = source, .save = ++m_lastSave, .files = std::move(names)};
  // The plugin may end the save, or its source, within the call.
  if (!m_window.host.startLogSave(*m_save)) {
    failSave(source, "the plugin cannot save now");
  }
  m_window.wake();
}

void WindowLogSources::failSave(const uint64_t i_source,
                                const std::string& i_why) {
  if (m_save && m_save->source == i_source) {
    m_save.reset();
    sendSave({logcat::SourceNotSaved{{base::ERROR_CODE_UNKNOWN, i_why}}});
  }
}

void WindowLogSources::sendSave(logcat::SourceSaveChanged i_changed) {
  m_window.send(logcat::ToSave{std::move(i_changed)});
}

void WindowLogSources::report(const plugin::LogSaveReport& i_report) {
  if (!m_save || m_save->save != i_report.save) {
    return;
  }
  if (i_report.state != plugin::LOG_SAVE_STATE_RUNS) {
    m_save.reset();
  }
  switch (i_report.state) {
    case plugin::LOG_SAVE_STATE_RUNS:
      sendSave({logcat::SourceSaving{i_report.done}});
      break;
    case plugin::LOG_SAVE_STATE_DONE:
      sendSave({logcat::SourceSaved{i_report.text}});
      break;
    case plugin::LOG_SAVE_STATE_FAILED:
      sendSave(
          {logcat::SourceNotSaved{{base::ERROR_CODE_UNKNOWN, i_report.text}}});
      break;
    case plugin::LOG_SAVE_STATE_CANCELLED:
    case plugin::LOG_SAVE_STATE_MAX:
      sendSave({logcat::SourceSaveCancelled{}});
      break;
  }
}

void WindowLogSources::poll() {
  dropLost();
  checkShown();
  // Before removeAsked: the app closes the log of a source that goes first.
  deleteFiles();
  removeAsked();
  if (const auto asked = std::exchange(m_openAsked, std::nullopt);
      asked && m_sources.contains(asked->source)) {
    show(asked->source, asked->files);
  }
  startSave();
  tellSources();
  if (m_closed.empty()) {
    return;
  }
  // A plugin may open and remove sources as it is told.
  for (const plugin::LogSourceClosed& closed : std::exchange(m_closed, {})) {
    m_window.host.logSourceClosed(closed);
  }
  m_window.wake();  // for the tasks that go on
}

}  // namespace iv::apps
