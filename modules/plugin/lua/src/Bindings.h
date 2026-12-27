#pragma once

#include <memory>

#include "iv/plugin/core/Component.h"
#include "iv/plugin/core/DeviceChannels.h"
#include "iv/plugin/core/OverlayScene.h"

struct lua_State;

namespace iv::plugin {

// What a script can reach: the globals of the plugin API.
class Bindings {
 public:
  // Adds the globals, and the registry references of `ui` and of the
  // scrcpyChannel tables to the context. Called in a protected call.
  static void install(lua_State* o_lua);

  // The column of a new card, with nothing in it.
  static std::shared_ptr<Component> newCard();
  // Pushes the card of the column, as build gets it.
  static void pushCard(lua_State* o_lua, std::shared_ptr<Component> i_root);

  // Pushes the `ui` table, and the scrcpyChannel table of a mirror.
  static void pushUi(lua_State* o_lua);
  static void pushScrcpyChannel(lua_State* o_lua, MirrorSlot i_slot);

  static const char* nameOfDirection(Direction i_direction);

  // Pushes an event of the mouse on the picture as a table:
  // { kind, x, y, steps }.
  static void pushEvent(lua_State* o_lua, const PointerEvent& i_event);
  // The reason of a capture's end: "cancelled" or "no device".
  static const char* reasonOf(CaptureEnd i_end);
  // The name of the global overlay of a mirror: firstMirrorWindowsOverlay or
  // secondMirrorWindowsOverlay.
  static const char* overlayNameOf(MirrorSlot i_slot);
};

}  // namespace iv::plugin
