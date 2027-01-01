// The components are drawn by Dear ImGui without a window or a renderer, at the
// top left, and given mouse and key events as a backend would.

#include <imgui.h>
#include <imgui_internal.h>  // the scroll of a text field

#include <array>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <functional>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "iv/ui/Button.h"
#include "iv/ui/ButtonStrip.h"
#include "iv/ui/Checkbox.h"
#include "iv/ui/ColorPicker.h"
#include "iv/ui/ColorPreview.h"
#include "iv/ui/ContextMenu.h"
#include "iv/ui/Dialog.h"
#include "iv/ui/Dropdown.h"
#include "iv/ui/EmptyState.h"
#include "iv/ui/FieldButton.h"
#include "iv/ui/ListRow.h"
#include "iv/ui/SegmentedControl.h"
#include "iv/ui/Splitter.h"
#include "iv/ui/Suggestions.h"
#include "iv/ui/Switch.h"
#include "iv/ui/TabBar.h"
#include "iv/ui/TextField.h"
#include "iv/ui/ThemeDropdown.h"
#include "iv/ui/ToggleButton.h"
#include "iv/ui/TreeRow.h"
#include "iv/ui/UserPalette.h"
#include "support/Required.h"

namespace iv::ui {
namespace {

constexpr float WIDTH = 800.0F;
constexpr float HEIGHT = 600.0F;
// The middle of a control drawn first.
constexpr float MIDDLE = CONTROL_HEIGHT / 2.0F;

class Screen {
 public:
  explicit Screen(std::function<void(const Look&)> i_draw)
      : m_draw(std::move(i_draw)) {
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.BackendFlags = ImGuiBackendFlags_RendererHasTextures;
    io.DisplaySize = ImVec2(WIDTH, HEIGHT);
    io.ConfigMacOSXBehaviors = false;
    const FontRef face{io.Fonts->AddFontDefault(), 13.0F};
    m_look.fonts = {face, face, face, face};
    settle();
  }
  Screen(const Screen&) = delete;
  Screen& operator=(const Screen&) = delete;
  ~Screen() { ImGui::DestroyContext(); }

  // Frames enough for every event given so far to be taken in.
  void settle() {
    for (uint32_t i = 0U; i < 5U; ++i) {
      ImGui::GetIO().DeltaTime = 1.0F / 60.0F;
      ImGui::NewFrame();
      ImGui::SetNextWindowPos(ImVec2(0.0F, 0.0F));
      ImGui::SetNextWindowSize(ImVec2(WIDTH, HEIGHT));
      ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0F, 0.0F));
      ImGui::Begin("screen", nullptr, ImGuiWindowFlags_NoDecoration);
      m_draw(m_look);
      drawn.clear();
      for (const ImDrawVert& vertex : ImGui::GetWindowDrawList()->VtxBuffer) {
        drawn.insert(vertex.col);
      }
      ImGui::End();
      ImGui::PopStyleVar();
      ImGui::EndFrame();
    }
  }

  void moveTo(const float i_x, const float i_y) {
    ImGui::GetIO().AddMousePosEvent(i_x, i_y);
    settle();
  }

  void button(const bool i_down) {
    ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Left, i_down);
    settle();
  }

  void click(const float i_x, const float i_y) {
    moveTo(i_x, i_y);
    button(true);
    button(false);
  }

  void press(const ImGuiKey i_key) {
    ImGui::GetIO().AddKeyEvent(i_key, true);
    ImGui::GetIO().AddKeyEvent(i_key, false);
    settle();
  }

  // The colors drawn in the window in the last frame, not in its popups.
  std::set<uint32_t> drawn;

 private:
  std::function<void(const Look&)> m_draw;
  Look m_look;
};

TEST_CASE("A button reports one click, and none while disabled") {
  uint32_t clicks = 0U;
  bool disabled = false;
  Screen screen([&](const Look& i_look) {
    clicks += Button::draw({.label = "Apply", .disabled = disabled}, i_look)
                  ? 1U
                  : 0U;
  });
  screen.click(10.0F, MIDDLE);
  REQUIRE(clicks == 1U);
  disabled = true;
  screen.click(10.0F, MIDDLE);
  REQUIRE(clicks == 1U);
}

