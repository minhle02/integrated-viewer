#pragma once

#include <map>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "iv/kvstorage/Store.h"
#include "iv/logcat/ui/SideTabExtra.h"
#include "iv/plugin/core/LogcatPanelChoice.h"
#include "iv/plugin/host/PluginHost.h"
#include "iv/plugin/ui/ComponentPainter.h"

namespace iv::apps {

// The tab Plugins of the Logcat page: a drop-down of the plugins to show, and
// a section for each one that has a logcat panel. On the UI thread.
class WindowLogcatPanels final : public logcat::SideTabExtra {
 public:
  // The host and the store must outlive this object. The store keeps which
  // sections are hidden, open and closed; none: only for this run.
  WindowLogcatPanels(plugin::PluginHost& o_host, kvstorage::Store* o_store);

  // Once in each frame, before the draw: the panels that the frame before did
  // not draw are closed. True: the user asked to load the plugins again.
  bool newFrame();

  // Whether a plugin that is not off has a logcat panel.
  bool isOffered() const override;
  std::string_view label() const override;
  void draw(const ui::Look& i_look) override;

 private:
  using Plugins = std::vector<plugin::LuaPlugin*>;

  // The plugins with a panel, in the order of the host.
  Plugins panels() const;
  void drawShown(const Plugins& i_plugins, const ui::Look& i_look);
  void drawSection(plugin::LuaPlugin& o_plugin, bool i_alone,
                   const ui::Look& i_look);
  void drawBody(plugin::LuaPlugin& o_plugin, const ui::Look& i_look);
  void keep();

  plugin::PluginHost& m_host;
  kvstorage::Store* m_store;
  plugin::LogcatPanelChoice m_choice;
  // The plugins whose panels the last frame drew.
  std::set<std::string> m_drawn;
  // What the painter keeps for each panel, by plugin. It goes when the plugins
  // load again.
  std::map<std::string, plugin::ComponentPainterMemory> m_painted;
  uint64_t m_generation = 0U;
  bool m_reload = false;
};

}  // namespace iv::apps
