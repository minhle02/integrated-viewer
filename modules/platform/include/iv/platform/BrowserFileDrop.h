#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "iv/platform/PickedFiles.h"

namespace iv::platform {

// A place on the canvas of the page, in the page's pixels.
struct BrowserPlace {
  float x = 0.0F;
  float y = 0.0F;
};

struct BrowserDrop {
  // As the file chooser gives them: nothing of them is read yet.
  std::vector<std::filesystem::path> files;
  // The names alone. A browser opens no folder.
  std::vector<std::filesystem::path> folders;
};

// What the user drags from the system over the page and drops there. It keeps
// every drag of files from the browser, which would leave the page to show the
// file, and from SDL, which would read the file into memory. Web only, main
// thread only, one at a time.
class BrowserFileDrop {
 public:
  // Whether a drop there counts. Of one that does not, nothing is kept.
  using Accepts = std::function<bool(BrowserPlace)>;
  using Done = std::function<void(BrowserDrop)>;

  // o_files must outlive this object. i_wake is called when the drag moves or
  // ends, and after i_done.
  BrowserFileDrop(PickedFiles& o_files, Accepts i_accepts, Done i_done,
                  std::function<void()> i_wake);
  BrowserFileDrop(const BrowserFileDrop&) = delete;
  BrowserFileDrop& operator=(const BrowserFileDrop&) = delete;
  ~BrowserFileDrop();

  // Where the drag is, or nothing while there is none.
  std::optional<BrowserPlace> dragAt() const { return m_at; }

  // From BrowserFileDrop.js.
  void moved(BrowserPlace i_at);
  void ended();
  bool begin(BrowserPlace i_at);
  void addFile(PickedFile i_file, const std::string& i_name);
  void addFolder(const std::string& i_name);
  void finish();

 private:
  PickedFiles& m_files;
  Accepts m_accepts;
  Done m_done;
  std::function<void()> m_wake;
  std::optional<BrowserPlace> m_at;
  BrowserDrop m_drop;  // the one being told
};

}  // namespace iv::platform