TEST_CASE("A dropdown lists its options, and reports the one chosen") {
  constexpr std::array<DropdownOption, 3> OPTIONS = {
      DropdownOption{.label = "one"}, DropdownOption{.label = "two"},
      DropdownOption{.label = "three", .disabled = true}};
  std::optional<size_t> picked;
  uint32_t picks = 0U;
  Screen screen([&](const Look& i_look) {
    const auto clicked = Dropdown::draw({.options = OPTIONS}, i_look);
    if (clicked) {
      picked = clicked;
      ++picks;
    }
  });
  // The list starts under the button, with room above its first line.
  const auto line = [](const float i_index) {
    return CONTROL_HEIGHT + SPACING_2 + SPACING_4 +
           CONTROL_HEIGHT * (i_index + 0.5F);
  };
  screen.click(20.0F, line(1.0F));
  REQUIRE(picks == 0U);  // closed

  screen.click(20.0F, MIDDLE);
  screen.click(20.0F, line(2.0F));
  REQUIRE(picks == 0U);  // disabled
  screen.click(20.0F, line(1.0F));
  REQUIRE(picks == 1U);
  REQUIRE(picked.value_or(0U) == 1U);

  screen.click(20.0F, line(1.0F));
  REQUIRE(picks == 1U);  // closed again
}

TEST_CASE("A dropdown option with a chip can be chosen, with a note too") {
  constexpr std::array<DropdownOption, 3> OPTIONS = {
      DropdownOption{.label = "one", .chip = "Strong", .chipStrong = true},
      DropdownOption{.label = "two", .note = "note", .chip = "Dimmed"},
      DropdownOption{.label = "three"}};
  std::optional<size_t> picked;
  Screen screen([&](const Look& i_look) {
    if (const auto clicked = Dropdown::draw({.options = OPTIONS}, i_look)) {
      picked = clicked;
    }
  });
  screen.click(20.0F, MIDDLE);
  screen.click(20.0F,
               CONTROL_HEIGHT + SPACING_2 + SPACING_4 + CONTROL_HEIGHT * 1.5F);
  REQUIRE(picked.value_or(0U) == 1U);
}

TEST_CASE("A dropdown with check boxes stays open after a click") {
  std::array<DropdownOption, 2> options = {
      DropdownOption{.label = "one", .checked = true},
      DropdownOption{.label = "two", .checked = false}};
  std::vector<size_t> clicks;
  Screen screen([&](const Look& i_look) {
    const auto clicked =
        Dropdown::draw({.options = options, .staysOpen = true}, i_look);
    if (clicked) {
      clicks.push_back(*clicked);
      options.at(*clicked).checked = !*options.at(*clicked).checked;
    }
  });
  const auto line = [](const float i_index) {
    return CONTROL_HEIGHT + SPACING_2 + SPACING_4 +
           CONTROL_HEIGHT * (i_index + 0.5F);
  };
  screen.click(20.0F, MIDDLE);
  // On the box of the second option, then on the label of the first.
  screen.click(SPACING_8 + 7.0F, line(1.0F));
  screen.click(60.0F, line(0.0F));
  CHECK(clicks == std::vector<size_t>{1U, 0U});
  CHECK(options[0].checked == false);
  CHECK(options[1].checked == true);

  // A click outside the list closes it.
  screen.click(400.0F, 400.0F);
  screen.click(60.0F, line(0.0F));
  CHECK(clicks.size() == 2U);
}

TEST_CASE("A dropdown's group line takes room, and no click") {
  constexpr std::array<DropdownOption, 3> OPTIONS = {
      DropdownOption{.label = "one"},
      DropdownOption{.label = "two", .groupStart = true},
      DropdownOption{.label = "three"}};
  std::optional<size_t> picked;
  Screen screen([&](const Look& i_look) {
    if (const auto clicked = Dropdown::draw({.options = OPTIONS}, i_look)) {
      picked = clicked;
    }
  });
  constexpr float TOP = CONTROL_HEIGHT + SPACING_2 + SPACING_4;
  constexpr float GAP = SPACING_8 + 1.0F;
  screen.click(20.0F, MIDDLE);
  screen.click(20.0F, TOP + CONTROL_HEIGHT + GAP / 2.0F);
  REQUIRE_FALSE(picked.has_value());  // the line
  screen.click(20.0F, TOP + CONTROL_HEIGHT * 2.5F + GAP);
  REQUIRE(picked.value_or(0U) == 2U);
}

