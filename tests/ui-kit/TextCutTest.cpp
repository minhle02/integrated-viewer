#include <imgui.h>

#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <string_view>

#include "iv/ui/TextCut.h"

namespace iv::ui {
namespace {

// A context with Dear ImGui's own font, which measures also what it lacks.
class Context {
 public:
  Context() {
    ImGui::CreateContext();
    ImGui::GetIO().BackendFlags = ImGuiBackendFlags_RendererHasTextures;
    m_font = {ImGui::GetIO().Fonts->AddFontDefault(), 13.0F};
  }
  Context(const Context&) = delete;
  Context& operator=(const Context&) = delete;
  ~Context() { ImGui::DestroyContext(); }

  const FontRef& font() const { return m_font; }

 private:
  FontRef m_font;
};

// Whether a byte at this place starts a character, or is the end.
bool atCharacter(const std::string_view i_text, const size_t i_at) {
  if (i_at >= i_text.size()) {
    return true;
  }
  const auto byte = static_cast<uint8_t>(i_text[i_at]);
  return byte < 0x80U || byte >= 0xC0U;
}

TEST_CASE("Text that fits is not cut") {
  const Context context;
  const CutText all = TextCut::fit(context.font(), "service started", 1000.0F);
  REQUIRE(!all.cut);
  REQUIRE(all.length == 15U);
  REQUIRE(all.width > 0.0F);
  REQUIRE(TextCut::fit(context.font(), "", 0.0F).length == 0U);
}

TEST_CASE("Text in a space exactly its width is not cut") {
  const Context context;
  const float width = TextCut::fit(context.font(), "all", 1000.0F).width;
  const CutText exact = TextCut::fit(context.font(), "all", width);
  REQUIRE(!exact.cut);
  REQUIRE(exact.length == 3U);
  REQUIRE(TextCut::fit(context.font(), "all", width - 0.5F).cut);
}

TEST_CASE("Korean and accented text is cut between characters, at any width") {
  const Context context;
  constexpr std::string_view TEXT = "화면 초기화 완료 café ready";
  const float whole = TextCut::fit(context.font(), TEXT, 1000.0F).width;
  size_t before = 0U;
  for (uint32_t width = 0U; width < static_cast<uint32_t>(whole); ++width) {
    CAPTURE(width);
    const CutText cut =
        TextCut::fit(context.font(), TEXT, static_cast<float>(width));
    REQUIRE(cut.cut);
    REQUIRE(cut.length < TEXT.size());
    REQUIRE(atCharacter(TEXT, cut.length));
    REQUIRE(cut.width <= static_cast<float>(width));
    // More room never shows less.
    REQUIRE(cut.length >= before);
    before = cut.length;
  }
  REQUIRE(before > 0U);
}

}  // namespace
}  // namespace iv::ui
