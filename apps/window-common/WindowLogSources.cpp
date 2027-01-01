#include "WindowLogSources.h"

#include <cstdio>
#include <filesystem>
#include <utility>

#include "iv/base/PathText.h"

namespace iv::apps {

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
  return m_lastSource;
}

std::expected<void, std::string> WindowLogSources::open(
    const uint64_t i_source) {
  const auto found = m_sources.find(i_source);
  if (found == m_sources.end()) {
    return std::unexpected(std::string(LOST));
  }
  // What was not told yet of this source is old now.
  std::erase_if(m_closed, [i_source](const plugin::LogSourceClosed& i_closed) {
    return i_closed.source == i_source;
  });
  if (m_shown && m_shown->source != i_source) {
    m_closed.push_back({m_shown->source, plugin::LOG_SOURCE_END_REPLACED});
  }
  const Source& source = found->second;
  if (source.engine) {
    m_window.engines.setRemote(source.engine->engine());
  }
  ++m_lastOpen;
  m_shown = Shown{i_source, m_lastOpen};
  m_window.send(logcat::SourceOpened{m_lastOpen, source.title, source.files,
                                     source.canSave});
  m_window.showLog();
  return {};
}

void WindowLogSources::remove(const uint64_t i_source) {
  const auto found = m_sources.find(i_source);
  if (found == m_sources.end()) {
    return;
  }
  if (m_shown && m_shown->source == i_source) {
    m_window.send(logcat::SourceClosed{m_shown->number});
    m_shown.reset();
  }
  if (const auto& engine = found->second.engine) {
    m_window.engines.removeRemote(engine->engine(), "the plugin removed it");
    engine->logErrors();
  }
  m_sources.erase(found);
  // After SourceClosed: the note stays when the log closes.
  failSave(i_source, "the source was removed");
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

void WindowLogSources::save(const uint64_t i_number) { m_asked = i_number; }

void WindowLogSources::startSave() {
  const std::optional<uint64_t> asked = std::exchange(m_asked, std::nullopt);
  if (!asked) {
    return;
  }
  if (!m_shown || m_shown->number != *asked) {
    sendSave({logcat::SourceNotSaved{
        {base::ERROR_CODE_NOT_FOUND, "the source of this log is gone"}}});
    return;
  }
  const uint64_t source = m_shown->source;
  m_save = plugin::LogSaveStart{.source = source, .save = ++m_lastSave};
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
  startSave();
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