TEST_CASE(
    "The theme dropdown lists System and every theme, and reports the "
    "one clicked") {
  std::optional<ThemePick> picked;
  Screen screen([&](const Look& i_look) {
    if (const auto clicked = ThemeDropdown::draw(
            {.shown = THEME_ID_GRAPHITE_DARK, .followsSystem = true}, i_look)) {
      picked = clicked;
    }
  });
  // System is the first row. A line comes before each theme: one for each
  // pair.
  constexpr float TOP = CONTROL_HEIGHT + SPACING_2 + SPACING_4;
  constexpr float GAP = SPACING_8 + 1.0F;
  const auto row = [](const uint32_t i_id) {
    const uint32_t gaps = i_id / 2U + 1U;
    return TOP + CONTROL_HEIGHT * (static_cast<float>(i_id) + 1.5F) +
           GAP * static_cast<float>(gaps);
  };
  screen.click(20.0F, MIDDLE);
  screen.click(20.0F, row(THEME_ID_STONE_LIGHT));
  REQUIRE(picked.has_value());
  CHECK(testsupport::Required::of(picked).theme == THEME_ID_STONE_LIGHT);
  screen.click(20.0F, MIDDLE);
  screen.click(20.0F, row(THEME_ID_SLATE_LIGHT));
  REQUIRE(picked.has_value());
  CHECK(testsupport::Required::of(picked).theme == THEME_ID_SLATE_LIGHT);
  screen.click(20.0F, MIDDLE);
  screen.click(20.0F, row(THEME_ID_GRAPHITE_DARK));
  REQUIRE(picked.has_value());
  CHECK(testsupport::Required::of(picked).theme == THEME_ID_GRAPHITE_DARK);
  // System: no theme, so the app follows the system.
  picked.reset();
  screen.click(20.0F, MIDDLE);
  screen.click(20.0F, TOP + CONTROL_HEIGHT * 0.5F);
  REQUIRE(picked.has_value());
  CHECK_FALSE(testsupport::Required::of(picked).theme.has_value());
}

TEST_CASE("A toggle button and a checkbox report their clicks") {
  uint32_t toggles = 0U;
  uint32_t checks = 0U;
  Screen screen([&](const Look& i_look) {
    toggles += ToggleButton::draw({.label = "W"}, i_look) ? 1U : 0U;
    checks += Checkbox::draw({.label = "all"}, i_look) ? 1U : 0U;
  });
  screen.click(10.0F, MIDDLE);
  REQUIRE(toggles == 1U);
  REQUIRE(checks == 0U);
  screen.click(5.0F, CONTROL_HEIGHT + 8.0F + MIDDLE - 4.0F);
  REQUIRE(checks == 1U);
}

TEST_CASE("A switch reports a click on its track or its label") {
  uint32_t clicks = 0U;
  bool on = false;
  Screen screen([&](const Look& i_look) {
    if (Switch::draw({.label = "on", .on = on}, i_look)) {
      ++clicks;
      on = !on;
    }
  });
  screen.click(Switch::TRACK_WIDTH / 2.0F, MIDDLE);
  CHECK(clicks == 1U);
  CHECK(on);
  screen.click(Switch::TRACK_WIDTH + 12.0F, MIDDLE);
  CHECK(clicks == 2U);
  CHECK_FALSE(on);
  screen.click(200.0F, MIDDLE);
  CHECK(clicks == 2U);
}

TEST_CASE("A segmented control reports a segment other than the chosen one") {
  constexpr std::array<std::string_view, 3> KINDS = {"Positive", "Negative",
                                                     "Color"};
  std::optional<uint32_t> picked;
  float right = 0.0F;
  Screen screen([&](const Look& i_look) {
    const auto clicked =
        SegmentedControl::draw({.labels = KINDS, .chosen = 0U}, i_look);
    right = ImGui::GetItemRectMax().x;
    picked = clicked ? clicked : picked;
  });
  screen.click(10.0F, MIDDLE);
  REQUIRE(!picked.has_value());
  screen.click(right - 5.0F, MIDDLE);
  REQUIRE(picked.value_or(0U) == 2U);
}

TEST_CASE("A button strip reports the button clicked, also one that is on") {
  constexpr std::array<StripButton, 3> BUTTONS = {
      StripButton{.label = "V"}, StripButton{.label = "D", .on = true},
      StripButton{.label = "I"}};
  std::vector<uint32_t> clicks;
  float right = 0.0F;
  Screen screen([&](const Look& i_look) {
    if (const auto clicked = ButtonStrip::draw({.buttons = BUTTONS}, i_look)) {
      clicks.push_back(*clicked);
    }
    right = ImGui::GetItemRectMax().x;
  });
  CHECK(right == ButtonStrip::width(3U));
  for (const float x : {10.0F, 29.0F, 48.0F, 70.0F}) {
    screen.click(x, MIDDLE);
  }
  CHECK(clicks == std::vector<uint32_t>{0U, 1U, 2U});
}

