// The table is drawn by Dear ImGui without a window or a renderer, and given
// mouse and key events as a backend would.

#include <imgui.h>

#include <array>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <optional>
#include <set>

#include "iv/ui/TableScroll.h"
#include "iv/ui/VirtualTable.h"

namespace iv::ui {
namespace {

constexpr float WIDTH = 800.0F;
constexpr float HEIGHT = 600.0F;
constexpr uint64_t HUGE_COUNT = 75'000'000U;
constexpr std::array<TableColumn, 2> COLUMNS = {
    TableColumn{"Line", 80.0F, TEXT_ALIGN_RIGHT, true, false},
    TableColumn{"Message"}};

// Rows that arrive up to a limit, and a note of what was asked for.
class Rows final : public TableSource {
 public:
  uint64_t rowCount() const override { return m_count; }

  std::optional<RowStyle> style(const uint64_t i_row) const override {
    m_styled.insert(i_row);
    if (i_row >= m_arrived) {
      return std::nullopt;
    }
    return RowStyle{};
  }

  TableCell cell(const CellId& i_cell) const override {
    m_read.insert(i_cell.row);
    return {"text"};
  }

  void setCount(const uint64_t i_count) { m_count = i_count; }
  void setArrived(const uint64_t i_arrived) { m_arrived = i_arrived; }
  void forget() {
    m_styled.clear();
    m_read.clear();
  }
  const std::set<uint64_t>& styled() const { return m_styled; }
  const std::set<uint64_t>& read() const { return m_read; }

 private:
  uint64_t m_count = HUGE_COUNT;
  uint64_t m_arrived = HUGE_COUNT;
  mutable std::set<uint64_t> m_styled;
  mutable std::set<uint64_t> m_read;
};

// A Dear ImGui context holding one table that fills it.
class Screen {
 public:
  Screen() {
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.BackendFlags = ImGuiBackendFlags_RendererHasTextures;
    io.DisplaySize = ImVec2(WIDTH, HEIGHT);
    ImFont* const font = io.Fonts->AddFontDefault();
    const FontRef face{font, 13.0F};
    m_look.fonts = {face, face, face, face};
  }
  Screen(const Screen&) = delete;
  Screen& operator=(const Screen&) = delete;
  ~Screen() { ImGui::DestroyContext(); }

  TableResult frame() {
    ImGui::GetIO().DeltaTime = 1.0F / 60.0F;
    ImGui::NewFrame();
    ImGui::SetNextWindowPos(ImVec2(0.0F, 0.0F));
    ImGui::SetNextWindowSize(ImVec2(WIDTH, HEIGHT));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0F, 0.0F));
    ImGui::Begin("screen", nullptr, ImGuiWindowFlags_NoDecoration);
    const TableResult result = VirtualTable::draw({"table", COLUMNS, m_scroll},
                                                  rows, m_look, m_memory);
    ImGui::End();
    ImGui::PopStyleVar();
    ImGui::EndFrame();
    m_scroll = result.scroll;
    return result;
  }

  // Frames enough for every event given so far to be taken in.
  TableResult settle() {
    TableResult result = frame();
    for (uint32_t i = 0U; i < 4U; ++i) {
      result = frame();
    }
    return result;
  }

  Rows rows;

 private:
  Look m_look;
  ScrollState m_scroll;
  TableMemory m_memory;
};

// The body begins under the header; the scrollbar is at the right.
constexpr float OVER_ROWS_X = 200.0F;
constexpr float OVER_BAR_X = WIDTH - SCROLLBAR_WIDTH / 2.0F;
constexpr double ROWS_IN_VIEW = (HEIGHT - TABLE_HEADER_HEIGHT) / ROW_HEIGHT;

TEST_CASE("Only the rows in view are asked for, of 75 million") {
  Screen screen;
  screen.settle();
  screen.rows.forget();
  const TableResult result = screen.frame();

  REQUIRE(result.visible.first == 0U);
  REQUIRE(result.visible.count == 29U);  // 28.8 fit
  REQUIRE(screen.rows.styled().size() == result.visible.count);
  REQUIRE(screen.rows.read().size() == result.visible.count);
  REQUIRE(*screen.rows.styled().rbegin() == 28U);
}

TEST_CASE("The cells of a row that has not arrived are not asked for") {
  Screen screen;
  screen.rows.setArrived(10U);
  screen.settle();
  REQUIRE(screen.rows.styled().size() > 10U);
  REQUIRE(*screen.rows.read().rbegin() == 9U);
}

TEST_CASE("The wheel scrolls the rows under the mouse") {
  Screen screen;
  screen.settle();
  ImGui::GetIO().AddMousePosEvent(OVER_ROWS_X, 300.0F);
  screen.settle();
  ImGui::GetIO().AddMouseWheelEvent(0.0F, -1.0F);
  REQUIRE(screen.settle().scroll.position.row == 3U);
}

TEST_CASE("The keys scroll a table that has been clicked") {
  Screen screen;
  screen.settle();
  ImGui::GetIO().AddMousePosEvent(OVER_ROWS_X, 300.0F);
  ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Left, true);
  ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Left, false);
  screen.settle();

  ImGui::GetIO().AddKeyEvent(ImGuiKey_End, true);
  ImGui::GetIO().AddKeyEvent(ImGuiKey_End, false);
  const TableResult end = screen.settle();
  REQUIRE(end.visible.first + end.visible.count == HUGE_COUNT);
  REQUIRE(end.scroll.following);

  ImGui::GetIO().AddKeyEvent(ImGuiKey_Home, true);
  ImGui::GetIO().AddKeyEvent(ImGuiKey_Home, false);
  const TableResult home = screen.settle();
  REQUIRE(home.scroll.position.row == 0U);
  REQUIRE(!home.scroll.following);
}

TEST_CASE("Dragging the thumb to the bottom reaches the last row") {
  Screen screen;
  screen.settle();
  ImGui::GetIO().AddMousePosEvent(OVER_BAR_X, TABLE_HEADER_HEIGHT + 5.0F);
  screen.settle();
  ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Left, true);
  screen.settle();
  ImGui::GetIO().AddMousePosEvent(OVER_BAR_X, HEIGHT + 200.0F);
  const TableResult bottom = screen.settle();

  REQUIRE(bottom.visible.first + bottom.visible.count == HUGE_COUNT);
  REQUIRE(bottom.scroll.following);

  // Rows that come while following stay in view.
  screen.rows.setCount(HUGE_COUNT + 1000U);
  const TableResult more = screen.settle();
  REQUIRE(more.visible.first + more.visible.count == HUGE_COUNT + 1000U);
}

TEST_CASE("The scrollbar keeps its range while dragged") {
  Screen screen;
  screen.rows.setCount(1000U);
  screen.settle();
  const double middle = TABLE_HEADER_HEIGHT + (HEIGHT - 24.0) / 2.0;
  ImGui::GetIO().AddMousePosEvent(OVER_BAR_X, static_cast<float>(middle));
  screen.settle();
  ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Left, true);
  const uint64_t before = screen.settle().scroll.position.row;
  // Pressing the track brought the thumb's middle there: halfway down.
  REQUIRE(static_cast<double>(before) ==
          Catch::Approx((1000.0 - ROWS_IN_VIEW) / 2.0).margin(2.0));

  screen.rows.setCount(100'000U);
  REQUIRE(screen.settle().scroll.position.row == before);
}

}  // namespace
}  // namespace iv::ui
