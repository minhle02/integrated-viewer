#pragma once

#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace iv::plugin {

// Where helper.spawnProcess looks for a program.
struct ProgramPlaces {
  // The plugin's folder, and the paths of its assets.
  std::filesystem::path folder;
  std::span<const std::string> assets;
  // The value of PATH, and of PATHEXT on Windows (empty elsewhere).
  std::string path;
  std::string pathExtensions;
  // ';' on Windows, ':' elsewhere.
  char separator = ':';
};

// The program, and the words before the plugin's arguments: a script starts
// through its interpreter.
struct FoundProgram {
  std::filesystem::path program;
  std::vector<std::string> words;
};

// Finds the program of a helper: a full path, an asset path, then PATH.
class ProgramSearch {
 public:
  // The file, or none, with *o_looked set to where it looked.
  static std::optional<std::filesystem::path> find(
      std::string_view i_program, const ProgramPlaces& i_places,
      std::string* o_looked);
  // How the file starts: a .sh with i_shell, a .ps1 with i_powerShell. None:
  // a script with no interpreter.
  static std::optional<FoundProgram> starter(
      const std::filesystem::path& i_file,
      const std::optional<std::filesystem::path>& i_shell,
      const std::optional<std::filesystem::path>& i_powerShell);
  // The places of this machine: PATH and PATHEXT of the environment.
  static ProgramPlaces placesOfMachine(std::filesystem::path i_folder,
                                       std::span<const std::string> i_assets);
};

}  // namespace iv::plugin