TEST_CASE("A field button opens its panel, and clears its value") {
  std::string value;
  uint32_t cleared = 0U;
  uint32_t opened = 0U;
  bool isOpen = false;
  bool iconOnly = false;
  float right = 0.0F;
  const std::array<DropdownOption, 1> options = {
      DropdownOption{.label = "11-20"}};
  Screen screen([&](const Look& i_look) {
    const FieldButtonSpec spec{
        .icon = "o", .value = value, .hint = "Time", .iconOnly = iconOnly};
    right = FieldButton::width(spec, i_look);
    const FieldButtonResult result = FieldButton::draw(spec, i_look, [&] {
      Dropdown::draw({.label = "day", .options = options}, i_look);
    });
    cleared += result.isCleared ? 1U : 0U;
    opened += result.isOpened ? 1U : 0U;
    isOpen = result.isOpen;
  });
  screen.click(10.0F, MIDDLE);
  CHECK(opened == 1U);
  CHECK(isOpen);
  // Escape closes the list in the panel first, and then the panel.
  constexpr float IN_PANEL = CONTROL_HEIGHT + SPACING_2 + SPACING_12 + MIDDLE;
  screen.click(30.0F, IN_PANEL);
  screen.press(ImGuiKey_Escape);
  CHECK(isOpen);
  screen.press(ImGuiKey_Escape);
  CHECK_FALSE(isOpen);

  // With no value there is nothing to clear.
  screen.click(right - 5.0F, MIDDLE);
  CHECK(cleared == 0U);
  screen.press(ImGuiKey_Escape);
  value = "14:05";
  screen.settle();
  screen.click(right - 5.0F, MIDDLE);
  CHECK(cleared == 1U);
  CHECK_FALSE(isOpen);
  // As an icon it only opens.
  iconOnly = true;
  screen.settle();
  CHECK(right < 30.0F);
  screen.click(right - 5.0F, MIDDLE);
  CHECK(cleared == 1U);
  CHECK(isOpen);
}

// A user color as the draw list has it.
uint32_t packedOf(const Rgb i_color) {
  return IM_COL32((i_color >> 16U) & 0xffU, (i_color >> 8U) & 0xffU,
                  i_color & 0xffU, 255U);
}

// Squares of 18 with gaps of 8, then the button More colors.
constexpr float SWATCH_STEP = 26.0F;
constexpr float MORE_X = 8.0F * 18.0F + 7.0F * 8.0F + 12.0F;
// The menu: under the row, inside a padding of 12, under its header of a
// line and 8, and the gap after an item. The first square of the first row.
constexpr float MENU_FIRST_X = 12.0F + 9.0F;
constexpr float MENU_FIRST_Y =
    CONTROL_HEIGHT + 4.0F + 12.0F + 13.0F + 8.0F + 4.0F + 9.0F;

TEST_CASE("A color picker reports the true color clicked") {
  std::optional<UserColor> picked;
  Screen screen([&](const Look& i_look) {
    const auto clicked = ColorPicker::draw({}, i_look);
    picked = clicked ? clicked : picked;
  });
  screen.click(2.0F * SWATCH_STEP + 9.0F, MIDDLE);
  REQUIRE(picked == UserColor{USER_HUE_YELLOW, USER_SHADE_TRUE});
  screen.click(7.0F * SWATCH_STEP + 9.0F, MIDDLE);
  REQUIRE(picked == UserColor{USER_HUE_MAGENTA, USER_SHADE_TRUE});
}

TEST_CASE("More colors opens a menu of all 40, which a pick closes") {
  std::optional<UserColor> picked;
  Screen screen([&](const Look& i_look) {
    const auto clicked = ColorPicker::draw({}, i_look);
    picked = clicked ? clicked : picked;
  });
  // Without the menu, nothing is there.
  screen.click(MENU_FIRST_X, MENU_FIRST_Y);
  REQUIRE_FALSE(picked);
  screen.click(MORE_X + 20.0F, MIDDLE);
  screen.click(MENU_FIRST_X, MENU_FIRST_Y);
  REQUIRE(picked == UserColor{USER_HUE_RED, USER_SHADE_LIGHTEST});
  // The menu is closed.
  picked.reset();
  screen.click(MENU_FIRST_X, MENU_FIRST_Y);
  REQUIRE_FALSE(picked);
  // Escape closes it with no pick.
  screen.click(MORE_X + 20.0F, MIDDLE);
  screen.press(ImGuiKey_Escape);
  screen.click(MENU_FIRST_X, MENU_FIRST_Y);
  REQUIRE_FALSE(picked);
}

