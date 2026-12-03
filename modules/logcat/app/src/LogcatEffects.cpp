#include "iv/logcat/app/LogcatEffects.h"

#include <cassert>
#include <filesystem>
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
          [this](const PostRequest& i_post) {
            // The app sends only what is accepted: a rejection is a bug.
            const auto posted = m_input.post(i_post.request);
            assert(posted.has_value());
            static_cast<void>(posted);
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
