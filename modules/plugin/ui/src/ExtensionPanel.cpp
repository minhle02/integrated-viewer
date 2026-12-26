#include "iv/plugin/ui/ExtensionPanel.h"

#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>

#include "ButtonFlags.h"
#include "PanelCanvas.h"
#include "PanelPaint.h"
#include "iv/plugin/core/CardFlow.h"
#include "iv/plugin/core/IconNames.h"
#include "iv/plugin/core/Layout.h"
#include "iv/plugin/core/RotaryGeometry.h"
#include "iv/plugin/core/SliderGeometry.h"
#include "iv/plugin/lua/LuaPlugin.h"
#include "iv/plugin/ui/PanelMetrics.h"
#include "iv/ui/Dropdown.h"
#include "iv/ui/EmptyState.h"
#include "iv/ui/Theme.h"
#include "iv/ui/Tooltip.h"

namespace iv::plugin {
namespace {

constexpr float CORNER = 6.0F;
constexpr float DISABLED_ALPHA = 0.45F;
constexpr float RELOAD_HEIGHT = 22.0F;
// Between the buttons of the modes and Reload.
constexpr float MODES_GAP = 6.0F;
constexpr float GRIP_SIZE = 14.0F;
// How wide the strip along a side is, inside the window, that resizes it.
constexpr float EDGE_SIZE = 6.0F;
constexpr float SCROLL_STEP = 40.0F;
constexpr float SCROLLBAR_WIDTH = 3.0F;
constexpr float TRACE_LINE_HEIGHT = 14.0F;
constexpr size_t MOST_TRACE_LINES = 8U;
constexpr float ERROR_ICON_WIDTH = 20.0F;
// In place of a card whose mirror does not run.
constexpr std::string_view STARTS_WITH_MIRROR = "Starts with the mirror";

struct Pressed {
  bool hovered = false;
  bool held = false;
  bool pressed = false;
};

// An area of the window that takes the mouse as a button does. In a window
// with no scrolling extent of its own, so there is no item size.
Pressed claim(const ImGuiID i_id, const Rect& i_rect,
              const ImGuiButtonFlags i_flags) {  // from ButtonFlags::of
  const ImRect box(PanelPaint::corner(i_rect), PanelPaint::farCorner(i_rect));
  Pressed result;
  if (!ImGui::ItemAdd(box, i_id)) {
    return result;
  }
  result.pressed =
      ImGui::ButtonBehavior(box, i_id, &result.hovered, &result.held, i_flags);
  return result;
}

Rect shifted(const Rect& i_rect, const Point& i_by) {
  return {i_rect.x + i_by.x, i_rect.y + i_by.y, i_rect.width, i_rect.height};
}

std::string firstLineOf(const std::string& i_text) {
  return i_text.substr(0U, i_text.find('\n'));
}

// The pressed part, as what has to be done when it is let go.
struct Held {
  const Component* component = nullptr;
  std::optional<RotaryPart> part;
  LuaPlugin* plugin = nullptr;
  // The short form of a key: it goes up.
  std::optional<uint32_t> keyUp;
  // What runs on release, in the plugin.
  Action onRelease;
  CallArgs releaseArgs;
};

// The card of one plugin as it is laid out for a width.
struct CardView {
  LuaPlugin* plugin = nullptr;
  Arranged arranged;
  // The top left of the card, from the top left of the cards, and its size.
  Point at;
  float width = 0.0F;
  float height = 0.0F;
  // For a card of a plugin that is off.
  std::string headline;
  std::vector<std::string> trace;
  float headlineHeight = 0.0F;
  // For a card whose mirror does not run: a note in its place.
  std::string note;
};

}  // namespace

struct ExtensionPanel::Impl {
  Impl(PluginHost& o_host, const MirrorSlot i_slot, PanelChoice i_choice,
       ChoiceChanged i_onChoice)
      : host(o_host),
        slot(i_slot),
        choice(std::move(i_choice)),
        onChoice(std::move(i_onChoice)),
        generation(o_host.generation()),
        // A window of its own for each panel: Dear ImGui names a window that
        // is not a child by its name alone.
        windowName(std::format("##iv-plugins-{}", static_cast<void*>(this))) {}

  PluginHost& host;
  // The mirror of the panel: its cards, and where their keys go.
  MirrorSlot slot;

  // The mode and the plugin of Single, and the change that the user asked for
  // in this frame: it is made after the frame, as a reload is.
  PanelChoice choice;
  ChoiceChanged onChoice;
  std::optional<PanelChoice> choiceAsked;

  // The window.
  bool placed = false;
  // Where the window is, and how big, as it is drawn now: the wanted values,
  // made to fit the area. The wanted values are the user's: a smaller area
  // does not change them, so the window gets its size back when the area grows.
  Point pos;
  Point size;
  Point wantedPos;
  Point wantedSize;
  // The user moved or resized the window in this frame.
  bool userChanged = false;
  // The area that the window stays in, as it was at the last frame.
  Rect area;
  // From the press on a side of the window: how far the mouse was from the
  // side, so the side follows the mouse.
  Point grabOffset;
  float scroll = 0.0F;
  Rect lastRect;
  bool reloadAsked = false;

  // The plugins as the window shows them.
  uint64_t generation;
  // The name of the window, which no other panel has.
  std::string windowName;
  std::vector<CardView> cards;
  float cardsWidth = -1.0F;
  uint64_t cardsGeneration = ~uint64_t{0};
  // For each plugin of the panel: whether it failed, and the tree of its card.
  std::vector<std::pair<bool, const Component*>> cardsState;
  PanelChoice cardsChoice;
  float cardsHeight = 0.0F;
  // Each card as it was drawn last, in the window.
  std::vector<std::pair<std::string, Rect>> drawnCards;

  // What is held.
  std::optional<Held> held;
  struct CustomPress {
    LuaPlugin* plugin;
    const Custom* custom;
  };
  std::vector<CustomPress> customs;
  std::unordered_map<ImGuiID, bool> hitHeld;
  // The task that the last press of a button started, while it may run: the
  // button stays lit until it ends, such as while the user selects a region.
  std::unordered_map<const Component*, uint64_t> running;
  float wheelCarry = 0.0F;

  // ---- Releasing

  // A key of a short form, to the panel's mirror. Dropped with no mirror.
  void sendKey(const KeyAction i_action, const uint32_t i_code) const {
    if (ScrcpyChannel* const channel = host.scrcpyChannel(slot);
        channel != nullptr && channel->ready()) {
      channel->key(i_action, i_code);
    }
  }

  // A command of a short form, to the device of the window.
  void sendShell(const std::string& i_command) const {
    if (AdbDeviceChannel* const channel = host.adbDeviceChannel();
        channel != nullptr && channel->ready()) {
      channel->shell(i_command);
    }
  }

