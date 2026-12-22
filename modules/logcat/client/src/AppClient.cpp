#include "iv/logcat/client/AppClient.h"

#include <cstdint>
#include <expected>
#include <filesystem>
#include <utility>
#include <variant>

#include "iv/base/Log.h"
#include "iv/logcat/app/AppSettings.h"
#include "iv/logcat/app/bookmarks/BookmarkList.h"
#include "iv/logcat/app/rows/RowList.h"
#include "iv/logcat/app/stream/StreamUpdate.h"
#include "iv/logcat/client/IntentReader.h"
#include "iv/mvu/Overloaded.h"
#include "iv/ui/TableSelect.h"

namespace iv::logcat {

AppClient::AppClient(ClientPort& i_port, const ClientSettings& i_settings)
    : m_port(i_port),
      m_engineLink(i_port, FRAME_KIND_ENGINE_MESSAGE),
      m_streamLink(i_port, FRAME_KIND_STREAM_MESSAGE),
      m_engine(m_engineLink, [&i_port] { i_port.schedulePump(); }),
      m_streamer(i_settings.streams
                     ? std::make_unique<bridge::RemoteStreamer>(
                           m_streamLink, [&i_port] { i_port.schedulePump(); })
                     : nullptr),
      m_effects(m_engine, *this, m_volumes, this, m_streamer.get(),
                i_settings.store),
      m_engineSource(m_engine),
      m_runtime(AppSettings::read(i_settings.store), m_effects, sources(),
                [&i_port] { i_port.schedulePump(); }),
      m_writer(i_settings.streams) {
  addVolumes();
  m_runtime.dispatch(AppStarted{m_volumes.specs()});
}

AppClient::~AppClient() = default;

void AppClient::intent(const std::span<const std::byte> i_intent) {
  m_intents.emplace_back(i_intent.begin(), i_intent.end());
  pump();
}

void AppClient::received(const FrameKind i_kind,
                         const std::span<const std::byte> i_message) {
  if (i_kind == FRAME_KIND_ENGINE_MESSAGE) {
    m_engine.received(i_message);
  } else if (i_kind == FRAME_KIND_STREAM_MESSAGE && m_streamer) {
    m_streamer->received(i_message);
  } else {
    IV_LOG_WARNING("a message of kind {} was not taken",
                   static_cast<uint32_t>(i_kind));
  }
}

void AppClient::closed(const std::string& i_why) {
  m_engine.closed(i_why);
  if (m_streamer) {
    m_streamer->closed(i_why);
  }
}

void AppClient::pump() {
  if (m_pumping) {
    return;  // the pump under way takes it in
  }
  m_pumping = true;
  do {
    m_runtime.step();
    // One at a time, so that each acts on the state the last one left.
    while (!m_intents.empty()) {
      const std::vector<std::byte> intent = std::move(m_intents.front());
      m_intents.pop_front();
      apply(intent);
      m_runtime.step();
    }
    settleTables();
    sendState();
  } while (!m_intents.empty());
  m_pumping = false;
}

void AppClient::chooseFiles(FilesDone i_done) {
  m_port.chooseFiles([done = std::move(i_done)](
                         const std::vector<std::filesystem::path>& i_paths) {
    std::vector<ports::FileRef> files;
    files.reserve(i_paths.size());
    for (const std::filesystem::path& path : i_paths) {
      files.push_back({ports::VOLUME_ID_FILES, path});
    }
    done(std::move(files));
  });
}

void AppClient::setClipboard(const std::string& i_text) {
  m_port.setClipboard(i_text);
}

// The app asks only of volumes that open folders, and there are none.
void AppClient::chooseFolder(FolderDone i_done) { i_done(std::nullopt); }

void AppClient::chooseSaveFile(const std::string& i_suggestedName,
                               FileNamed i_done) {
  m_port.chooseSaveFile(i_suggestedName, std::move(i_done));
}

// Neither volume has a root, so the app's explorer stays empty.
void AppClient::addVolumes() {
  const auto noListing = [](const std::filesystem::path&,
                            const VolumeOps::ListDone& i_done) {
    i_done(std::unexpected(base::Error{base::ERROR_CODE_NOT_FOUND,
                                       "folders are not listed here"}));
  };
  VolumeSpec files;
  files.id = ports::VOLUME_ID_FILES;
  VolumeOps filesOps;
  filesOps.list = noListing;
  m_volumes.add(std::move(files), std::move(filesOps));
  if (!m_streamer) {
    return;
  }
  VolumeSpec captures;
  captures.id = ports::VOLUME_ID_CAPTURES;
  captures.save = SAVE_KIND_FILE;
  VolumeOps capturesOps;
  capturesOps.list = noListing;
  // The capture of a stream is one file, which whoever holds the client copies.
  capturesOps.save = [this](const std::vector<std::filesystem::path>& i_files,
                            const std::filesystem::path& i_destination,
                            const VolumeOps::Saved& i_done) {
    if (i_files.size() != 1U) {
      i_done(std::unexpected(base::Error{base::ERROR_CODE_INVALID_ARGUMENT,
                                         "one capture is saved at a time"}));
      return;
    }
    m_port.copyFile(i_files.front(), i_destination, i_done);
  };
  m_volumes.add(std::move(captures), std::move(capturesOps));
}

std::vector<std::reference_wrapper<mvu::Source<AppMsg>>> AppClient::sources() {
  std::vector<std::reference_wrapper<mvu::Source<AppMsg>>> sources{
      m_engineSource};
  if (m_streamer) {
    sources.emplace_back(m_streamSource.emplace(*m_streamer));
  }
  return sources;
}

const RowListState& AppClient::rowsOf(const Panel i_panel) const {
  return i_panel == PANEL_LOG ? m_runtime.state().log.rows
                              : m_runtime.state().search.results;
}

void AppClient::dispatchRows(const Panel i_panel, RowListMsg i_msg) {
  if (i_panel == PANEL_LOG) {
    m_runtime.dispatch(ToLog{std::move(i_msg)});
  } else {
    m_runtime.dispatch(ToSearch{SearchRows{std::move(i_msg)}});
  }
}

void AppClient::apply(const std::span<const std::byte> i_intent) {
  const std::optional<ReadIntent> intent = IntentReader::read(i_intent);
  if (!intent) {
    IV_LOG_WARNING("an intent that cannot be taken was dropped");
    return;
  }
  std::visit(
      mvu::Overloaded{
          [this](const AppMessages& i_messages) {
            for (const AppMsg& msg : i_messages.msgs) {
              // Without devices there is no streamer to carry these out.
              if (m_streamer || !std::holds_alternative<ToStream>(msg)) {
                m_runtime.dispatch(msg);
              }
            }
          },
          [this](const TableAsked& i_asked) {
            const TableOutcome outcome = m_tables[i_asked.panel].apply(
                rowsOf(i_asked.panel), i_asked.gesture);
            if (outcome.report) {
              dispatchRows(i_asked.panel, *outcome.report);
            }
            // A click on a result also goes to its line in the log.
            if (outcome.pressed && i_asked.panel == PANEL_SEARCH) {
              m_runtime.dispatch(
                  ToSearch{SearchResultPressed{*outcome.pressed}});
            }
          },
          [this](const CopyAsked& i_asked) {
            const auto& selection = rowsOf(i_asked.panel).selection;
            if (selection) {
              dispatchRows(i_asked.panel,
                           RowsCopyPressed{ui::TableSelect::ranges(*selection),
                                           i_asked.as});
            }
          },
          [this](const BookmarkRowAsked& i_asked) {
            const Row* const row =
                RowList::at(rowsOf(i_asked.panel), i_asked.row);
            if (row != nullptr &&
                BookmarkList::choiceFor(m_runtime.state().bookmarks, row) ==
                    BOOKMARK_CHOICE_ADD) {
              m_runtime.dispatch(ToBookmarks{BookmarkAdded{*row}});
            }
          },
          [this](const StreamSaveAsked&) {
            const StreamState& stream = m_runtime.state().stream;
            if (StreamUpdate::isActive(stream) && !stream.file.path.empty()) {
              m_runtime.dispatch(ToSave{SavePressed{
                  VolumeFiles{stream.file.volume, {stream.file.path}}}});
            }
          },
      },
      *intent);
}

// As a drawn table does each frame: stay at the end, make a jump asked for.
void AppClient::settleTables() {
  for (uint8_t panel = 0U; panel < PANEL_MAX; ++panel) {
    const auto of = static_cast<Panel>(panel);
    if (const auto report = m_tables[of].settle(rowsOf(of))) {
      dispatchRows(of, *report);
      m_runtime.step();
    }
  }
}

void AppClient::sendState() {
  for (uint8_t kind = 0U; kind < SECTION_KIND_MAX; ++kind) {
    std::vector<std::byte> bytes = m_writer.write(
        static_cast<SectionKind>(kind), m_runtime.state(), m_tables);
    if (bytes != m_sent[kind]) {
      m_sent[kind] = bytes;
      // What was sent is kept first: the port may send an intent from within.
      m_port.state(bytes);
    }
  }
}

}  // namespace iv::logcat
