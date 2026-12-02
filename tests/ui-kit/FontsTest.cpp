#include <imgui.h>

#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <filesystem>
#include <memory>
#include <span>
#include <string>
#include <string_view>

#include "iv/platform/MappedFile.h"
#include "iv/ui/Fonts.h"
#include "iv/ui/Icons.h"

namespace iv::ui {
namespace {

// A Dear ImGui context, destroyed when the test ends, also if it fails.
class Context {
 public:
  Context() { ImGui::CreateContext(); }
  Context(const Context&) = delete;
  Context& operator=(const Context&) = delete;
  ~Context() { ImGui::DestroyContext(); }
};

std::unique_ptr<platform::MappedFile> asset(const std::string& i_name) {
  auto file = platform::MappedFile::open(std::filesystem::path(IV_ASSET_DIR) /
                                         "fonts" / i_name);
  REQUIRE(file.has_value());
  return std::move(*file);
}

// The character of an icon: three bytes of UTF-8.
ImWchar codepoint(const std::string_view i_icon) {
  REQUIRE(i_icon.size() == 3U);
  const auto byte = [i_icon](const size_t i_at) {
    return static_cast<uint32_t>(static_cast<unsigned char>(i_icon[i_at]));
  };
  return static_cast<ImWchar>(((byte(0U) % 16U) * 4096U) +
                              ((byte(1U) % 64U) * 64U) + (byte(2U) % 64U));
}

constexpr std::array<const char*, 15> ICONS = {
    ICON_CASE_SENSITIVE, ICON_CHECK,        ICON_CHEVRON_DOWN,
    ICON_CHEVRON_UP,     ICON_CIRCLE_ALERT, ICON_FOLDER_OPEN,
    ICON_GRIP_VERTICAL,  ICON_LIST_FILTER,  ICON_MONITOR,
    ICON_MOON,           ICON_PENCIL,       ICON_PLUS,
    ICON_SEARCH,         ICON_SUN,          ICON_X};

// The system's font has its own characters where the icons are, so it is
// loaded too when it is there.
constexpr const char* HANGUL_FONT =
    "/System/Library/Fonts/Supplemental/AppleGothic.ttf";

TEST_CASE("The bundled fonts load, and the icons come from the icon font") {
  const auto text = asset("Inter-Regular.ttf");
  const auto textStrong = asset("Inter-SemiBold.ttf");
  const auto log = asset("JetBrainsMono-Regular.ttf");
  const auto logStrong = asset("JetBrainsMono-Bold.ttf");
  const auto icons = asset("lucide.ttf");
  const auto korean = platform::MappedFile::open(HANGUL_FONT);
  // Destroyed before the files, which it reads from.
  const Context context;
  // Lets glyphs be looked up without a renderer.
  ImGui::GetIO().BackendFlags = ImGuiBackendFlags_RendererHasTextures;

  const auto fonts =
      Fonts::load({text->bytes(), textStrong->bytes(), log->bytes(),
                   logStrong->bytes(), icons->bytes(),
                   korean ? (*korean)->bytes() : std::span<const std::byte>()});
  REQUIRE(fonts.has_value());
  REQUIRE(ImGui::GetStyle().FontSizeBase == fonts->text.size);
  REQUIRE(fonts->log.font->IsGlyphInFont(L'0'));
  REQUIRE(fonts->logStrong.font->IsGlyphInFont(L'W'));

  // The files of a font are numbered in the order added; the icons are second.
  for (const FontRef& face : {fonts->text, fonts->header}) {
    ImFontBaked* const baked = face.font->GetFontBaked(face.size);
    for (const char* const icon : ICONS) {
      const ImWchar character = codepoint(icon);
      CAPTURE(character);
      const ImFontGlyph* const glyph = baked->FindGlyphNoFallback(character);
      REQUIRE(glyph != nullptr);
      REQUIRE(glyph->SourceIdx == 1U);
    }
    REQUIRE(baked->FindGlyphNoFallback(L'A')->SourceIdx == 0U);
  }
}

TEST_CASE("Fonts that cannot be read are reported") {
  const std::array<std::byte, 8> tiny{};
  const std::array<std::byte, 200> garbage{};
  const Context context;
  REQUIRE(!Fonts::load({}).has_value());
  REQUIRE(!Fonts::load({tiny, tiny, tiny, tiny, tiny, {}}).has_value());
  REQUIRE(!Fonts::load({garbage, garbage, garbage, garbage, garbage, {}})
               .has_value());
}

}  // namespace
}  // namespace iv::ui
