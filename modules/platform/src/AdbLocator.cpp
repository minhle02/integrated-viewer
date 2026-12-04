#include "iv/platform/AdbLocator.h"

#include <charconv>
#include <cstdlib>
#include <memory>
#include <string_view>
#include <system_error>
#include <vector>

namespace iv::platform {
namespace {

constexpr const char* const PROGRAM = "adb";
constexpr char PATH_SEPARATOR = ':';
constexpr uint16_t SERVER_PORT = 5037U;

bool isFile(const std::filesystem::path& i_path) {
  std::error_code ignored;
  return std::filesystem::is_regular_file(i_path, ignored);
}

std::string variable(const char* const i_name) {
  const char* const value = std::getenv(i_name);
  return value == nullptr ? std::string() : std::string(value);
}

}  // namespace

std::optional<std::filesystem::path> AdbLocator::find(
    const std::optional<std::filesystem::path>& i_chosen,
    const AdbSearch& i_search) {
  if (i_chosen) {
    return isFile(*i_chosen) ? i_chosen : std::nullopt;
  }
  std::vector<std::filesystem::path> folders;
  if (!i_search.androidHome.empty()) {
    folders.push_back(std::filesystem::path(i_search.androidHome) /
                      "platform-tools");
  }
  if (!i_search.home.empty()) {
    folders.push_back(std::filesystem::path(i_search.home) /
                      "Library/Android/sdk/platform-tools");
  }
  std::string_view rest = i_search.path;
  while (!rest.empty()) {
    const size_t end = rest.find(PATH_SEPARATOR);
    if (end != 0U) {
      folders.emplace_back(rest.substr(0U, end));
    }
    rest.remove_prefix(end == std::string_view::npos ? rest.size() : end + 1U);
  }
  for (const std::filesystem::path& folder : folders) {
    std::filesystem::path candidate = folder / PROGRAM;
    if (isFile(candidate)) {
      return candidate;
    }
  }
  return std::nullopt;
}

uint16_t AdbLocator::serverPort(const std::string& i_chosen) {
  uint16_t port = 0U;
  const std::string_view text = i_chosen;
  const char* const end = std::to_address(text.end());
  const auto [stop, error] =
      std::from_chars(std::to_address(text.begin()), end, port);
  if (error != std::errc{} || stop != end || port == 0U) {
    return SERVER_PORT;
  }
  return port;
}

uint16_t AdbLocator::serverPort() {
  return serverPort(variable("ANDROID_ADB_SERVER_PORT"));
}

AdbSearch AdbLocator::environment() {
  return {variable("ANDROID_HOME"), variable("HOME"), variable("PATH")};
}

}  // namespace iv::platform
