#pragma once

#include <cstdint>
#include <expected>
#include <functional>

#include "iv/logcat/app/AppMsg.h"
#include "iv/logcat/app/AppState.h"
#include "iv/logcat/app/ScanGate.h"
#include "iv/plugin/core/LogAccess.h"
#include "iv/plugin/host/PluginHost.h"

namespace iv::apps {

// The log of a window for its plugins: the scans go through the gate of its
// engine, and the quick filter through the messages of the logcat app. It gives
// itself to the host, and takes itself away when it ends. On the UI thread.
class WindowLogAccess final : public plugin::LogAccess {
 public:
  // The gate and the host must outlive this object. i_read gives the state of
  // the logcat app now, and i_send takes what a plugin changes.
  WindowLogAccess(logcat::ScanGate& o_gate, plugin::PluginHost& o_host,
                  std::function<const logcat::AppState&()> i_read,
                  std::function<void(logcat::AppMsg)> i_send);
  WindowLogAccess(const WindowLogAccess&) = delete;
  WindowLogAccess& operator=(const WindowLogAccess&) = delete;
  ~WindowLogAccess() override;

  std::expected<uint64_t, plugin::LogScanFailure> count(
      plugin::LogIdKind i_kind) override;
  std::expected<uint64_t, plugin::LogScanFailure> find(
      const plugin::LogFind& i_find) override;
  void forget(uint64_t i_ticket) override;
  plugin::LogMark mark() const override;
  plugin::QuickTexts quickFilter() const override;
  void setQuickFilter(const plugin::QuickTexts& i_texts) override;

 private:
  // Gives an answer of the engine to the plugins.
  void finish(logcat::ScanDone i_done, bool i_isCount);

  logcat::ScanGate& m_gate;
  plugin::PluginHost& m_host;
  std::function<const logcat::AppState&()> m_read;
  std::function<void(logcat::AppMsg)> m_send;
};

}  // namespace iv::apps
