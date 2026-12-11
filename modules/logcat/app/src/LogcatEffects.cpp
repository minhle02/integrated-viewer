#include "iv/logcat/app/LogcatEffects.h"

#include <cassert>
#include <filesystem>
#include <optional>
#include <utility>
#include <variant>
#include <vector>

#include "iv/mvu/Overloaded.h"

namespace iv::logcat {

LogcatEffects::LogcatEffects(Engine& i_engine, Host& i_host)
    : m_engine(i_engine), m_host(i_host) {}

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
          [this, &i_dispatch](const ChooseFolder&) {
            m_host.chooseFolder(
                [explorer = i_dispatch.child<ToExplorer>()](
                    std::optional<std::filesystem::path> i_path) {
                  explorer.send(FolderChosen{std::move(i_path)});
                });
          },
          [this, &i_dispatch](const ListFolder& i_list) {
            m_host.listFolder(
                i_list.path,
                [explorer = i_dispatch.child<ToExplorer>(), path = i_list.path](
                    std::expected<FolderListing, base::Error> i_listing) {
                  explorer.send(FolderListed{path, std::move(i_listing)});
                });
          },
          [this, &i_dispatch](const DeleteFolder& i_delete) {
            m_host.deleteFolder(
                i_delete.path,
                [explorer = i_dispatch.child<ToExplorer>(),
                 path = i_delete.path](std::optional<base::Error> i_error) {
                  explorer.send(CacheDeleted{path, std::move(i_error)});
                });
          },
          [this, &i_dispatch](const DeleteCaptures& i_delete) {
            m_host.deleteCaptures(
                i_delete.paths, [explorer = i_dispatch.child<ToExplorer>()](
                                    CaptureDeleteResult i_result) {
                  explorer.send(CapturesDeleted{std::move(i_result)});
                });
          },
          [this, &i_dispatch](const ChooseSaveFile& i_choose) {
            m_host.chooseSaveFile(
                i_choose.suggestedName,
                [save = i_dispatch.child<ToSave>()](
                    std::optional<std::filesystem::path> i_path) {
                  save.send(SaveDestinationChosen{std::move(i_path)});
                });
          },
          [this, &i_dispatch](const SaveFiles& i_save) {
            m_host.saveFiles(
                i_save.sources, i_save.destination,
                [save = i_dispatch.child<ToSave>()](
                    std::expected<uint64_t, base::Error> i_written) {
                  save.send(SaveFinished{std::move(i_written)});
                });
          },
          [this, &i_dispatch](const ChooseFiles&) {
            m_host.chooseFiles([files = i_dispatch.child<ToFiles>()](
                                   std::vector<std::filesystem::path> i_paths) {
              files.send(FilesChosen{std::move(i_paths)});
            });
          },
      },
      i_cmd);
}

}  // namespace iv::logcat
