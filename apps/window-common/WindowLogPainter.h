#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>

#include "iv/logcat/ui/LogPainter.h"
#include "iv/plugin/host/PluginHost.h"
#include "iv/ui/RowStyle.h"

namespace iv::apps {

// The painters of the plugins of a window, as the log views ask for them. It
// keeps each answer, so that Lua runs once for a row and not in each frame. An
// answer is kept by the panel and the text of the line. All of them go when
// what is applied to the log changes, or PluginHost::paintRevision.
class WindowLogPainter final : public logcat::LogPainter {
 public:
  // The most rows kept for each panel.
  static constexpr size_t MOST_KEPT = 4096U;

  // The host must outlive this object. i_redraw asks for one more frame.
  WindowLogPainter(plugin::PluginHost& o_host, std::function<void()> i_redraw);

  void see(const logcat::PaintView& i_view) override;
  const logcat::RowPaint& row(const logcat::Row& i_row,
                              const logcat::PaintPanel i_panel) override;
  std::span<const ui::TextPaint> query() override;

 private:
  // Drops the answers if the plugins would give others now.
  void follow();
  void forget();

  plugin::PluginHost* m_host;
  std::function<void()> m_redraw;
  std::optional<logcat::PaintView> m_view;
  uint64_t m_revision = 0U;
  std::array<std::unordered_map<std::string, logcat::RowPaint>,
             logcat::PAINT_PANEL_MAX>
      m_rows;
  std::optional<std::vector<ui::TextPaint>> m_query;
  const logcat::RowPaint m_none;
  // What a call works in.
  std::string m_text;
  std::vector<plugin::LogPaint> m_paints;
};

}  // namespace iv::apps