  void runRelease(const Held& i_held) {
    if (i_held.keyUp) {
      sendKey(KEY_ACTION_UP, *i_held.keyUp);
    }
    if (i_held.plugin == nullptr) {
      return;
    }
    if (const auto* const shell = std::get_if<ShellForm>(&i_held.onRelease)) {
      sendShell(shell->command);
    } else if (const auto* const key =
                   std::get_if<KeyForm>(&i_held.onRelease)) {
      sendKey(KEY_ACTION_UP, key->code);
    } else if (const auto* const function =
                   std::get_if<FunctionRef>(&i_held.onRelease)) {
      i_held.plugin->call(*function, i_held.releaseArgs, slot);
    }
  }

  void releaseAll() {
    if (held) {
      const Held let = std::move(*held);
      held.reset();
      runRelease(let);
    }
    const std::vector<CustomPress> pressed = std::move(customs);
    customs.clear();
    for (const CustomPress& press : pressed) {
      press.plugin->releaseCustom(*press.custom, slot);
    }
  }

  // The plugins went: no Lua runs, and only a key that is down goes up.
  void dropStale() {
    if (held && held->keyUp) {
      sendKey(KEY_ACTION_UP, *held->keyUp);
    }
    held.reset();
    customs.clear();
    hitHeld.clear();
    running.clear();
    cards.clear();
    cardsWidth = -1.0F;
  }

  // ---- Pressing

  // Runs an action once. A key goes down and up: for a click on a ring.
  void runOnce(LuaPlugin& o_plugin, const Action& i_action,
               const CallArgs& i_args) {
    if (const auto* const shell = std::get_if<ShellForm>(&i_action)) {
      sendShell(shell->command);
    } else if (const auto* const key = std::get_if<KeyForm>(&i_action)) {
      sendKey(KEY_ACTION_DOWN, key->code);
      sendKey(KEY_ACTION_UP, key->code);
    } else if (const auto* const function =
                   std::get_if<FunctionRef>(&i_action)) {
      o_plugin.call(*function, i_args, slot);
    }
  }

  // The press of an action that is held until the mouse goes up.
  // i_plainArgs: what onPressed and onReleased are called with. Gives the task
  // of a function that did not end at once.
  std::optional<uint64_t> pressAction(LuaPlugin& o_plugin,
                                      const Action& i_action,
                                      const CallArgs& i_pressArgs,
                                      const CallArgs& i_releaseArgs,
                                      const CallArgs& i_plainArgs, Held& o_held,
                                      const bool i_functionAtRelease) {
    std::optional<uint64_t> task;
    if (const auto* const shell = std::get_if<ShellForm>(&i_action)) {
      sendShell(shell->command);
    } else if (const auto* const key = std::get_if<KeyForm>(&i_action)) {
      sendKey(KEY_ACTION_DOWN, key->code);
      o_held.keyUp = key->code;
    } else if (const auto* const function =
                   std::get_if<FunctionRef>(&i_action)) {
      task = o_plugin.call(*function, i_pressArgs, slot);
      if (i_functionAtRelease) {
        o_held.onRelease = *function;
        o_held.releaseArgs = i_releaseArgs;
      }
    } else if (const auto* const pair = std::get_if<PressedForm>(&i_action)) {
      if (pair->pressed) {
        task = o_plugin.call(*pair->pressed, i_plainArgs, slot);
      }
      if (pair->released) {
        o_held.onRelease = *pair->released;
        o_held.releaseArgs = i_plainArgs;
      }
    }
    return task;
  }

  // The task that a press of the button started runs still.
  bool taskRuns(const LuaPlugin& i_plugin, const Component& i_component) {
    const auto found = running.find(&i_component);
    if (found == running.end()) {
      return false;
    }
    if (!i_plugin.runs(found->second)) {
      running.erase(found);
      return false;
    }
    return true;
  }

  void pressIconButton(LuaPlugin& o_plugin, const Component& i_component,
                       const IconButton& i_button) {
    Held let;
    let.component = &i_component;
    let.plugin = &o_plugin;
    const CallArgs plain{CALL_KIND_PLAIN, 0, DIRECTION_UP, false};
    const std::optional<uint64_t> task =
        pressAction(o_plugin, i_button.press, plain, {}, plain, let, false);
    if (task) {
      running[&i_component] = *task;
    } else {
      running.erase(&i_component);
    }
    // The release slot is its own action.
    let.onRelease = i_button.release;
    let.releaseArgs = plain;
    held = std::move(let);
  }

  // A press of a button that is lit, as its task runs: the task ends, and
  // nothing else runs, at the press or at the release. So a button whose
  // onPressed loops, such as one that selects regions again and again, is
  // turned on and off.
  void toggleOff(LuaPlugin& o_plugin, const Component& i_component) {
    const uint64_t task = running.at(&i_component);
    running.erase(&i_component);
    Held let;
    let.component = &i_component;
    let.plugin = &o_plugin;
    held = std::move(let);  // it looks pressed until the release
    o_plugin.cancel(task);
  }

  void pressRotary(LuaPlugin& o_plugin, const Component& i_component,
                   const RotaryControl& i_knob, const RotaryPart& i_part) {
    Held let;
    let.component = &i_component;
    let.part = i_part;
    let.plugin = &o_plugin;
    const RotaryActions& actions = i_knob.actions;
    if (i_part.kind == ROTARY_PART_KIND_CENTER) {
      pressAction(o_plugin, actions.center,
                  {CALL_KIND_PRESS, 0, DIRECTION_UP, true},
                  {CALL_KIND_RELEASE, 0, DIRECTION_UP, false},
                  {CALL_KIND_PLAIN, 0, DIRECTION_UP, false}, let, true);
    } else if (i_part.kind == ROTARY_PART_KIND_NUDGE) {
      const Action& own = actions.nudge.at(i_part.direction);
      const Action& action =
          std::holds_alternative<std::monostate>(own) ? actions.nudgeAll : own;
      pressAction(o_plugin, action,
                  {CALL_KIND_NUDGE, 0, i_part.direction, true},
                  {CALL_KIND_NUDGE, 0, i_part.direction, false},
                  {CALL_KIND_DIRECTION, 0, i_part.direction, false}, let, true);
    } else {
      step(o_plugin, i_knob,
           i_part.kind == ROTARY_PART_KIND_RING_CLOCKWISE ? 1 : -1);
    }
    held = std::move(let);
  }

  // One step of the ring: +1 is clockwise.
  void step(LuaPlugin& o_plugin, const RotaryControl& i_knob,
            const int32_t i_steps) {
    const Action& action = i_steps > 0 ? i_knob.actions.clockwise
                                       : i_knob.actions.counterClockwise;
    runOnce(o_plugin, action, {CALL_KIND_ROTATE, i_steps, DIRECTION_UP, false});
  }

  // ---- Layout of the cards

  // The plugins of the panel: those that registered a card, and those that
  // failed, so that their error shows.
  std::vector<LuaPlugin*> panelPlugins() const {
    std::vector<LuaPlugin*> found;
    for (const auto& plugin : host.plugins()) {
      if (plugin->hasCard() || plugin->error()) {
        found.push_back(plugin.get());
      }
    }
    return found;
  }

