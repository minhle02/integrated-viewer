#include <imgui.h>

#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "iv/ui/TextCut.h"
#include "iv/ui/TextWrap.h"

namespace iv::ui {
namespace {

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
  float widthOf(const std::string_view i_text) const {
    return TextCut::fit(m_font, i_text, 100'000.0F).width;
  }

 private:
  FontRef m_font;
};

struct Wrapped {
  std::vector<std::string> lines;
  bool cut = false;
};

Wrapped wrap(const Context& i_context, const std::string_view i_text,
             const float i_width, const uint32_t i_most) {
  std::vector<TextSpan> spans;
  Wrapped wrapped;
  wrapped.cut =
      TextWrap::lines(i_context.font(), i_text, {i_width, i_most}, spans);
  for (const TextSpan& span : spans) {
    wrapped.lines.emplace_back(i_text.substr(span.offset, span.length));
  }
  return wrapped;
}

using Lines = std::vector<std::string>;

}  // namespace

TEST_CASE("TextWrap: text that fits exactly takes one line") {
  const Context context;
  const float width = context.widthOf("all of it");
  const Wrapped one = wrap(context, "all of it", width, 10U);
  CHECK(one.lines == Lines{"all of it"});
  CHECK_FALSE(one.cut);
  CHECK(wrap(context, "", width, 10U).lines == Lines{""});
}

TEST_CASE("TextWrap: long text goes on, and the last line has room for dots") {
  const Context context;
  const float width = context.widthOf("one two");
  const Wrapped all = wrap(context, "one two three four", width, 10U);
  CHECK(all.lines == Lines{"one two ", "three ", "four"});
  CHECK_FALSE(all.cut);

  const Wrapped two = wrap(context, "one two three four", width, 2U);
  REQUIRE(two.lines.size() == 2U);
  CHECK(two.cut);
  CHECK(context.widthOf(two.lines[1]) + context.widthOf(TextCut::DOTS) <=
        width + 0.01F);
}

TEST_CASE("TextWrap: at most one line is the text as TextCut cuts it") {
  const Context context;
  constexpr std::string_view TEXT = "one two three four";
  const float width = context.widthOf("one two th");
  const CutText cut = TextCut::fit(context.font(), TEXT, width);
  const Wrapped one = wrap(context, TEXT, width, 1U);
  CHECK(one.lines == Lines{std::string(TEXT.substr(0U, cut.length))});
  CHECK(one.cut);
}

TEST_CASE("TextWrap: spaces at the end of a text take no line") {
  const Context context;
  const Wrapped wrapped =
      wrap(context, "one two     ", context.widthOf("one two"), 10U);
  CHECK(wrapped.lines == Lines{"one two     "});
  CHECK_FALSE(wrapped.cut);
}

TEST_CASE("TextWrap: Korean text ends its lines between characters") {
  const Context context;
  constexpr std::string_view TEXT = "화면초기화완료화면초기화완료";
  const float whole = context.widthOf(TEXT);
  for (uint32_t step = 0U; static_cast<float>(step) < whole; ++step) {
    const auto width = static_cast<float>(step);
    const Wrapped wrapped = wrap(context, TEXT, width, 100U);
    std::string joined;
    for (const std::string& line : wrapped.lines) {
      // Each character has 3 bytes.
      REQUIRE_FALSE(line.empty());
      REQUIRE(line.size() % 3U == 0U);
      joined += line;
    }
    REQUIRE(joined == TEXT);
  }
}

}  // namespace iv::ui
