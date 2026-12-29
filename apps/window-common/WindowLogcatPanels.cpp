#include "WindowLogcatPanels.h"

#include <imgui.h>

#include <algorithm>
#include <format>
#include <iterator>
#include <optional>
#include <utility>

#include "iv/plugin/host/LogcatPanelSettings.h"
#include "iv/ui/Button.h"
#include "iv/ui/CollapsibleSection.h"
#include "iv/ui/Dropdown.h"
#include "iv/ui/Text.h"
#include "iv/ui/Tokens.h"

namespace iv::apps {
namespace {

using Settings = plugin::LogcatPanelSettings;

const std::string& nameOf(const plugin::LuaPlugin& i_plugin) {
  return i_plugin.manifest().name;
}

}  // namespace

WindowLogcatPanels::WindowLogcatPanels(plugin::PluginHost& o_host,
                                       kvstorage::Store* const o_store)
    : m_host(o_host), m_store(o_store), m_choice(Settings::read(o_store)) {}

bool WindowLogcatPanels::newFrame() {
  if (m_generation != m_host.generation()) {
    m_generation = m_host.generation();
    m_painted.clear();
  }
  for (const auto& plugin : m_host.plugins()) {
    if (!m_drawn.contains(nameOf(*plugin))) {
      plugin->closeLogcatPanel();
    }
  }
  m_drawn.clear();
  return std::exchange(m_reload, false);
}

WindowLogcatPanels::Plugins WindowLogcatPanels::panels() const {
  Plugins found;
  for (const auto& plugin : m_host.plugins()) {
    if (!plugin->isOff() && plugin->registry().logcatPanel) {
      found.push_back(plugin.get());
    }
  }
  return found;
}

bool WindowLogcatPanels::isOffered() const { return !panels().empty(); }

std::string_view WindowLogcatPanels::label() const { return "Plugins"; }

void WindowLogcatPanels::draw(const ui::Look& i_look) {
  const Plugins plugins = panels();
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,
                      ImVec2(ui::SPACING_8, ui::SPACING_8));
  ImGui::BeginChild("logcat-panels", ImVec2(0.0F, 0.0F),
                    ImGuiChildFlags_AlwaysUseWindowPadding);
  ImGui::PopStyleVar();
  drawShown(plugins, i_look);
  ImGui::Dummy(ImVec2(0.0F, ui::SPACING_4));
  Plugins shown;
  std::ranges::copy_if(plugins, std::back_inserter(shown),
                       [this](const auto* const i_plugin) {
                         return Settings::isShown(m_choice, nameOf(*i_plugin));
                       });
  for (plugin::LuaPlugin* const plugin : shown) {
    drawSection(*plugin, shown.size() == 1U, i_look);
  }
  if (shown.empty()) {
    ui::Text::draw(
        {.text = "No plugin is shown. Check plugins in the list above.",
         .kind = ui::TEXT_KIND_DIM,
         .wrap = true},
        i_look);
  }
  ImGui::EndChild();
}

void WindowLogcatPanels::drawShown(const Plugins& i_plugins,
                                   const ui::Look& i_look) {
  std::vector<ui::DropdownOption> options;
  size_t shown = 0U;
  for (const plugin::LuaPlugin* const plugin : i_plugins) {
    const bool on = Settings::isShown(m_choice, nameOf(*plugin));
    shown += on ? 1U : 0U;
    ui::DropdownOption option;
    option.label = plugin->manifest().title;
    option.note = plugin->error() ? "failed" : "";
    option.checked = on;
    options.push_back(option);
  }
  const std::string label =
      shown == i_plugins.size()
          ? std::format("all {}", i_plugins.size())
          : std::format("{} of {}", shown, i_plugins.size());
  const float width = std::max(1.0F, ImGui::GetContentRegionAvail().x);
  ui::DropdownSpec spec;
  spec.id = "shown";
  spec.prefix = "Shown:";
  spec.label = label;
  spec.options = options;
  spec.width = width;
  spec.listWidth = width;
  spec.staysOpen = true;
  const std::optional<size_t> clicked = ui::Dropdown::draw(spec, i_look);
  if (clicked && *clicked < i_plugins.size()) {
    const std::string& name = nameOf(*i_plugins[*clicked]);
    Settings::setShown(m_choice, name, !Settings::isShown(m_choice, name));
    keep();
  }
}

void WindowLogcatPanels::drawSection(plugin::LuaPlugin& o_plugin,
                                     const bool i_alone,
                                     const ui::Look& i_look) {
  const std::string& name = nameOf(o_plugin);
  const bool open = Settings::isOpen(m_choice, name, i_alone);
  ImGui::PushID(name.c_str());
  if (ui::CollapsibleSection::header({.id = "title",
                                      .title = o_plugin.manifest().title,
                                      .open = open,
                                      .note = o_plugin.error() ? "failed" : "",
                                      .wrong = true},
                                     i_look)) {
    Settings::setOpen(m_choice, name, !open);
    keep();
  }
  if (open) {
    drawBody(o_plugin, i_look);
  }
  ImGui::PopID();
}

void WindowLogcatPanels::drawBody(plugin::LuaPlugin& o_plugin,
                                  const ui::Look& i_look) {
  m_drawn.insert(nameOf(o_plugin));
  // The body is as high as its tree, so the tab scrolls, not the body.
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,
                      ImVec2(ui::SPACING_4, ui::SPACING_8));
  ImGui::BeginChild(
      "body", ImVec2(0.0F, 0.0F),
      ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysUseWindowPadding);
  ImGui::PopStyleVar();
  // Opening may start build, and that may fail: the error is after it.
  o_plugin.openLogcatPanel();
  std::vector<plugin::ComponentEvent> events;
  if (o_plugin.error()) {
    ui::Text::draw({.text = o_plugin.error()->message,
                    .kind = ui::TEXT_KIND_ERROR,
                    .wrap = true},
                   i_look);
    m_reload |= ui::Button::draw({.id = "reload", .label = "Reload"}, i_look);
  } else if (const plugin::Component* const tree = o_plugin.logcatPanelTree()) {
    events = plugin::ComponentPainter::draw(*tree, i_look, true,
                                            m_painted[nameOf(o_plugin)]);
  }
  ImGui::EndChild();
  // After the paint: a handler may change the tree.
  for (const plugin::ComponentEvent& event : events) {
    o_plugin.handle(event);
  }
}

void WindowLogcatPanels::keep() {
  if (m_store != nullptr) {
    Settings::write(*m_store, m_choice);
  }
}

}  // namespace iv::apps