  // The plugin that Single shows: the chosen one, or the first one if it is
  // not there. Null with no plugins.
  LuaPlugin* shownPlugin() const {
    const std::vector<LuaPlugin*> plugins = panelPlugins();
    for (LuaPlugin* const plugin : plugins) {
      if (plugin->manifest().name == choice.chosen) {
        return plugin;
      }
    }
    return plugins.empty() ? nullptr : plugins.front();
  }

  // Whether Grid leaves out the card of the plugin.
  bool isHidden(const std::string& i_id) const {
    return std::ranges::binary_search(choice.hidden, i_id);
  }

  // Whether the plugins are there, and Grid shows none of them.
  bool allHidden() const {
    const std::vector<LuaPlugin*> plugins = panelPlugins();
    return choice.mode == PANEL_MODE_GRID && !plugins.empty() &&
           std::ranges::all_of(plugins, [this](const LuaPlugin* i_plugin) {
             return isHidden(i_plugin->manifest().name);
           });
  }

  // The card of a plugin in a width, at the top left.
  CardView cardOf(LuaPlugin& o_plugin, const float i_width,
                  const ui::Look& i_look) const {
    CardView card;
    card.plugin = &o_plugin;
    card.width = i_width;
    const float inner = i_width - 2.0F * (1.0F + PANEL_CARD_PADDING);
    const float top =
        2.0F + 2.0F * PANEL_CARD_PADDING + PANEL_CARD_TITLE_HEIGHT;
    if (o_plugin.error()) {
      const std::string& message = o_plugin.error()->message;
      card.headline = firstLineOf(message);
      for (size_t start = message.find('\n'); start != std::string::npos;) {
        const size_t end = message.find('\n', start + 1U);
        const std::string line = message.substr(
            start + 1U,
            end == std::string::npos ? std::string::npos : end - start - 1U);
        // The traceback's own first line only repeats that it is one.
        if (!line.empty() && card.trace.size() < MOST_TRACE_LINES) {
          card.trace.push_back(line);
        }
        start = end;
      }
      const ui::FontRef& font = i_look.fonts.text;
      card.headlineHeight =
          font.font
              ->CalcTextSizeA(font.size, FLT_MAX, inner - ERROR_ICON_WIDTH,
                              card.headline.c_str())
              .y;
      card.height =
          top + card.headlineHeight +
          (card.trace.empty()
               ? 0.0F
               : PANEL_CARD_PADDING +
                     TRACE_LINE_HEIGHT * static_cast<float>(card.trace.size()));
    } else if (const Component* const tree = o_plugin.cardTree(slot)) {
      card.arranged = Layout::arrange(*tree, {0.0F, 0.0F}, inner);
      card.height = top + card.arranged.height;
    } else {
      // The mirror does not run: the card has no tree yet.
      card.note = STARTS_WITH_MIRROR;
      card.height = top + i_look.fonts.text.size;
    }
    return card;
  }

  // Lays out the cards for the width of the window, in the mode.
  // What the cards show now, for each plugin of the panel.
  std::vector<std::pair<bool, const Component*>> stateOfCards() const {
    std::vector<std::pair<bool, const Component*>> state;
    for (const LuaPlugin* const plugin : panelPlugins()) {
      state.emplace_back(plugin->error().has_value(), plugin->cardTree(slot));
    }
    return state;
  }

  void ensureCards(const float i_width, const ui::Look& i_look) {
    std::vector<std::pair<bool, const Component*>> state = stateOfCards();
    if (i_width == cardsWidth && host.generation() == cardsGeneration &&
        state == cardsState && choice == cardsChoice) {
      return;
    }
    cardsWidth = i_width;
    cardsGeneration = host.generation();
    cardsState = std::move(state);
    cardsChoice = choice;
    cards.clear();
    cardsHeight = 0.0F;
    const float body = i_width - 2.0F * PANEL_BODY_PADDING;
    if (choice.mode == PANEL_MODE_SINGLE) {
      if (LuaPlugin* const plugin = shownPlugin()) {
        const float width = std::min(body, PANEL_SINGLE_MAX_WIDTH);
        CardView card = cardOf(*plugin, width, i_look);
        card.at = {(body - width) / 2.0F, 0.0F};
        cardsHeight = card.height;
        cards.push_back(std::move(card));
      }
      return;
    }
    const Columns columns = CardFlow::columnsFor(
        body, {.least = PANEL_COLUMN_MIN_WIDTH, .gap = PANEL_CARD_GAP});
    std::vector<float> heights;
    for (LuaPlugin* const plugin : panelPlugins()) {
      if (isHidden(plugin->manifest().name)) {
        continue;
      }
      cards.push_back(cardOf(*plugin, columns.width, i_look));
      heights.push_back(cards.back().height);
    }
    const Flowed flowed = CardFlow::flow(heights, columns);
    for (size_t index = 0U; index < cards.size(); ++index) {
      cards.at(index).at = flowed.at.at(index);
    }
    cardsHeight = flowed.height;
  }

  // The height of the strip under the title bar: the drop-down of the mode.
  static float stripHeight() { return PANEL_BODY_PADDING + PANEL_PICK_HEIGHT; }

  // ---- The window

  // Sets io_pos and io_size to the wanted values, made to fit i_bounds.
  void fit(const Rect& i_bounds, Point& io_pos, Point& io_size) const {
    io_size.x =
        std::clamp(wantedSize.x, std::min(PANEL_MIN_WIDTH, i_bounds.width),
                   i_bounds.width);
    io_size.y =
        std::clamp(wantedSize.y, std::min(PANEL_MIN_HEIGHT, i_bounds.height),
                   i_bounds.height);
    io_pos.x = std::clamp(wantedPos.x, i_bounds.x,
                          i_bounds.x + i_bounds.width - io_size.x);
    io_pos.y = std::clamp(wantedPos.y, i_bounds.y,
                          i_bounds.y + i_bounds.height - io_size.y);
  }

  void place(const Rect& i_bounds, const ui::Look& i_look) {
    if (!placed) {
      wantedSize.x = std::min(PANEL_WIDTH, i_bounds.width);
      ensureCards(wantedSize.x, i_look);
      const float wanted = PANEL_TITLE_HEIGHT + stripHeight() +
                           2.0F * PANEL_BODY_PADDING + cardsHeight;
      wantedSize.y = std::min(i_bounds.height - 2.0F * PANEL_EDGE, wanted);
      wantedPos = {i_bounds.x + PANEL_EDGE, i_bounds.y + PANEL_EDGE};
      placed = true;
    }
    area = i_bounds;
    fit(i_bounds, pos, size);
  }

