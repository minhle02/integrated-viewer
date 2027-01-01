#pragma once

#include <expected>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "iv/plugin/core/SystemAccess.h"
#include "iv/plugin/host/PluginHost.h"

namespace iv::apps {

// What the plugins of a window reach of the system. It gives itself to the
// host, and takes itself away when it ends. On the UI thread.
class WindowSystemAccess final : public plugin::SystemAccess {
 public:
  using Named = std::function<void(std::optional<std::filesystem::path>)>;

  // What the platform does for it.
  struct Calls {
    // Shows the dialog that names a file to write, which starts with a name,
    // and calls back once, later, with none if it was given up. Empty: there is
    // no such dialog.
    std::function<void(const std::string&, Named)> chooseSaveFile{};
    // Opens a URL outside the app, or gives the reason.
    std::function<std::expected<void, std::string>(const std::string&)>
        openUrl{};
  };

  // The host must outlive this object.
  WindowSystemAccess(plugin::PluginHost& o_host, Calls i_calls);
  WindowSystemAccess(const WindowSystemAccess&) = delete;
  WindowSystemAccess& operator=(const WindowSystemAccess&) = delete;
  ~WindowSystemAccess() override;

  std::shared_ptr<plugin::FileJob> chooseSaveFile(
      const std::string& i_name) override;
  std::expected<void, std::string> openUrl(const std::string& i_url) override;

  // Whether it is an http or https URL with a host, as one goes to a browser.
  static bool isWebUrl(std::string_view i_url);

 private:
  plugin::PluginHost& m_host;
  Calls m_calls;
  // A dialog is open. Shared, as the answer may come after this object.
  std::shared_ptr<bool> m_choosing = std::make_shared<bool>(false);
};

}  // namespace iv::apps