TEST_CASE("More colors shows a square of a chosen color that is not true") {
  std::optional<UserColor> chosen = UserColor{USER_HUE_BLUE, USER_SHADE_TRUE};
  Screen screen([&](const Look& i_look) {
    ColorPicker::draw({.chosen = chosen}, i_look);
  });
  const UserColor other{USER_HUE_BLUE, USER_SHADE_DARKEST};
  REQUIRE_FALSE(screen.drawn.contains(packedOf(UserPalette::rgb(other))));
  chosen = other;
  screen.settle();
  REQUIRE(screen.drawn.contains(packedOf(UserPalette::rgb(other))));
}

TEST_CASE("The Text box shows the look, or a plain line") {
  std::optional<UserLook> look;
  Screen screen(
      [&](const Look& i_look) { ColorPreview::draw({.look = look}, i_look); });
  const UserColor color{USER_HUE_ORANGE, USER_SHADE_LIGHTER};
  REQUIRE_FALSE(screen.drawn.contains(packedOf(UserPalette::rgb(color))));
  look = UserLook{color};
  screen.settle();
  REQUIRE(screen.drawn.contains(packedOf(UserPalette::rgb(color))));
  REQUIRE_FALSE(screen.drawn.contains(packedOf(UserPalette::ink(color))));
  look = UserLook{color, USER_COLOR_STYLE_HIGHLIGHT};
  screen.settle();
  REQUIRE(screen.drawn.contains(packedOf(UserPalette::rgb(color))));
  REQUIRE(screen.drawn.contains(packedOf(UserPalette::ink(color))));
}

TEST_CASE("A text field reports what is typed, and Enter") {
  std::string value = "ab";
  uint32_t entered = 0U;
  Screen screen([&](const Look& i_look) {
    const TextFieldResult result =
        TextField::draw({.value = value, .width = 200.0F}, i_look);
    value = result.changed.value_or(value);
    entered += result.entered ? 1U : 0U;
  });
  screen.click(100.0F, MIDDLE);
  screen.press(ImGuiKey_End);
  ImGui::GetIO().AddInputCharactersUTF8("오류");
  screen.settle();
  REQUIRE(value == "ab오류");
  REQUIRE(entered == 0U);
  screen.press(ImGuiKey_Enter);
  REQUIRE(entered == 1U);
}

TEST_CASE("A text field reports its cursor while it has the keyboard") {
  std::string value = "ab";
  TextFieldResult last;
  Screen screen([&](const Look& i_look) {
    last = TextField::draw({.value = value, .width = 200.0F}, i_look);
    value = last.changed.value_or(value);
  });
  CHECK_FALSE(last.active);
  screen.click(100.0F, MIDDLE);
  CHECK(last.active);
  screen.press(ImGuiKey_Home);
  CHECK(last.cursor == 0U);
  // In bytes: each of these letters is three.
  ImGui::GetIO().AddInputCharactersUTF8("오류");
  screen.settle();
  CHECK(last.cursor == 6U);
  screen.press(ImGuiKey_Escape);
  CHECK_FALSE(last.active);
}

TEST_CASE("A text field takes an edit, with or without the keyboard") {
  std::string value = "one|two";
  std::optional<TextFieldEdit> edit;
  TextFieldResult last;
  uint32_t lefts = 0U;
  Screen screen([&](const Look& i_look) {
    last = TextField::draw(
        {.value = value, .width = 200.0F, .edit = std::exchange(edit, {})},
        i_look);
    value = last.changed.value_or(value);
    lefts += last.left ? 1U : 0U;
  });
  const auto type = [&screen](const char* const i_text) {
    ImGui::GetIO().AddInputCharactersUTF8(i_text);
    screen.settle();
  };
  // Without the keyboard: it gets it, and nothing is selected.
  edit = TextFieldEdit{"1320|two", 4U};
  screen.settle();
  CHECK(value == "1320|two");
  CHECK(last.active);
  CHECK(last.cursor == 4U);
  type("5");
  CHECK(value == "13205|two");
  // With the keyboard: it keeps it.
  edit = TextFieldEdit{"x", 1U};
  screen.settle();
  CHECK(value == "x");
  CHECK(last.cursor == 1U);
  type("y");
  CHECK(value == "xy");
  CHECK(lefts == 0U);
  // The same text only moves the cursor.
  edit = TextFieldEdit{"xy", 0U};
  screen.settle();
  type("w");
  CHECK(value == "wxy");
}

TEST_CASE("A text field that gets wider shows its text from the start") {
  std::string value = "^1320$|^2201$|^6188$";
  float width = 72.0F;
  Screen screen([&](const Look& i_look) {
    const TextFieldResult result =
        TextField::draw({.value = value, .width = width}, i_look);
    value = result.changed.value_or(value);
  });
  const auto scroll = [] {
    return ImGui::GetCurrentContext()->InputTextState.Scroll.x;
  };
  screen.click(20.0F, MIDDLE);
  screen.press(ImGuiKey_End);
  CHECK(scroll() > 0.0F);
  width = 400.0F;
  screen.settle();
  CHECK(scroll() == 0.0F);
  // Narrow again: the cursor stays in sight.
  width = 72.0F;
  screen.settle();
  CHECK(scroll() > 0.0F);
}