  // After the user moved or resized the window: what is drawn is now what the
  // user wants, kept inside the area.
  void commitUserChange(const Rect& i_bounds) {
    wantedPos = pos;
    wantedSize = size;
    fit(i_bounds, pos, size);
    wantedPos = pos;
    wantedSize = size;
    userChanged = false;
  }

  void draw(const Rect& i_bounds, const bool i_enabled,
            const ui::Look& i_look) {
    // New plugins, or a card that started or stopped with its mirror: what
    // is held of the old trees is let go.
    if (host.generation() != generation) {
      dropStale();
      generation = host.generation();
    } else if (stateOfCards() != cardsState) {
      dropStale();
    }
    const ImGuiIO& io = ImGui::GetIO();
    if ((held || !customs.empty()) &&
        (!ImGui::IsMouseDown(ImGuiMouseButton_Left) || !i_enabled ||
         io.AppFocusLost)) {
      releaseAll();
    }
    if (i_bounds.width <= 0.0F || i_bounds.height <= 0.0F) {
      return;
    }
    place(i_bounds, i_look);
    ensureCards(size.x, i_look);
    drawWindow(i_bounds, i_enabled, i_look);
    if (userChanged) {
      commitUserChange(i_bounds);
    }
    if (reloadAsked) {
      reloadAsked = false;
      releaseAll();
      host.reload();
      dropStale();
      generation = host.generation();
      scroll = 0.0F;
    }
    if (choiceAsked) {
      PanelChoice next = std::move(*choiceAsked);
      choiceAsked.reset();
      releaseAll();
      choice = std::move(next);
      scroll = 0.0F;
      if (onChoice) {
        onChoice(choice);
      }
    }
  }

