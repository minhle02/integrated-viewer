// The time to draw a table of long messages, with one line for each message and
// with more. Dear ImGui draws without a window, so the time is that of the
// processor alone.

#include <imgui.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <format>
#include <string>
#include <vector>

#include "iv/ui/VirtualTable.h"

namespace {

constexpr float WIDTH = 1440.0F;
constexpr float HEIGHT = 1200.0F;
constexpr uint32_t FRAMES = 3000U;

// Rows with messages of i_bytes each.
class Messages final : public iv::ui::TableSource {
 public:
  explicit Messages(const size_t i_bytes) {
    while (m_text.size() < i_bytes) {
      m_text += R"("frontLeft":"closed", fan=3 took 812ms, )";
    }
    m_text.resize(i_bytes);
  }

  uint64_t rowCount() const override { return 10'000'000U; }
  std::optional<iv::ui::RowStyle> style(const uint64_t) const override {
    return iv::ui::RowStyle{};
  }
  iv::ui::TableCell cell(const iv::ui::CellId& i_cell) const override {
    return {i_cell.column == 1U ? std::string_view(m_text) : "12345", {}};
  }

 private:
  std::string m_text;
};

// What a table shows: messages of so many bytes, on so many lines at most.
struct Case {
  size_t bytes = 0U;
  uint32_t maxLines = 1U;
};

// The median time of a frame, in microseconds.
double frameTime(const Case& i_case) {
  ImGui::CreateContext();
  ImGuiIO& io = ImGui::GetIO();
  io.IniFilename = nullptr;
  io.BackendFlags = ImGuiBackendFlags_RendererHasTextures;
  io.DisplaySize = ImVec2(WIDTH, HEIGHT);
  io.DeltaTime = 1.0F / 60.0F;
  const iv::ui::FontRef font{io.Fonts->AddFontDefault(), 13.0F};
  iv::ui::Look look;
  look.fonts = {font, font, font, font};
  std::array<iv::ui::TableColumn, 2> columns = {
      iv::ui::TableColumn{"Line", 420.0F}, iv::ui::TableColumn{"Message"}};
  columns[1].wraps = true;

  const Messages messages(i_case.bytes);
  iv::ui::TableMemory memory;
  iv::ui::ScrollState scroll{{5'000'000U, 0.0}, false};
  std::vector<double> times;
  for (uint32_t frame = 0U; frame < FRAMES; ++frame) {
    scroll.position.row += 7U;
    const auto start = std::chrono::steady_clock::now();
    ImGui::NewFrame();
    ImGui::SetNextWindowPos(ImVec2(0.0F, 0.0F));
    ImGui::SetNextWindowSize(io.DisplaySize);
    ImGui::Begin("table", nullptr, ImGuiWindowFlags_NoDecoration);
    iv::ui::TableSpec spec;
    spec.columns = columns;
    spec.scroll = scroll;
    spec.maxLines = i_case.maxLines;
    scroll = iv::ui::VirtualTable::draw(spec, messages, look, memory).scroll;
    ImGui::End();
    ImGui::Render();
    times.push_back(std::chrono::duration<double, std::micro>(
                        std::chrono::steady_clock::now() - start)
                        .count());
  }
  ImGui::DestroyContext();
  std::ranges::nth_element(times, times.begin() + FRAMES / 2U);
  return times[FRAMES / 2U];
}

void run() {
  constexpr std::array<size_t, 4> BYTES = {60U, 300U, 2000U, 100'000U};
  constexpr std::array<uint32_t, 3> LINES = {1U, 4U, 10U};
  for (const size_t bytes : BYTES) {
    for (const uint32_t lines : LINES) {
      const std::string text =
          std::format("messages of {} bytes, max lines {}: {:.0f} us a frame\n",
                      bytes, lines, frameTime({bytes, lines}));
      std::fputs(text.c_str(), stdout);
    }
  }
}

}  // namespace

int main() {
  try {
    run();
  } catch (const std::exception& error) {
    std::fputs(error.what(), stderr);
    return 1;
  }
  return 0;
}