TEST_CASE("The suggestions scroll to the row that the keys chose") {
  std::vector<std::string> names;
  names.reserve(50U);
  for (uint32_t index = 0U; index < 50U; ++index) {
    names.push_back("name" + std::to_string(index));
  }
  std::vector<SuggestionRow> rows;
  rows.reserve(names.size());
  for (const std::string& name : names) {
    rows.push_back({.text = name, .detail = "2 PIDs"});
  }
  rows.front().heading = "Tags";
  std::optional<size_t> selected;
  std::optional<size_t> picked;
  bool pressed = false;
  Screen screen([&](const Look& i_look) {
    Button::draw({.label = "field"}, i_look);
    const SuggestionsResult result =
        Suggestions::draw({.rows = rows,
                           .selected = selected,
                           .reveal = selected.has_value(),
                           .note = "50 of 60"},
                          i_look);
    picked = result.picked ? result.picked : picked;
    pressed = pressed || result.pressed;
  });
  const auto line = [](const float i_index) {
    return CONTROL_HEIGHT + SPACING_2 * 2.0F +
           Suggestions::LINE_HEIGHT * (i_index + 0.5F);
  };
  // The heading is no row, but a press on it is on the drop-down.
  screen.click(20.0F, line(0.0F));
  CHECK_FALSE(picked.has_value());
  CHECK(pressed);
  screen.click(20.0F, line(1.0F));
  CHECK(picked == std::optional<size_t>{0U});
  // The note stays under the rows, and is no row.
  picked.reset();
  pressed = false;
  screen.click(20.0F, line(Suggestions::MAX_LINES));
  CHECK_FALSE(picked.has_value());
  CHECK(pressed);
  // The last row comes to the last line.
  selected = 49U;
  screen.settle();
  screen.click(20.0F, line(Suggestions::MAX_LINES - 1.0F));
  CHECK(picked == std::optional<size_t>{49U});
}

TEST_CASE("A list row reports its checkbox, buttons and label apart") {
  ListRowResult seen;
  Screen screen([&](const Look& i_look) {
    const ListRowResult result = ListRow::draw({.label = "tag: Gps",
                                                .checked = true,
                                                .mark = MARK_COLOR_TEAL,
                                                .removable = true,
                                                .movable = true},
                                               i_look);
    seen.clicked = seen.clicked || result.clicked;
    seen.toggled = seen.toggled || result.toggled;
    seen.removed = seen.removed || result.removed;
    seen.movedUp = seen.movedUp || result.movedUp;
    seen.movedDown = seen.movedDown || result.movedDown;
  });
  screen.click(SPACING_8 + 7.0F, MIDDLE);
  REQUIRE(seen.toggled);
  REQUIRE(!seen.clicked);

  // From the right: remove, down, up, each 20 wide.
  const float right = WIDTH - SPACING_4;
  screen.click(right - 10.0F, MIDDLE);
  REQUIRE(seen.removed);
  REQUIRE(!seen.movedDown);
  screen.click(right - 30.0F, MIDDLE);
  REQUIRE(seen.movedDown);
  screen.click(right - 50.0F, MIDDLE);
  REQUIRE(seen.movedUp);
  REQUIRE(!seen.clicked);

  screen.click(200.0F, MIDDLE);
  REQUIRE(seen.clicked);
}

TEST_CASE("A list row's edit button is told apart from its other buttons") {
  ListRowResult seen;
  Screen screen([&](const Look& i_look) {
    const ListRowResult result = ListRow::draw({.label = "tag: Gps",
                                                .sign = "+",
                                                .note = "quick",
                                                .removable = true,
                                                .editable = true},
                                               i_look);
    seen.edited = seen.edited || result.edited;
    seen.removed = seen.removed || result.removed;
    seen.clicked = seen.clicked || result.clicked;
  });
  const float right = WIDTH - SPACING_4;
  screen.click(right - 30.0F, MIDDLE);
  REQUIRE(seen.edited);
  REQUIRE(!seen.removed);
  REQUIRE(!seen.clicked);
}

