#pragma once

#include <optional>
#include <string>

#include "FeatureLink.h"
#include "iv/mvu/Runtime.h"
#include "iv/scrcpy/app/MirrorUpdate.h"

namespace iv::apps {

// The link to the scrcpy feature.
class ScrcpyLink final : public FeatureLink {
 public:
  // i_runtime must outlive this object.
  explicit ScrcpyLink(mvu::Runtime<scrcpy::MirrorUpdate>& o_runtime)
      : m_runtime(o_runtime) {}

  bool active() const override;
  std::optional<std::string> chosen() const override;
  bool hasReady(const std::string& i_serial) const override;
  void choose(const std::string& i_serial) override;
  void stop() override;
  bool lost() const override;
  void start() override;
  // A display is picked, and the list of displays is known and has it.
  bool startable() const override;
  // Reads the list of displays again.
  void refresh() override;

 private:
  mvu::Runtime<scrcpy::MirrorUpdate>& m_runtime;
};

}  // namespace iv::apps
