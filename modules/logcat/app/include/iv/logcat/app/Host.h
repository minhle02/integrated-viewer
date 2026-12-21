#pragma once

#include <functional>
#include <string>
#include <vector>

#include "iv/ports/FileRef.h"

namespace iv::logcat {

// What the app needs from every system it runs on. Each app implements it.
// What can be done with the files of a volume is the volume's own.
class Host {
 public:
  using FilesDone = std::function<void(std::vector<ports::FileRef>)>;

  virtual ~Host() = default;

  // Lets the user choose files, without waiting for the choice. i_done is
  // called once, on the UI thread, with none if the choice was given up.
  virtual void chooseFiles(FilesDone i_done) = 0;

  // Puts text, in UTF-8, on the clipboard.
  virtual void setClipboard(const std::string& i_text) = 0;

  // Opens a new window of the app that goes on from this one, with a fork
  // ticket (ForkTicket::encode). False if it cannot, which is so of an app
  // that does not fork.
  virtual bool openWindow(const std::string& i_ticket) {
    static_cast<void>(i_ticket);
    return false;
  }
};

}  // namespace iv::logcat
