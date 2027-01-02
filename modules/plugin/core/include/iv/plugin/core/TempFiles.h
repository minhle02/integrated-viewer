#pragma once

// The temporary files of the plugins, as the plugins get them: a port. The
// window gives it. A helper writes the files, and the log reads them.

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace iv::plugin {

// Work on files, or a dialog, that ends once. The window fills it on the UI
// thread.
struct FileJob {
  bool done = false;
  std::string text;   // what the call gives; empty: it gives true
  std::string error;  // empty: it went well
  // In place of text, if the call gives a list.
  std::optional<std::vector<std::string>> list{};
};

// A new file that a plugin asks for.
struct TempFileRequest {
  std::string plugin{};  // who asks
  std::string name{};    // the name that the user sees
};

// A file that was made before.
struct TempFileRef {
  std::string plugin{};
  std::string path{};
};

// Files to save, joined in this order.
struct TempFileSave {
  std::string plugin{};
  std::vector<std::string> paths{};
  std::string name{};  // to start with: the user may pick another
};

// Calls come on the UI thread and return at once. No job is ever null. A plugin
// reaches only the files that were made for it.
class TempFiles {
 public:
  // The reasons that a plugin tells apart.
  static constexpr std::string_view BAD_NAME = "bad name";
  static constexpr std::string_view NOT_OWN =
      "not a temporary file of this plugin";
  static constexpr std::string_view IN_USE = "in use";
  static constexpr std::string_view BUSY = "busy";
  static constexpr std::string_view CANCELLED = "cancelled";

  TempFiles() = default;
  TempFiles(const TempFiles&) = delete;
  TempFiles& operator=(const TempFiles&) = delete;
  virtual ~TempFiles() = default;

  // A new place for a file. It gives the path. The folder is there, and the
  // file is not.
  virtual std::shared_ptr<FileJob> create(const TempFileRequest& i_request) = 0;
  // The paths of the files of a plugin that are there, oldest first, also those
  // of earlier runs and those that a helper still writes.
  virtual std::shared_ptr<FileJob> list(const std::string& i_plugin) = 0;
  // Removes a file with its folder. One that is gone already is no error.
  virtual std::shared_ptr<FileJob> remove(const TempFileRef& i_file) = 0;
  // Saves the files where the user says. It gives the name of the saved file.
  virtual std::shared_ptr<FileJob> saveAs(const TempFileSave& i_save) = 0;
};

}  // namespace iv::plugin
