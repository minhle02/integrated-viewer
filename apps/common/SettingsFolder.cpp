#include "SettingsFolder.h"

#include <SDL3/SDL_filesystem.h>

#include <memory>
#include <string>

namespace iv::apps {
namespace {

constexpr const char* ORGANIZATION = "IntegratedViewer";
constexpr const char* APPLICATION = "IntegratedViewer";

struct SdlFree {
  void operator()(char* const i_text) const { SDL_free(i_text); }
};

}  // namespace

std::expected<std::filesystem::path, base::Error> SettingsFolder::root() {
  // SDL makes the folder, and gives its name in UTF-8.
  const std::unique_ptr<char, SdlFree> folder(
      SDL_GetPrefPath(ORGANIZATION, APPLICATION));
  if (!folder) {
    return std::unexpected(base::Error{
        base::ERROR_CODE_IO, "the system gives no folder for settings"});
  }
  return std::filesystem::path(reinterpret_cast<const char8_t*>(folder.get()));
}

std::expected<std::filesystem::path, base::Error> SettingsFolder::of(
    const std::string_view i_profile) {
  const auto folder = root();
  if (!folder) {
    return std::unexpected(folder.error());
  }
  return *folder / "profiles" /
         std::u8string(i_profile.begin(), i_profile.end());
}

}  // namespace iv::apps
