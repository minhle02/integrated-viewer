#pragma once

#include <map>
#include <string>
#include <vector>

#include "iv/plugin/core/Component.h"
#include "iv/ui/Look.h"

namespace iv::plugin {

// What the painter keeps between frames, for one tree. Keys are the nodes:
// a node that goes leaves a key that no node has, which does no harm.
struct ComponentPainterMemory {
  // The text of a TextField while the user edits it.
  std::map<const Component*, std::string> drafts;
  // The height of each node of a Row as it was drawn last, to put it in the
  // middle or at the end of the Row.
  std::map<const Component*, float> heights;
};

// Draws the tree of a page with the UI kit, in the current Dear ImGui area,
// and gives what the user did. Each value that the user changed is in the tree
// already: the events say which handlers to run. The host runs them after the
// paint, so a handler can change the tree with no harm to the paint.
//
// A Column puts its children down, a Row across: a child that grows takes the
// free width, and `width` sets the width of a control. Section has a title,
// Tabs a tab bar. A component that is not visible takes no room; one that is
// not enabled, or a tree that is not, is grey and takes no input.
class ComponentPainter {
 public:
  // i_root is a Column, such as the root of a page.
  static std::vector<ComponentEvent> draw(const Component& i_root,
                                          const ui::Look& i_look,
                                          bool i_enabled,
                                          ComponentPainterMemory& o_memory);
};

}  // namespace iv::plugin
