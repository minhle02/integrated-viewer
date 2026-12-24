#pragma once

#include <optional>
#include <string>

#include "FeatureLink.h"
#include "iv/mvu/Runtime.h"
#include "iv/terminal/app/TerminalUpdate.h"

namespace iv::apps {

// The link to the terminal feature.
class TerminalLink final : public FeatureLink {
 public:
  // i_runtime must outlive this object.
  explicit TerminalLink(mvu::Runtime<terminal::TerminalUpdate>& o_runtime)
      : m_runtime(o_runtime) {}

  bool active() const override;
  std::optional<std::string> chosen() const override;
  bool hasReady(const std::string& i_serial) const override;
  void choose(const std::string& i_serial) override;
  void stop() override;
  bool lost() const override;
  void start() override;

 private:
  mvu::Runtime<terminal::TerminalUpdate>& m_runtime;
};

}  // namespace iv::apps
