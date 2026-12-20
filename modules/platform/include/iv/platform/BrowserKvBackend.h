#pragma once

#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "iv/ports/KvBackend.h"

namespace iv::platform {

// The sections of one profile as entries of the page's localStorage, named
// <prefix><section>, such as "iv:default:logcat.ui". A set-aside section is
// <prefix><section>.bad. Entries of other names are not touched. Web only.
//
// localStorage is of the main thread. Any thread may call this: from another
// thread, the call goes to the main thread and waits there.
class BrowserKvBackend final : public ports::KvBackend {
 public:
  explicit BrowserKvBackend(std::string i_prefix);

  std::vector<std::string> list() override;
  std::expected<std::optional<std::string>, base::Error> load(
      std::string_view i_section) override;
  // Fails if the browser blocks localStorage or it is full.
  std::expected<void, base::Error> save(
      const ports::KvSection& i_section) override;
  void setAside(std::string_view i_section) override;

 private:
  std::string m_prefix;
};

}  // namespace iv::platform
