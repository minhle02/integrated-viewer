#include "iv/logcat/app/LogcatEffects.h"

#include <cassert>
#include <filesystem>
#include <optional>
#include <utility>
#include <variant>
#include <vector>

#include "iv/base/Log.h"
#include "iv/kvstorage/Store.h"
#include "iv/mvu/Overloaded.h"

namespace iv::logcat {

LogcatEffects::LogcatEffects(Engine& i_engine, Host& i_host,
                             const Volumes& i_volumes,
                             FileDialogs* const i_dialogs,
                             Streamer* const i_streamer,
                             kvstorage::Store* const i_store)
    : m_engine(i_engine),
      m_host(i_host),
      m_volumes(i_volumes),
      m_dialogs(i_dialogs),
      m_streamer(i_streamer),
      m_store(i_store) {}

void LogcatEffects::put(const PutSetting& i_put) {
  if (m_store == nullptr) {
    return;
  }
  const auto stored = m_store->set(i_put.setting, i_put.value);
  if (!stored) {
    IV_LOG_WARNING("the setting {}.{} is not kept: {}", i_put.setting.section,
                   i_put.setting.key, stored.error().message);
  }
}

void LogcatEffects::putVersion(const PutVersion& i_put) {
  if (m_store != nullptr) {
    m_store->setVersion(i_put.section, i_put.version);
  }
}

void LogcatEffects::setSources(SourceActions& i_sources) {
  m_sources = &i_sources;
}

void LogcatEffects::run(const Cmd& i_cmd,
                        const mvu::Dispatch<AppMsg>& i_dispatch) {
  std::visit(
      mvu::Overloaded{
          [this, &i_dispatch](const PostRequest& i_post) {
            auto posted = m_engine.post(i_post.request);
            if (i_post.origin == REQUEST_ORIGIN_APP) {
              // The app sends only what is taken: a refusal is a bug.
              assert(posted.has_value());
              return;
            }
            std::optional<RequestError> error;
            if (!posted) {
              error = std::move(posted.error());
            }
            i_dispatch.send(RequestReplied{i_post.origin, std::move(error)});
          },
          [this](const SetClipboard& i_clipboard) {
            m_host.setClipboard(i_clipboard.text);
          },
          [this, &i_dispatch](const OpenWindow& i_open) {
            if (!m_host.openWindow(i_open.ticket)) {
              i_dispatch.send(NewWindowFailed{base::Error{
                  base::ERROR_CODE_UNKNOWN, "a new window could not open"}});
            }
          },
          // Asked for only where there are devices.
          [this](const StartStream& i_start) {
            assert(m_streamer != nullptr);
            if (m_streamer != nullptr) {
              m_streamer->start(i_start);
            }
          },
          [this](const StopStream&) {
            assert(m_streamer != nullptr);
            if (m_streamer != nullptr) {
              m_streamer->stop();
            }
          },
          [this](const RetryDevices&) {
            assert(m_streamer != nullptr);
            if (m_streamer != nullptr) {
              m_streamer->retry();
            }
          },
          [this, &i_dispatch](const ChooseFolder&) {
            // Asked for only where the volumes say folders can be opened.
            assert(m_dialogs != nullptr);
            if (m_dialogs == nullptr) {
              return;
            }
            m_dialogs->chooseFolder(
                [explorer = i_dispatch.child<ToExplorer>()](
                    std::optional<std::filesystem::path> i_path) {
                  explorer.send(FolderChosen{std::move(i_path)});
                });
          },
          // The rest are asked for only of a volume that says it can.
          [this, &i_dispatch](const ListFolder& i_list) {
            const VolumeOps& ops = m_volumes.ops(i_list.folder.volume);
            assert(ops.list);
            if (!ops.list) {
              return;
            }
            ops.list(
                i_list.folder.path,
                [explorer = i_dispatch.child<ToExplorer>(),
                 folder = i_list.folder](
                    std::expected<FolderListing, base::Error> i_listing) {
                  explorer.send(FolderListed{folder, std::move(i_listing)});
                });
          },
          [this, &i_dispatch](const DeleteFolder& i_delete) {
            const VolumeOps& ops = m_volumes.ops(i_delete.folder.volume);
            assert(ops.removeCaches);
            if (!ops.removeCaches) {
              return;
            }
            ops.removeCaches(
                i_delete.folder.path,
                [explorer = i_dispatch.child<ToExplorer>(),
                 folder = i_delete.folder](std::optional<base::Error> i_error) {
                  explorer.send(CacheDeleted{folder, std::move(i_error)});
                });
          },
          [this, &i_dispatch](const DeleteFiles& i_delete) {
            const VolumeOps& ops = m_volumes.ops(i_delete.files.volume);
            assert(ops.removeFiles);
            if (!ops.removeFiles) {
              return;
            }
            ops.removeFiles(
                i_delete.files.paths,
                [explorer = i_dispatch.child<ToExplorer>()](
                    CaptureDeleteResult i_result) {
                  explorer.send(CapturesDeleted{std::move(i_result)});
                });
          },
          [this, &i_dispatch](const ChooseSaveFile& i_choose) {
            assert(m_dialogs != nullptr);
            if (m_dialogs == nullptr) {
              return;
            }
            m_dialogs->chooseSaveFile(
                i_choose.suggestedName,
                [save = i_dispatch.child<ToSave>()](
                    std::optional<std::filesystem::path> i_path) {
                  save.send(SaveDestinationChosen{std::move(i_path)});
                });
          },
          [this, &i_dispatch](const SaveFiles& i_save) {
            const VolumeOps& ops = m_volumes.ops(i_save.sources.volume);
            assert(ops.save);
            if (!ops.save) {
              return;
            }
            ops.save(i_save.sources.paths, i_save.destination,
                     [save = i_dispatch.child<ToSave>()](
                         std::expected<uint64_t, base::Error> i_written) {
                       save.send(SaveFinished{std::move(i_written)});
                     });
          },
          [this, &i_dispatch](const SaveSource& i_save) {
            if (m_sources != nullptr) {
              m_sources->saveFiles(i_save.files);
            } else {
              i_dispatch.send(ToSave{SourceSaveChanged{SourceNotSaved{
                  {base::ERROR_CODE_NOT_FOUND, "the source is gone"}}}});
            }
          },
          [this](const OpenSource& i_open) {
            if (m_sources != nullptr) {
              m_sources->openFiles(i_open.files);
            }
          },
          [this](const RemoveSource& i_remove) {
            if (m_sources != nullptr) {
              m_sources->removeSource(i_remove.source);
            }
          },
          [this](const PutSetting& i_put) { put(i_put); },
          [this](const PutVersion& i_put) { putVersion(i_put); },
          [this](const RemoveSetting& i_remove) {
            if (m_store != nullptr) {
              m_store->remove(i_remove.setting);
            }
          },
          [this, &i_dispatch](const ChooseFiles&) {
            m_host.chooseFiles([files = i_dispatch.child<ToFiles>()](
                                   std::vector<ports::FileRef> i_files) {
              files.send(FilesChosen{std::move(i_files)});
            });
          },
      },
      i_cmd);
}

}  // namespace iv::logcat