TEST_CASE("A disabled list row takes no click, and can still be removed") {
  ListRowResult seen;
  Screen screen([&](const Look& i_look) {
    const ListRowResult result = ListRow::draw({.label = "Net: up",
                                                .prefix = "4,007",
                                                .monospace = true,
                                                .disabled = true,
                                                .removable = true},
                                               i_look);
    seen.clicked = seen.clicked || result.clicked;
    seen.removed = seen.removed || result.removed;
  });
  screen.click(200.0F, MIDDLE);
  REQUIRE(!seen.clicked);
  screen.click(WIDTH - SPACING_4 - 10.0F, MIDDLE);
  REQUIRE(seen.removed);
}

TEST_CASE("A context menu opens at the mouse, and one choice closes it") {
  constexpr std::array<MenuItem, 3> ITEMS = {
      MenuItem{.label = "Copy"},
      MenuItem{.label = "Bookmark", .separated = true},
      MenuItem{.label = "Gone", .disabled = true}};
  bool open = false;
  bool visible = false;
  std::optional<size_t> chosen;
  Screen screen([&](const Look& i_look) {
    const ContextMenuResult result = ContextMenu::draw(
        {.open = std::exchange(open, false), .items = ITEMS}, i_look);
    visible = result.visible;
    chosen = result.chosen ? result.chosen : chosen;
  });
  const auto openAt = [&](const float i_x, const float i_y) {
    screen.moveTo(i_x, i_y);
    open = true;
    screen.settle();
  };
  // Items are as high as a control, under a margin of SPACING_4, and a group
  // adds 9 for its line.
  constexpr float FIRST = SPACING_4 + MIDDLE;
  constexpr float SECOND = FIRST + CONTROL_HEIGHT + 9.0F;

  openAt(100.0F, 100.0F);
  REQUIRE(visible);
  screen.click(150.0F, 100.0F + SECOND);
  REQUIRE(chosen == 1U);
  REQUIRE(!visible);

  chosen.reset();
  openAt(100.0F, 100.0F);
  screen.click(150.0F, 100.0F + SECOND + CONTROL_HEIGHT);  // the disabled one
  REQUIRE(!chosen.has_value());
  REQUIRE(visible);
  screen.press(ImGuiKey_Escape);
  REQUIRE(!visible);

  openAt(100.0F, 100.0F);
  screen.click(600.0F, 500.0F);  // outside
  REQUIRE(!visible);
  REQUIRE(!chosen.has_value());
}

TEST_CASE("A sub-menu opens beside its item, and a choice in it closes all") {
  static constexpr std::array<MenuItem, 2> MORE = {MenuItem{.label = "Time"},
                                                   MenuItem{.label = "PID"}};
  constexpr std::array<MenuItem, 3> ITEMS = {
      MenuItem{.label = "Copy"}, MenuItem{.label = "More", .items = MORE},
      MenuItem{.label = "Last"}};
  bool open = false;
  ContextMenuResult seen;
  Screen screen([&](const Look& i_look) {
    const ContextMenuResult result = ContextMenu::draw(
        {.open = std::exchange(open, false), .items = ITEMS}, i_look);
    seen.visible = result.visible;
    if (result.chosen) {
      seen.chosen = result.chosen;
      seen.chosenInside = result.chosenInside;
    }
  });
  screen.moveTo(100.0F, 100.0F);
  open = true;
  screen.settle();
  // The menu is 220 wide, and the sub-menu's first item is level with its own.
  constexpr float MORE_Y = 100.0F + SPACING_4 + CONTROL_HEIGHT + MIDDLE;
  constexpr float SUB_X = 100.0F + 220.0F + 50.0F;

  screen.click(150.0F, MORE_Y);  // the item with the sub-menu
  REQUIRE(seen.visible);
  REQUIRE(!seen.chosen.has_value());

  screen.moveTo(150.0F, MORE_Y + CONTROL_HEIGHT);  // "Last" closes it
  screen.click(SUB_X, MORE_Y + CONTROL_HEIGHT);
  REQUIRE(!seen.chosen.has_value());
  REQUIRE(!seen.visible);  // that click was outside

  open = true;
  screen.moveTo(100.0F, 100.0F);
  screen.settle();
  screen.moveTo(150.0F, MORE_Y);
  screen.click(SUB_X, MORE_Y + CONTROL_HEIGHT);  // "PID"
  REQUIRE(seen.chosen == 1U);
  REQUIRE(seen.chosenInside == 1U);
  REQUIRE(!seen.visible);
}

