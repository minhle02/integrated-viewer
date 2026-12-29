#pragma once

#include <cstddef>
#include <functional>
#include <optional>

#include "iv/logcat/ui/FieldSuggester.h"
#include "iv/plugin/host/PluginHost.h"

namespace iv::apps {

// The field listeners of the plugins of a window, as the log views ask for
// them. On the UI thread.
class WindowFieldSuggester final : public logcat::FieldSuggester {
 public:
  // The host must outlive this object. i_wake asks for the frame that a task of
  // the plugins needs: the views call this object after the tick of the frame.
  WindowFieldSuggester(plugin::PluginHost& o_host,
                       std::function<void()> i_wake);

  void see(const std::optional<logcat::FieldText>& i_field) override;
  const logcat::FieldRows& rows() override;
  bool isHeld() const override;
  void pick(size_t i_row, const logcat::FieldText& i_now) override;
  std::optional<logcat::FieldEdit> takeEdit(
      const logcat::FieldText& i_now) override;

 private:
  plugin::PluginHost& m_host;
  std::function<void()> m_wake;
  logcat::FieldRows m_rows;
};

}  // namespace iv::apps
