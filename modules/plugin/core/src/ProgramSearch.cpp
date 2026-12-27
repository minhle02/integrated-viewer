#include "iv/plugin/core/ProgramSearch.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <format>
#include <system_error>
#include <utility>

namespace iv::plugin {
namespace {

bool isFile(const std::filesystem::path& i_path) {
  std::error_code ignored;
  return std::filesystem::is_regular_file(i_path, ignored);
}

// The parts of a list such as PATH, with no empty part.
std::vector<std::string_view> partsOf(const std::string_view i_list,
                                      const char i_separator) {
  std::vector<std::string_view> parts;
  size_t start = 0U;
  while (start <= i_list.size()) {
    const size_t end = std::min(i_list.find(i_separator, start), i_list.size());
    if (end > start) {
      parts.push_back(i_list.substr(start, end - start));
    }
    start = end + 1U;
  }
  return parts;
}

// A full path: "/x", and on Windows "C:\x" and "\\server\x" too.
bool isFullPath(const std::string_view i_program) {
  if (i_program.starts_with('/') || i_program.starts_with("\\\\")) {
    return true;
  }
  constexpr size_t DRIVE = 3U;
  return i_program.size() >= DRIVE &&
         std::isalpha(static_cast<unsigned char>(i_program[0])) != 0 &&
         i_program[1] == ':' && (i_program[2] == '\\' || i_program[2] == '/');
}

std::string variable(const char* const i_name) {
  const char* const value = std::getenv(i_name);
  return value == nullptr ? std::string() : std::string(value);
}

}  // namespace

std::optional<std::filesystem::path> ProgramSearch::find(
    const std::string_view i_program, const ProgramPlaces& i_places,
    std::string* const o_looked) {
  if (isFullPath(i_program)) {
    std::filesystem::path file(i_program);
    if (isFile(file)) {
      return file;
    }
    *o_looked = std::format("the full path {} is not a file", i_program);
    return std::nullopt;
  }
  if (std::ranges::find(i_places.assets, i_program) != i_places.assets.end()) {
    std::filesystem::path file = i_places.folder / i_program;
    if (isFile(file)) {
      return file;
    }
    *o_looked = std::format("the asset {} is not in {}", i_program,
                            i_places.folder.string());
    return std::nullopt;
  }
  if (i_program.find_first_of("/\\") != std::string_view::npos) {
    *o_looked = std::format(
        "{} is not in the assets of plugin.toml, and a path is not looked for "
        "on PATH",
        i_program);
    return std::nullopt;
  }
  // The name as it is, then with each end of PATHEXT.
  std::vector<std::string> names{std::string(i_program)};
  for (const std::string_view end :
       partsOf(i_places.pathExtensions, i_places.separator)) {
    names.push_back(std::format("{}{}", i_program, end));
  }
  const std::vector<std::string_view> folders =
      partsOf(i_places.path, i_places.separator);
  for (const std::string_view folder : folders) {
    for (const std::string& name : names) {
      std::filesystem::path file = std::filesystem::path(folder) / name;
      if (isFile(file)) {
        return file;
      }
    }
  }
  *o_looked =
      std::format("{} is not in the assets, nor in the {} folders of PATH",
                  i_program, folders.size());
  return std::nullopt;
}

std::optional<FoundProgram> ProgramSearch::starter(
    const std::filesystem::path& i_file,
    const std::optional<std::filesystem::path>& i_shell,
    const std::optional<std::filesystem::path>& i_powerShell) {
  const std::string end = i_file.extension().string();
  if (end == ".sh") {
    if (!i_shell) {
      return std::nullopt;
    }
    return FoundProgram{.program = *i_shell, .words = {i_file.string()}};
  }
  if (end == ".ps1") {
    if (!i_powerShell) {
      return std::nullopt;
    }
    return FoundProgram{
        .program = *i_powerShell,
        .words = {"-NoProfile", "-NonInteractive", "-ExecutionPolicy", "Bypass",
                  "-File", i_file.string()}};
  }
  return FoundProgram{.program = i_file, .words = {}};
}

ProgramPlaces ProgramSearch::placesOfMachine(
    std::filesystem::path i_folder,
    const std::span<const std::string> i_assets) {
  ProgramPlaces places;
  places.folder = std::move(i_folder);
  places.assets = i_assets;
  places.path = variable("PATH");
#if defined(_WIN32)
  places.pathExtensions = variable("PATHEXT");
  places.separator = ';';
#endif
  return places;
}

}  // namespace iv::plugin