TEST_CASE("A context menu is as wide as its widest item") {
  constexpr std::array<MenuItem, 1> ITEMS = {MenuItem{
      .label = "Copy first 10,000 lines as filter: Message, and more words"}};
  bool open = false;
  std::optional<size_t> chosen;
  Screen screen([&](const Look& i_look) {
    const ContextMenuResult result = ContextMenu::draw(
        {.open = std::exchange(open, false), .items = ITEMS}, i_look);
    chosen = result.chosen ? result.chosen : chosen;
  });
  screen.moveTo(10.0F, 10.0F);
  open = true;
  screen.settle();
  screen.click(10.0F + 300.0F, 10.0F + SPACING_4 + MIDDLE);
  REQUIRE(chosen == 0U);
}

TEST_CASE("A splitter sizes the pane while dragged, within its limits") {
  float size = 200.0F;
  bool sizesNext = false;
  SplitterMemory memory;
  Screen screen([&](const Look& i_look) {
    size = Splitter::draw({.size = size,
                           .smallest = 100.0F,
                           .largest = 300.0F,
                           .sizesNext = sizesNext},
                          i_look, memory)
               .value_or(size);
  });
  screen.moveTo(2.0F, 100.0F);
  screen.button(true);
  screen.moveTo(52.0F, 100.0F);
  REQUIRE(size == Catch::Approx(250.0F));
  screen.moveTo(500.0F, 100.0F);
  REQUIRE(size == 300.0F);
  // Back to where it began, with no drift from having gone past the limit.
  screen.moveTo(2.0F, 100.0F);
  REQUIRE(size == Catch::Approx(200.0F));
  screen.button(false);

  sizesNext = true;
  screen.moveTo(2.0F, 100.0F);
  screen.button(true);
  screen.moveTo(32.0F, 100.0F);
  REQUIRE(size == Catch::Approx(170.0F));
}

TEST_CASE("A dialog is shown while open, and Escape asks to close it") {
  bool open = true;
  bool visible = false;
  uint32_t dismissals = 0U;
  Screen screen([&](const Look& i_look) {
    const DialogResult result =
        Dialog::begin({.title = "Edit filter", .open = open}, i_look);
    visible = result.visible;
    dismissals += result.dismissed ? 1U : 0U;
    if (result.visible) {
      ImGui::TextUnformatted("content");
      Dialog::end();
    }
  });
  REQUIRE(visible);
  screen.press(ImGuiKey_Escape);
  REQUIRE(dismissals == 1U);
  open = false;
  screen.settle();
  REQUIRE(!visible);
  open = true;
  screen.settle();
  REQUIRE(visible);
}

TEST_CASE("An empty state's button is in the middle") {
  uint32_t clicks = 0U;
  Screen screen([&](const Look& i_look) {
    clicks += EmptyState::draw(
                  {.message = "No files open", .action = "Open file"}, i_look)
                  ? 1U
                  : 0U;
  });
  const float height = CONTROL_HEIGHT * 2.0F + SPACING_8;
  const float button =
      (HEIGHT - height) / 2.0F + CONTROL_HEIGHT + SPACING_8 + MIDDLE;
  screen.click(WIDTH / 2.0F, button);
  REQUIRE(clicks == 1U);
}

TEST_CASE("A tab bar reports a tab other than the chosen one") {
  constexpr std::array<std::string_view, 2> TABS = {"File Explorer",
                                                    "Filter & Bookmark"};
  std::optional<uint32_t> picked;
  Screen screen([&](const Look& i_look) {
    const auto clicked = TabBar::draw({.labels = TABS, .chosen = 0U}, i_look);
    picked = clicked ? clicked : picked;
  });
  screen.click(10.0F, MIDDLE);
  REQUIRE(!picked.has_value());
  screen.click(WIDTH - 10.0F, MIDDLE);
  REQUIRE(!picked.has_value());  // the bar is wider than the tabs
  screen.click(150.0F, MIDDLE);
  REQUIRE(picked.value_or(0U) == 1U);
}

TEST_CASE("A tree row reports its arrow, checkbox and label apart") {
  TreeRowResult seen;
  Screen screen([&](const Look& i_look) {
    const TreeRowResult result =
        TreeRow::draw({.label = "logs", .kind = TREE_ROW_KIND_FOLDER}, i_look);
    seen.clicked = seen.clicked || result.clicked;
    seen.toggled = seen.toggled || result.toggled;
    seen.expandToggled = seen.expandToggled || result.expandToggled;
  });
  screen.click(SPACING_4 + 8.0F, MIDDLE);
  REQUIRE(seen.expandToggled);
  REQUIRE(!seen.toggled);
  screen.click(SPACING_4 + 16.0F + SPACING_4 + 7.0F, MIDDLE);
  REQUIRE(seen.toggled);
  REQUIRE(!seen.clicked);
  screen.click(100.0F, MIDDLE);
  REQUIRE(seen.clicked);
}

}  // namespace
}  // namespace iv::ui
