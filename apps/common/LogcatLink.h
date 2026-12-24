#pragma once

#include <optional>
#include <string>

#include "FeatureLink.h"
#include "iv/logcat/app/AppUpdate.h"
#include "iv/mvu/Runtime.h"

namespace iv::apps {

// The link to the logcat feature.
class LogcatLink final : public FeatureLink {
 public:
  // i_runtime must outlive this object.
  explicit LogcatLink(mvu::Runtime<logcat::AppUpdate>& o_runtime)
      : m_runtime(o_runtime) {}

  bool active() const override;
  std::optional<std::string> chosen() const override;
  bool hasReady(const std::string& i_serial) const override;
  void choose(const std::string& i_serial) override;
  void stop() override;
  bool lost() const override;
  void start() override;

 private:
  mvu::Runtime<logcat::AppUpdate>& m_runtime;
};

}  // namespace iv::apps