  void drawWindow(const Rect& i_bounds, const bool i_enabled,
                  const ui::Look& i_look) {
    const auto tone = [&i_look](const ui::ColorToken i_token) {
      return ui::Theme::packed(ui::Theme::color(i_look.theme, i_token));
    };
    ImGui::SetNextWindowPos(ImVec2(pos.x, pos.y));
    ImGui::SetNextWindowSize(ImVec2(size.x, size.y));
    const auto flags = static_cast<ImGuiWindowFlags>(
        static_cast<uint32_t>(ImGuiWindowFlags_NoTitleBar) |
        static_cast<uint32_t>(ImGuiWindowFlags_NoResize) |
        static_cast<uint32_t>(ImGuiWindowFlags_NoMove) |
        static_cast<uint32_t>(ImGuiWindowFlags_NoCollapse) |
        static_cast<uint32_t>(ImGuiWindowFlags_NoScrollbar) |
        static_cast<uint32_t>(ImGuiWindowFlags_NoScrollWithMouse) |
        static_cast<uint32_t>(ImGuiWindowFlags_NoSavedSettings) |
        static_cast<uint32_t>(ImGuiWindowFlags_NoFocusOnAppearing) |
        static_cast<uint32_t>(ImGuiWindowFlags_NoNavFocus));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0F, 0.0F));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0F);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, CORNER);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, tone(ui::COLOR_TOKEN_PANEL));
    ImGui::PushStyleColor(ImGuiCol_Border, tone(ui::COLOR_TOKEN_STRONG));
    const bool open = ImGui::Begin(windowName.c_str(), nullptr, flags);
    ImGui::PopStyleColor(2);
    ImGui::PopStyleVar(3);
    if (open) {
      drawContent(i_bounds, i_enabled, i_look);
    }
    ImGui::End();
    lastRect = {pos.x, pos.y, size.x, size.y};
  }

  void drawTitle(const bool i_enabled, const ui::Look& i_look,
                 const PaintContext& i_context) {
    ImDrawList& list = *i_context.list;
    const ImGuiIO& io = ImGui::GetIO();
    const Rect bar{pos.x, pos.y, size.x, PANEL_TITLE_HEIGHT};
    list.AddRectFilled(PanelPaint::corner(bar), PanelPaint::farCorner(bar),
                       PanelPaint::color(i_context, ui::COLOR_TOKEN_BAR),
                       CORNER, ImDrawFlags_RoundTop);
    list.AddLine(ImVec2(bar.x, bar.y + bar.height),
                 ImVec2(bar.x + bar.width, bar.y + bar.height),
                 PanelPaint::color(i_context, ui::COLOR_TOKEN_LINE));

    // Reload is at the right.
    const ui::FontRef& font = i_look.fonts.header;
    const std::string rotate = IconNames::glyphOf("rotate-cw").value_or("");
    const std::string label = rotate + " Reload";
    const float labelWidth =
        i_look.fonts.text.font
            ->CalcTextSizeA(font.size, FLT_MAX, 0.0F, label.c_str())
            .x;
    const Rect reload{pos.x + size.x - PANEL_BODY_PADDING - labelWidth - 16.0F,
                      pos.y + (PANEL_TITLE_HEIGHT - RELOAD_HEIGHT) / 2.0F,
                      labelWidth + 16.0F, RELOAD_HEIGHT};
    // Grid and Single are left of Reload.
    const Rect modes{reload.x - MODES_GAP - 2.0F * PANEL_MODE_BUTTON_WIDTH,
                     reload.y, 2.0F * PANEL_MODE_BUTTON_WIDTH, RELOAD_HEIGHT};
    // The rest of the bar moves the window.
    const Rect drag{pos.x, pos.y, modes.x - pos.x - 4.0F, PANEL_TITLE_HEIGHT};
    const Pressed dragging =
        claim(ImGui::GetID("move"), drag,
              ButtonFlags::of({ImGuiButtonFlags_PressedOnClick}));
    if (dragging.held) {
      pos.x += io.MouseDelta.x;
      pos.y += io.MouseDelta.y;
      userChanged = true;
    }
    const Pressed again =
        claim(ImGui::GetID("reload"), reload,
              ButtonFlags::of({ImGuiButtonFlags_PressedOnClickRelease}));
    if (again.pressed) {
      reloadAsked = true;
    }
    ui::ColorToken back = ui::COLOR_TOKEN_RAISED;
    if (again.held) {
      back = ui::COLOR_TOKEN_STRONG;
    } else if (again.hovered) {
      back = ui::COLOR_TOKEN_HOVER;
    }
    list.AddRectFilled(PanelPaint::corner(reload),
                       PanelPaint::farCorner(reload),
                       PanelPaint::color(i_context, back), 3.0F);
    list.AddRect(PanelPaint::corner(reload), PanelPaint::farCorner(reload),
                 PanelPaint::color(i_context, ui::COLOR_TOKEN_STRONG), 3.0F);
    list.AddText(
        i_look.fonts.text.font, font.size,
        ImVec2(reload.x + 8.0F, reload.y + (reload.height - font.size) / 2.0F),
        PanelPaint::color(i_context, ui::COLOR_TOKEN_TEXT), label.c_str());
    drawModes(modes, i_look, i_context);

    const std::string grip = IconNames::glyphOf("grip-vertical").value_or("");
    list.AddText(
        i_look.fonts.text.font, i_look.fonts.text.size,
        ImVec2(pos.x + 8.0F,
               pos.y + (PANEL_TITLE_HEIGHT - i_look.fonts.text.size) / 2.0F),
        PanelPaint::color(i_context, ui::COLOR_TOKEN_FAINT), grip.c_str());
    list.AddText(
        i_look.fonts.text.font, i_look.fonts.text.size,
        ImVec2(pos.x + 28.0F,
               pos.y + (PANEL_TITLE_HEIGHT - i_look.fonts.text.size) / 2.0F),
        PanelPaint::color(i_context, ui::COLOR_TOKEN_TEXT), "Plugins");
    static_cast<void>(i_enabled);
  }

  // The two buttons of the modes: one box, the button of the mode that shows
  // is SELECTED. A click on the other one asks for its mode.
  void drawModes(const Rect& i_box, const ui::Look& i_look,
                 const PaintContext& i_context) {
    ImDrawList& list = *i_context.list;
    struct ModeButton {
      PanelMode mode;
      const char* icon;
      const char* tip;
    };
    constexpr std::array<ModeButton, 2U> BUTTONS{
        {{PANEL_MODE_GRID, "layout-grid", "Grid"},
         {PANEL_MODE_SINGLE, "square", "Single"}}};
    const PanelMode shown = choiceAsked ? choiceAsked->mode : choice.mode;
    float left = i_box.x;
    for (const ModeButton& button : BUTTONS) {
      const Rect part{left, i_box.y, PANEL_MODE_BUTTON_WIDTH, i_box.height};
      left += PANEL_MODE_BUTTON_WIDTH;
      const Pressed press =
          claim(ImGui::GetID(button.tip), part,
                ButtonFlags::of({ImGuiButtonFlags_PressedOnClickRelease}));
      ui::Tooltip::show(button.tip);
      const bool chosen = button.mode == shown;
      if (press.pressed && !chosen) {
        PanelChoice next = choiceAsked.value_or(choice);
        next.mode = button.mode;
        choiceAsked = std::move(next);
      }
      ui::ColorToken back = ui::COLOR_TOKEN_RAISED;
      if (chosen) {
        back = ui::COLOR_TOKEN_SELECTED;
      } else if (press.hovered) {
        back = ui::COLOR_TOKEN_HOVER;
      }
      const ImDrawFlags corners = button.mode == PANEL_MODE_GRID
                                      ? ImDrawFlags_RoundLeft
                                      : ImDrawFlags_RoundRight;
      list.AddRectFilled(PanelPaint::corner(part), PanelPaint::farCorner(part),
                         PanelPaint::color(i_context, back), 3.0F, corners);
      const std::string glyph = IconNames::glyphOf(button.icon).value_or("");
      const ui::FontRef& font = i_look.fonts.text;
      const ImVec2 glyphSize =
          font.font->CalcTextSizeA(font.size, FLT_MAX, 0.0F, glyph.c_str());
      list.AddText(font.font, font.size,
                   ImVec2(part.x + (part.width - glyphSize.x) / 2.0F,
                          part.y + (part.height - glyphSize.y) / 2.0F),
                   PanelPaint::color(i_context, chosen ? ui::COLOR_TOKEN_TEXT
                                                       : ui::COLOR_TOKEN_DIM),
                   glyph.c_str());
    }
    const uint32_t edge = PanelPaint::color(i_context, ui::COLOR_TOKEN_STRONG);
    list.AddRect(PanelPaint::corner(i_box), PanelPaint::farCorner(i_box), edge,
                 3.0F);
    list.AddLine(
        ImVec2(i_box.x + PANEL_MODE_BUTTON_WIDTH, i_box.y),
        ImVec2(i_box.x + PANEL_MODE_BUTTON_WIDTH, i_box.y + i_box.height),
        edge);
  }

  // Single: the drop-down of the plugins, under the title bar. A choice asks
  // for its plugin.
  void drawPick(const ui::Look& i_look) {
    const std::vector<LuaPlugin*> plugins = panelPlugins();
    const LuaPlugin* const shown = shownPlugin();
    std::vector<ui::DropdownOption> options;
    std::optional<size_t> chosen;
    for (size_t index = 0U; index < plugins.size(); ++index) {
      const LuaPlugin& plugin = *plugins[index];
      options.push_back({.label = plugin.manifest().title,
                         .note = plugin.error() ? "failed" : "",
                         .chip = plugin.manifest().name,
                         .chipStrong = false,
                         .disabled = false});
      if (&plugin == shown) {
        chosen = index;
      }
    }
    const std::string icon = IconNames::glyphOf("puzzle").value_or("");
    const float width = size.x - 2.0F * PANEL_BODY_PADDING;
    ImGui::SetCursorScreenPos(
        ImVec2(pos.x + PANEL_BODY_PADDING,
               pos.y + PANEL_TITLE_HEIGHT + PANEL_BODY_PADDING));
    const std::optional<size_t> picked = ui::Dropdown::draw(
        {.id = "plugin",
         .icon = icon,
         .label = shown != nullptr ? std::string_view(shown->manifest().title)
                                   : std::string_view(),
         .options = options,
         .chosen = chosen,
         .empty = "No plugins",
         .width = width,
         .listWidth = width,
         .monospace = false,
         .wrong = shown != nullptr && shown->error().has_value(),
         .disabled = false},
        i_look);
    if (picked && *picked < plugins.size() && plugins[*picked] != shown) {
      PanelChoice next = choiceAsked.value_or(choice);
      next.chosen = plugins[*picked]->manifest().name;
      choiceAsked = std::move(next);
    }
  }

  // Grid: the drop-down of the plugins that it shows, under the title bar,
  // with a check box on each. A click switches the box of its plugin, and the
  // list stays open.
  void drawShown(const ui::Look& i_look) {
    const std::vector<LuaPlugin*> plugins = panelPlugins();
    const PanelChoice& now = choiceAsked ? *choiceAsked : choice;
    const auto hidden = [&now](const std::string& i_id) {
      return std::ranges::binary_search(now.hidden, i_id);
    };
    std::vector<ui::DropdownOption> options;
    size_t shown = 0U;
    for (const LuaPlugin* const plugin : plugins) {
      const bool on = !hidden(plugin->manifest().name);
      shown += on ? 1U : 0U;
      options.push_back({.label = plugin->manifest().title,
                         .note = plugin->error() ? "failed" : "",
                         .chip = plugin->manifest().name,
                         .chipStrong = false,
                         .disabled = false,
                         .groupStart = false,
                         .italic = false,
                         .checked = on});
    }
    std::string label;
    if (!plugins.empty()) {
      label = shown == plugins.size()
                  ? std::format("all {}", plugins.size())
                  : std::format("{} of {}", shown, plugins.size());
    }
    const std::string icon = IconNames::glyphOf("eye").value_or("");
    const float width = size.x - 2.0F * PANEL_BODY_PADDING;
    ImGui::SetCursorScreenPos(
        ImVec2(pos.x + PANEL_BODY_PADDING,
               pos.y + PANEL_TITLE_HEIGHT + PANEL_BODY_PADDING));
    const std::optional<size_t> clicked = ui::Dropdown::draw(
        {.id = "shown",
         .icon = icon,
         .prefix = plugins.empty() ? std::string_view() : "Shown:",
         .label = plugins.empty() ? std::string_view("No plugins") : label,
         .options = options,
         .chosen = std::nullopt,
         .empty = "No plugins",
         .width = width,
         .listWidth = width,
         .monospace = false,
         .wrong = false,
         .disabled = false,
         .staysOpen = true},
        i_look);
    if (clicked && *clicked < plugins.size()) {
      PanelChoice next = now;
      const std::string& id = plugins[*clicked]->manifest().name;
      const auto at = std::ranges::lower_bound(next.hidden, id);
      if (at != next.hidden.end() && *at == id) {
        next.hidden.erase(at);
      } else {
        next.hidden.insert(at, id);
      }
      choiceAsked = std::move(next);
    }
  }

  // One side or corner that resizes the window. i_left, i_right, i_bottom: the
  // sides that it moves. It keeps the window inside the area and at least as
  // big as the minimum, and the opposite sides stay where they are.
  void resizeBy(const char* i_id, const Rect& i_zone, const bool i_left,
                const bool i_right, const bool i_bottom,
                const ImGuiMouseCursor i_cursor) {
    const ImGuiIO& io = ImGui::GetIO();
    const Pressed grab =
        claim(ImGui::GetID(i_id), i_zone,
              ButtonFlags::of({ImGuiButtonFlags_PressedOnClick}));
    if (grab.hovered || grab.held) {
      ImGui::SetMouseCursor(i_cursor);
    }
    if (grab.pressed) {
      grabOffset.x = io.MousePos.x - (i_left ? pos.x : pos.x + size.x);
      grabOffset.y = io.MousePos.y - (pos.y + size.y);
    }
    if (!grab.held) {
      return;
    }
    const float minWidth = std::min(PANEL_MIN_WIDTH, area.width);
    const float minHeight = std::min(PANEL_MIN_HEIGHT, area.height);
    const float mouseX = io.MousePos.x - grabOffset.x;
    if (i_left) {
      const float right = pos.x + size.x;
      const float left = std::clamp(mouseX, area.x, right - minWidth);
      pos.x = left;
      size.x = right - left;
    } else if (i_right) {
      const float right =
          std::clamp(mouseX, pos.x + minWidth, area.x + area.width);
      size.x = right - pos.x;
    }
    if (i_bottom) {
      const float bottom = std::clamp(io.MousePos.y - grabOffset.y,
                                      pos.y + minHeight, area.y + area.height);
      size.y = bottom - pos.y;
    }
    userChanged = true;
  }

  // The sides and the bottom corners resize the window. Not the top: the title
  // bar moves it.
  void drawGrip(const PaintContext& i_context) {
    const float sideTop = pos.y + PANEL_TITLE_HEIGHT;
    const float sideHeight = size.y - PANEL_TITLE_HEIGHT - GRIP_SIZE;
    const float bottom = pos.y + size.y;
    resizeBy("resize-left", {pos.x, sideTop, EDGE_SIZE, sideHeight}, true,
             false, false, ImGuiMouseCursor_ResizeEW);
    resizeBy("resize-right",
             {pos.x + size.x - EDGE_SIZE, sideTop, EDGE_SIZE, sideHeight},
             false, true, false, ImGuiMouseCursor_ResizeEW);
    resizeBy("resize-bottom",
             {pos.x + GRIP_SIZE, bottom - EDGE_SIZE, size.x - 2.0F * GRIP_SIZE,
              EDGE_SIZE},
             false, false, true, ImGuiMouseCursor_ResizeNS);
    resizeBy("resize-bottom-left",
             {pos.x, bottom - GRIP_SIZE, GRIP_SIZE, GRIP_SIZE}, true, false,
             true, ImGuiMouseCursor_ResizeNESW);
    resizeBy(
        "resize-bottom-right",
        {pos.x + size.x - GRIP_SIZE, bottom - GRIP_SIZE, GRIP_SIZE, GRIP_SIZE},
        false, true, true, ImGuiMouseCursor_ResizeNWSE);
    ImDrawList& list = *i_context.list;
    const uint32_t color = PanelPaint::color(i_context, ui::COLOR_TOKEN_FAINT);
    const ImVec2 end(pos.x + size.x - 4.0F, pos.y + size.y - 4.0F);
    list.AddLine(ImVec2(end.x, end.y - 8.0F), end, color, 2.0F);
    list.AddLine(ImVec2(end.x - 8.0F, end.y), end, color, 2.0F);
  }

  void drawContent(const Rect& i_bounds, const bool i_enabled,
                   const ui::Look& i_look) {
    static_cast<void>(i_bounds);
    ImDrawList& list = *ImGui::GetWindowDrawList();
    const PaintContext chrome{&list, i_look, 1.0F};
    const PaintContext content{&list, i_look,
                               i_enabled ? 1.0F : DISABLED_ALPHA};

    // Under everything: the mouse is the window's, in the gaps too. Later
    // items may lie over it.
    claim(ImGui::GetID("background"), {pos.x, pos.y, size.x, size.y},
          ButtonFlags::of({ImGuiButtonFlags_PressedOnClick,
                           ImGuiButtonFlags_AllowOverlap}));
    drawTitle(i_enabled, i_look, chrome);
    drawGrip(chrome);

    const float strip = stripHeight();
    if (choice.mode == PANEL_MODE_SINGLE) {
      drawPick(i_look);
    } else {
      drawShown(i_look);
    }
    const Rect body{pos.x + 1.0F, pos.y + PANEL_TITLE_HEIGHT + strip,
                    size.x - 2.0F,
                    std::max(0.0F, size.y - PANEL_TITLE_HEIGHT - strip - 1.0F)};
    const float hint =
        i_enabled ? 0.0F : PANEL_HINT_HEIGHT + PANEL_BODY_PADDING;
    const float contentHeight = 2.0F * PANEL_BODY_PADDING + hint + cardsHeight;
    const float most = std::max(0.0F, contentHeight - body.height);
    const ImGuiIO& io = ImGui::GetIO();
    scroll = std::clamp(scroll, 0.0F, most);

    ImGui::PushClipRect(PanelPaint::corner(body), PanelPaint::farCorner(body),
                        true);
    bool wheelUsed = false;
    float top = body.y + PANEL_BODY_PADDING - scroll;
    if (!i_enabled) {
      const std::string info = IconNames::glyphOf("info").value_or("");
      list.AddText(i_look.fonts.text.font, i_look.fonts.text.size,
                   ImVec2(pos.x + PANEL_BODY_PADDING + 2.0F, top),
                   PanelPaint::color(chrome, ui::COLOR_TOKEN_DIM),
                   (info + "  Start a mirror to use the controls.").c_str());
      top += hint;
    }
    drawnCards.clear();
    for (CardView& card : cards) {
      const Rect frame{pos.x + PANEL_BODY_PADDING + card.at.x, top + card.at.y,
                       card.width, card.height};
      drawnCards.emplace_back(card.plugin->manifest().name, frame);
      if (frame.y < body.y + body.height && frame.y + frame.height > body.y) {
        drawCard(card, frame, i_enabled, i_look, content, wheelUsed);
      }
    }
    if (allHidden()) {
      ImGui::SetCursorScreenPos(ImVec2(body.x, top));
      ui::EmptyState::draw({.id = "none-shown",
                            .message = "No plugin is shown.",
                            .action = {},
                            .note = "Check plugins in the list above."},
                           i_look);
    }
    ImGui::PopClipRect();

    // The wheel scrolls the cards, if no knob took it.
    const bool over = ImGui::IsMouseHoveringRect(PanelPaint::corner(body),
                                                 PanelPaint::farCorner(body));
    if (over && !wheelUsed && io.MouseWheel != 0.0F && most > 0.0F &&
        ImGui::IsWindowHovered()) {
      scroll = std::clamp(scroll - io.MouseWheel * SCROLL_STEP, 0.0F, most);
    }
    if (most > 0.0F) {
      const float track = body.height - 2.0F * 2.0F;
      const float thumb = std::max(16.0F, track * body.height / contentHeight);
      const float offset = (track - thumb) * scroll / most;
      list.AddRectFilled(
          ImVec2(body.x + body.width - SCROLLBAR_WIDTH - 2.0F,
                 body.y + 2.0F + offset),
          ImVec2(body.x + body.width - 2.0F, body.y + 2.0F + offset + thumb),
          PanelPaint::color(chrome, ui::COLOR_TOKEN_STRONG), 2.0F);
    }
  }

  void drawCard(CardView& o_card, const Rect& i_frame, const bool i_enabled,
                const ui::Look& i_look, const PaintContext& i_context,
                bool& o_wheelUsed) {
    ImDrawList& list = *i_context.list;
    LuaPlugin& plugin = *o_card.plugin;
    const bool failed = o_card.plugin->error().has_value();
    const PaintContext plain{i_context.list, i_look, 1.0F};
    PanelPaint::cardFrame(plain, i_frame,
                          failed
                              ? PanelPaint::paint(plain, PAINT_COLOR_RED)
                              : PanelPaint::color(plain, ui::COLOR_TOKEN_LINE));
    const float left = i_frame.x + 1.0F + PANEL_CARD_PADDING;
    const float top = i_frame.y + 1.0F + PANEL_CARD_PADDING;
    const float inner = i_frame.width - 2.0F * (1.0F + PANEL_CARD_PADDING);

    // The title of the plugin, and its name at the right.
    const ui::FontRef& text = i_look.fonts.text;
    const ui::FontRef& small = i_look.fonts.header;
    list.PushClipRect(ImVec2(left, top),
                      ImVec2(left + inner, top + PANEL_CARD_TITLE_HEIGHT),
                      true);
    list.AddText(text.font, text.size, ImVec2(left + 2.0F, top + 2.0F),
                 PanelPaint::color(plain, ui::COLOR_TOKEN_TEXT),
                 plugin.manifest().title.c_str());
    const std::string& id = plugin.manifest().name;
    const float idWidth =
        small.font->CalcTextSizeA(small.size, FLT_MAX, 0.0F, id.c_str()).x;
    list.AddText(small.font, small.size,
                 ImVec2(left + inner - idWidth - 2.0F, top + 3.0F),
                 PanelPaint::color(plain, ui::COLOR_TOKEN_FAINT), id.c_str());
    list.PopClipRect();

    const float contentTop = top + PANEL_CARD_TITLE_HEIGHT + PANEL_CARD_PADDING;
    if (failed) {
      const std::string icon = IconNames::glyphOf("circle-alert").value_or("");
      const uint32_t red = PanelPaint::paint(plain, PAINT_COLOR_RED);
      list.AddText(text.font, text.size, ImVec2(left + 2.0F, contentTop), red,
                   icon.c_str());
      list.AddText(text.font, text.size,
                   ImVec2(left + ERROR_ICON_WIDTH, contentTop), red,
                   o_card.headline.c_str(), nullptr, inner - ERROR_ICON_WIDTH);
      float lineTop = contentTop + o_card.headlineHeight + PANEL_CARD_PADDING;
      for (const std::string& line : o_card.trace) {
        list.AddText(i_look.fonts.log.font, i_look.fonts.log.size - 1.0F,
                     ImVec2(left + ERROR_ICON_WIDTH, lineTop),
                     PanelPaint::color(plain, ui::COLOR_TOKEN_DIM),
                     line.c_str());
        lineTop += TRACE_LINE_HEIGHT;
      }
      return;
    }
    if (!o_card.note.empty()) {
      list.AddText(text.font, text.size, ImVec2(left + 2.0F, contentTop),
                   PanelPaint::color(plain, ui::COLOR_TOKEN_DIM),
                   o_card.note.c_str());
      return;
    }
    const Point origin{left, contentTop};
    // A part that is wider than the card is cut at the card's border.
    const Rect within{i_frame.x + 1.0F, i_frame.y + 1.0F, i_frame.width - 2.0F,
                      i_frame.height - 2.0F};
    ImGui::PushClipRect(PanelPaint::corner(within),
                        PanelPaint::farCorner(within), true);
    for (const Placed& item : o_card.arranged.items) {
      if (plugin.error()) {
        break;  // it failed in this frame: the next frame has its card
      }
      drawItem(plugin, *item.component, shifted(item.rect, origin), i_enabled,
               i_look, i_context, o_wheelUsed);
    }
    ImGui::PopClipRect();
  }

  void drawItem(LuaPlugin& o_plugin, const Component& i_component,
                const Rect& i_rect, const bool i_enabled,
                const ui::Look& i_look, const PaintContext& i_context,
                bool& o_wheelUsed) {
    ImGui::PushID(&i_component);
    const ImGuiIO& io = ImGui::GetIO();
    if (const auto* const grid = std::get_if<GridLayout>(&i_component.node)) {
      PanelPaint::gridBackground(i_context, *grid, i_rect);
    } else if (const auto* const button =
                   std::get_if<IconButton>(&i_component.node)) {
      const Pressed state =
          claim(ImGui::GetID("part"), i_rect,
                ButtonFlags::of({ImGuiButtonFlags_PressedOnClick}));
      const bool mine = held && held->component == &i_component;
      if (state.pressed && i_enabled && !held) {
        if (taskRuns(o_plugin, i_component)) {
          toggleOff(o_plugin, i_component);
        } else {
          pressIconButton(o_plugin, i_component, *button);
        }
      }
      // Lit while held, and while the task of its press runs.
      PanelPaint::iconButton(
          i_context, *button, i_rect,
          {i_enabled && state.hovered && !held,
           (held && held->component == &i_component) || (mine && state.held) ||
               taskRuns(o_plugin, i_component)});
    } else if (const auto* const knob =
                   std::get_if<RotaryControl>(&i_component.node)) {
      drawKnob(o_plugin, i_component, *knob, i_rect, i_enabled, i_context,
               o_wheelUsed);
    } else if (const auto* const custom =
                   std::get_if<Custom>(&i_component.node)) {
      drawCustom(o_plugin, *custom, i_rect, i_enabled, i_look, i_context,
                 o_wheelUsed);
    } else if (const auto* const slider =
                   std::get_if<Slider>(&i_component.node)) {
      drawSlider(o_plugin, *slider, i_rect, i_enabled, i_context);
    }
    ImGui::PopID();
    static_cast<void>(io);
  }

  // The buttons step the value, and repeat while they are held. A drag on the
  // track sets it from the mouse. Each change calls onChanged. Nothing changes
  // while the panel is disabled.
  void drawSlider(LuaPlugin& o_plugin, const Slider& i_slider,
                  const Rect& i_rect, const bool i_enabled,
                  const PaintContext& i_context) {
    const ImGuiIO& io = ImGui::GetIO();
    const SliderParts parts = SliderGeometry::partsOf(i_rect);
    const ImGuiButtonFlags onClick =
        ButtonFlags::of({ImGuiButtonFlags_PressedOnClick});
    // A button that is held gives `pressed` again and again.
    ImGui::PushItemFlag(ImGuiItemFlags_ButtonRepeat, true);
    const Pressed less = claim(ImGui::GetID("less"), parts.less, onClick);
    const Pressed more = claim(ImGui::GetID("more"), parts.more, onClick);
    ImGui::PopItemFlag();
    const Pressed track = claim(ImGui::GetID("track"), parts.track, onClick);
    double next = i_slider.value;
    if (i_enabled && less.pressed) {
      next = SliderGeometry::stepped(i_slider, i_slider.value, -1);
    } else if (i_enabled && more.pressed) {
      next = SliderGeometry::stepped(i_slider, i_slider.value, 1);
    } else if (i_enabled && track.held) {
      next = SliderGeometry::valueAt(
          i_slider, SliderGeometry::fractionAtX(parts, io.MousePos.x));
    }
    if (next != i_slider.value) {
      i_slider.value = next;
      if (i_slider.onChanged) {
        CallArgs args;
        args.kind = CALL_KIND_VALUE;
        args.value = next;
        args.whole = i_slider.whole;
        o_plugin.call(*i_slider.onChanged, args, slot);
      }
    }
    const auto state = [i_enabled](const Pressed& i_part) {
      return PartState{i_enabled && i_part.hovered, i_enabled && i_part.held};
    };
    PanelPaint::slider(i_context, i_slider, i_rect,
                       {state(less), state(more), state(track)});
  }

  void drawKnob(LuaPlugin& o_plugin, const Component& i_component,
                const RotaryControl& i_knob, const Rect& i_rect,
                const bool i_enabled, const PaintContext& i_context,
                bool& o_wheelUsed) {
    const ImGuiIO& io = ImGui::GetIO();
    const Pressed state =
        claim(ImGui::GetID("part"), i_rect,
              ButtonFlags::of({ImGuiButtonFlags_PressedOnClick}));
    const float radius = i_knob.size / 2.0F;
    std::optional<RotaryPart> under;
    if (state.hovered && i_enabled) {
      under = RotaryGeometry::partAt(
          i_knob.nudges, radius,
          {io.MousePos.x - (i_rect.x + i_rect.width / 2.0F),
           io.MousePos.y - (i_rect.y + i_rect.height / 2.0F)});
    }
    if (state.pressed && i_enabled && !held && under) {
      pressRotary(o_plugin, i_component, i_knob, *under);
    }
    // The wheel turns the ring, a step for each notch, down is clockwise.
    if (under) {
      o_wheelUsed = true;
      wheelCarry += io.MouseWheel;
      while (wheelCarry <= -1.0F || wheelCarry >= 1.0F) {
        const int32_t direction = wheelCarry < 0.0F ? 1 : -1;
        wheelCarry += wheelCarry < 0.0F ? 1.0F : -1.0F;
        step(o_plugin, i_knob, direction);
      }
    } else if (!state.hovered) {
      wheelCarry = 0.0F;
    }
    std::optional<RotaryPart> heldPart;
    if (held && held->component == &i_component) {
      heldPart = held->part;
    }
    PanelPaint::rotary(i_context, i_knob, i_rect, under, heldPart);
  }

  void drawCustom(LuaPlugin& o_plugin, const Custom& i_custom,
                  const Rect& i_rect, const bool i_enabled,
                  const ui::Look& i_look, const PaintContext& i_context,
                  bool& o_wheelUsed) {
    const bool over = ImGui::IsWindowHovered() &&
                      ImGui::IsMouseHoveringRect(PanelPaint::corner(i_rect),
                                                 PanelPaint::farCorner(i_rect));
    PanelCanvas canvas(*i_context.list, i_look, i_context.alpha, i_rect,
                       i_enabled, over, hitHeld);
    ImGui::PushClipRect(PanelPaint::corner(i_rect),
                        PanelPaint::farCorner(i_rect), true);
    o_plugin.drawCustom(i_custom, canvas, slot);
    ImGui::PopClipRect();
    if (canvas.pressed()) {
      const auto same =
          std::ranges::find_if(customs, [&](const CustomPress& i_press) {
            return i_press.custom == &i_custom;
          });
      if (same == customs.end()) {
        customs.push_back({&o_plugin, &i_custom});
      }
    }
    o_wheelUsed = o_wheelUsed || canvas.wheelUsed();
  }
};

ExtensionPanel::ExtensionPanel(PluginHost& o_host, const MirrorSlot i_slot,
                               PanelChoice i_choice, ChoiceChanged i_onChoice)
    : m_impl(std::make_unique<Impl>(o_host, i_slot, std::move(i_choice),
                                    std::move(i_onChoice))) {}

ExtensionPanel::~ExtensionPanel() = default;

void ExtensionPanel::draw(const Rect& i_bounds, const bool i_enabled,
                          const ui::Look& i_look) {
  m_impl->draw(i_bounds, i_enabled, i_look);
}

void ExtensionPanel::releaseAll() { m_impl->releaseAll(); }

Rect ExtensionPanel::windowRect() const { return m_impl->lastRect; }

std::optional<Rect> ExtensionPanel::cardRect(
    const std::string_view i_id) const {
  for (const auto& [id, rect] : m_impl->drawnCards) {
    if (id == i_id) {
      return rect;
    }
  }
  return std::nullopt;
}

const PanelChoice& ExtensionPanel::choice() const { return m_impl->choice; }

}  // namespace iv::plugin
