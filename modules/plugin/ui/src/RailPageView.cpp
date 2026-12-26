#include "iv/plugin/ui/RailPageView.h"

#include <imgui.h>

#include <algorithm>
#include <vector>

#include "iv/ui/Text.h"
#include "iv/ui/Tokens.h"

namespace iv::plugin {
namespace {

// The title of a page, over its tree.
constexpr float TITLE_SCALE = 1.5F;

const RailPageSpec* specOf(const LuaPlugin& i_plugin,
                           const std::string_view i_id) {
  const auto& pages = i_plugin.registry().railPages;
  const auto found = std::ranges::find(pages, i_id, &RailPageSpec::id);
  return found != pages.end() ? &*found : nullptr;
}

}  // namespace

void RailPageView::draw(LuaPlugin* const o_plugin, const std::string_view i_id,
                        const ui::Look& i_look,
                        ComponentPainterMemory& o_memory) {
  ImGui::BeginChild("rail-page", ImVec2(0.0F, 0.0F));
  ImGui::Indent(ui::SPACING_24);
  ImGui::Dummy(ImVec2(0.0F, ui::SPACING_16));
  ImGui::BeginGroup();
  const RailPageSpec* const spec =
      o_plugin != nullptr ? specOf(*o_plugin, i_id) : nullptr;
  if (spec == nullptr) {
    ui::Text::draw({.text = "This page is gone.", .kind = ui::TEXT_KIND_DIM},
                   i_look);
  } else {
    ImGui::PushFont(i_look.fonts.header.font,
                    i_look.fonts.text.size * TITLE_SCALE);
    ImGui::TextUnformatted(spec->title.c_str());
    ImGui::PopFont();
    ImGui::Dummy(ImVec2(0.0F, ui::SPACING_12));
    if (o_plugin->error()) {
      ui::Text::draw({.text = o_plugin->error()->message,
                      .kind = ui::TEXT_KIND_ERROR,
                      .wrap = true},
                     i_look);
    } else if (const Component* const tree = o_plugin->pageTree(i_id)) {
      // Room at the right, as at the left. The child is as high as the tree,
      // so the page scrolls, not the child.
      const float width =
          std::max(1.0F, ImGui::GetContentRegionAvail().x - ui::SPACING_24);
      ImGui::BeginChild("tree", ImVec2(width, 0.0F),
                        ImGuiChildFlags_AutoResizeY);
      const std::vector<ComponentEvent> events =
          ComponentPainter::draw(*tree, i_look, true, o_memory);
      ImGui::EndChild();
      // After the paint: a handler may change the tree.
      for (const ComponentEvent& event : events) {
        o_plugin->handle(event);
      }
    }
  }
  ImGui::EndGroup();
  ImGui::Dummy(ImVec2(0.0F, ui::SPACING_24));
  ImGui::Unindent(ui::SPACING_24);
  ImGui::EndChild();
}

}  // namespace iv::plugin
