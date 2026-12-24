#pragma once

#include <optional>
#include <string>

namespace iv::apps {

// The way from the menu bar to one feature. The menu bar does not know the
// feature: it asks its link, and the link asks the feature's runtime.
class FeatureLink {
 public:
  virtual ~FeatureLink() = default;

  // Whether the feature is active: it starts, or runs.
  virtual bool active() const = 0;
  // The device that the feature has chosen now.
  virtual std::optional<std::string> chosen() const = 0;
  // Whether the feature's own list of devices has i_serial, and ready.
  virtual bool hasReady(const std::string& i_serial) const = 0;
  // Sends the feature its message for a chosen device. The feature takes it at
  // its next step.
  virtual void choose(const std::string& i_serial) = 0;
  // Sends the feature the message that stops it.
  virtual void stop() = 0;
  // Whether the feature ended by itself, with an error, and the user did not
  // ask for it: the device went away, or the connection broke. A stop by the
  // user, and a shell that exits, are not lost.
  virtual bool lost() const = 0;
  // Sends the feature the message of its Start button. The feature takes it
  // at its next step, and only if it can start.
  virtual void start() = 0;
  // Whether a start now would start as the app means it, such as a mirror on
  // a display that the device has. A start by itself waits until it is true.
  virtual bool startable() const { return true; }
  // Asks the feature again for what it needs to start. A start by itself
  // calls it every 2 seconds while it waits and the feature is not startable.
  virtual void refresh() {}
};

}  // namespace iv::apps
