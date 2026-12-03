#include "iv/logcat/app/LogcatEffects.h"

#include <cassert>
#include <filesystem>
#include <optional>
#include <utility>
#include <variant>
#include <vector>

#include "iv/mvu/Overloaded.h"

namespace iv::logcat {

LogcatEffects::LogcatEffects(InputManager& i_input, Host& i_host)
    : m_input(i_input), m_host(i_host) {}

void LogcatEffects::run(const Cmd& i_cmd,
                        const mvu::Dispatch<AppMsg>& i_dispatch) {
  std::visit(
      mvu::Overloaded{
          [this, &i_dispatch](const PostRequest& i_post) {
            auto posted = m_input.post(i_post.request);
            if (i_post.origin == REQUEST_ORIGIN_APP) {
              // The app sends only what is taken: a refusal is a bug.
              assert(posted.has_value());
              return;
            }
            std::optional<RequestError> error;
            if (!posted) {
              error = std::move(posted.error());
            }
            i_dispatch.send(RequestReplied{
                i_post.origin, i_post.startsLoad && posted.has_value(),
                std::move(error)});
          },
          [this](const SetClipboard& i_clipboard) {
            m_host.setClipboard(i_clipboard.text);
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
