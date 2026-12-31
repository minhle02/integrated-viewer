#pragma once

// The configuration of the app and a file that the user picks, as the plugins
// get them: ports. The window gives them. The plugins know nothing of what the
// configuration holds.

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace iv::plugin {

// A change of the configuration that a plugin asks for.
struct ApplyRequest {
  std::string plugin{};  // who asks
  std::string text{};    // the text of a configuration file
  bool replaceAll = false;
};

// The answer of a change.
struct ApplyDone {
  uint64_t ticket = 0U;
  std::string plugin{};
  std::string error{};                 // empty: it was applied
  std::vector<std::string> skipped{};  // what was not read
  // The configuration before and after.
  std::string before{};
  std::string after{};
};

// Calls come on the UI thread and return at once.
class ConfigAccess {
 public:
  ConfigAccess() = default;
  ConfigAccess(const ConfigAccess&) = delete;
  ConfigAccess& operator=(const ConfigAccess&) = delete;
  virtual ~ConfigAccess() = default;

  // All the configuration, as the text of a file.
  virtual std::string text() = 0;
  // Gives the ticket. The answer comes in a later frame, to
  // PluginHost::finishApply.
  virtual uint64_t apply(ApplyRequest i_request) = 0;
};

// The file that the user picked, or why there is none. The window fills it on
// the UI thread.
struct PickJob {
  bool done = false;
  std::string content;
  std::string name;
  std::string error;  // empty: a file was picked
};

class FilePicker {
 public:
  // A larger file is not read.
  static constexpr size_t MOST_BYTES = size_t{1} << 20U;

  FilePicker() = default;
  FilePicker(const FilePicker&) = delete;
  FilePicker& operator=(const FilePicker&) = delete;
  virtual ~FilePicker() = default;

  // Asks the user for a file. Never null.
  virtual std::shared_ptr<PickJob> pick() = 0;
};

}  // namespace iv::plugin
