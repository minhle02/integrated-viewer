#include "iv/ui/Fonts.h"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <limits>
#include <string>

#include "iv/ui/Tokens.h"

namespace iv::ui {
namespace {

// Dear ImGui sizes a font by the height from its highest to its lowest point,
// not by its em square. These are that height in ems, from each font's tables.
constexpr float INTER_HEIGHT = 1.21F;
constexpr float JETBRAINS_MONO_HEIGHT = 1.32F;

// Lucide draws above the baseline only, so its icons sit high beside text.
constexpr float ICON_DROP = 2.0F;

// Whether the data begins as a TrueType or OpenType file does, and is long
// enough to be one. Dear ImGui stops the program on data that is not a font,
// rather than returning, so this is looked at first. A font damaged further on
// still stops it.
bool looksLikeFont(const std::span<const std::byte> i_data) {
  constexpr size_t SHORTEST = 101U;
  constexpr std::array<std::array<uint8_t, 4>, 4> STARTS = {{
      {0x00, 0x01, 0x00, 0x00},  // TrueType
      {'O', 'T', 'T', 'O'},      // OpenType with CFF outlines
      {'t', 'r', 'u', 'e'},      // Apple's TrueType
      {'t', 't', 'c', 'f'},      // a collection of fonts
  }};
  return i_data.size() >= SHORTEST &&
         std::ranges::any_of(STARTS, [i_data](const auto& i_start) {
           return std::ranges::equal(i_start, i_data.first(i_start.size()), {},
                                     {}, [](const std::byte i_byte) {
                                       return std::to_integer<uint8_t>(i_byte);
                                     });
         });
}

// Unicode's private use area, where the icons are. Inter and the system's
// fonts have letters of their own there, which must not win over the icons.
constexpr std::array<ImWchar, 3> PRIVATE_USE = {0xe000, 0xf8ff, 0};

// Adds one file: a new font, or letters for the one added last. A character
// comes from the first file added that has it, outside i_without.
ImFont* add(const std::span<const std::byte> i_data, const float i_size,
            const bool i_merge, const float i_drop,
            const ImWchar* const i_without) {
  if (!looksLikeFont(i_data) ||
      i_data.size() >
          static_cast<size_t>(std::numeric_limits<int32_t>::max())) {
    return nullptr;
  }
  ImFontConfig config;
  config.MergeMode = i_merge;
  config.Flags = ImFontFlags_NoLoadError;
  // Read where they are, not copied, and not freed by Dear ImGui.
  config.FontDataOwnedByAtlas = false;
  config.GlyphOffset.y = i_drop;
  config.GlyphExcludeRanges = i_without;
  // Dear ImGui asks for a writable pointer but only reads. Its size is an int.
  return ImGui::GetIO().Fonts->AddFontFromMemoryTTF(
      const_cast<std::byte*>(i_data.data()),
      static_cast<int32_t>(i_data.size()), i_size, &config);
}

std::expected<FontRef, base::Error> face(
    const std::string& i_name, const std::span<const std::byte> i_data,
    const float i_size, const std::span<const std::byte> i_korean,
    const std::span<const std::byte> i_icons) {
  const auto failure = [&i_name] {
    return std::unexpected(base::Error{base::ERROR_CODE_INVALID_ARGUMENT,
                                       "cannot load the " + i_name + " font"});
  };
  const bool withIcons = !i_icons.empty();
  ImFont* const font = add(i_data, i_size, false, 0.0F,
                           withIcons ? PRIVATE_USE.data() : nullptr);
  if (font == nullptr) {
    return failure();
  }
  // Before the Korean font, so that the icons come from their own.
  if (withIcons &&
      add(i_icons, ICON_SIZE, true, ICON_DROP, nullptr) == nullptr) {
    return failure();
  }
  // A size of 0 is the size of the font it is added to.
  if (!i_korean.empty() &&
      add(i_korean, 0.0F, true, 0.0F, nullptr) == nullptr) {
    return failure();
  }
  return FontRef{font, i_size};
}

}  // namespace

std::expected<FontSet, base::Error> Fonts::load(const FontData& i_data) {
  if (i_data.icons.empty()) {
    return std::unexpected(base::Error{base::ERROR_CODE_INVALID_ARGUMENT,
                                       "cannot load the icon font"});
  }
  // The text font comes first, which makes it Dear ImGui's default.
  const auto text = face("text", i_data.text, FONT_SIZE_TEXT * INTER_HEIGHT,
                         i_data.korean, i_data.icons);
  if (!text) {
    return std::unexpected(text.error());
  }
  const auto header =
      face("header", i_data.textStrong, FONT_SIZE_HEADER * INTER_HEIGHT,
           i_data.korean, i_data.icons);
  if (!header) {
    return std::unexpected(header.error());
  }
  const auto log =
      face("log", i_data.log, FONT_SIZE_LOG * JETBRAINS_MONO_HEIGHT,
           i_data.korean, {});
  if (!log) {
    return std::unexpected(log.error());
  }
  const auto logStrong =
      face("bold log", i_data.logStrong, FONT_SIZE_LOG * JETBRAINS_MONO_HEIGHT,
           i_data.korean, {});
  if (!logStrong) {
    return std::unexpected(logStrong.error());
  }
  ImGui::GetStyle().FontSizeBase = text->size;
  return FontSet{*text, *header, *log, *logStrong};
}

}  // namespace iv::ui
