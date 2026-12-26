#include "iv/ui/Fonts.h"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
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

// A font's height from its highest to its lowest point, in ems, read from its
// tables as Dear ImGui reads them, or nothing if they cannot be read. Of a
// collection, the first font's.
std::optional<float> heightInEms(const std::span<const std::byte> i_data) {
  const auto u16 = [i_data](const size_t i_at) -> std::optional<uint32_t> {
    if (i_at + 2U > i_data.size()) {
      return std::nullopt;
    }
    return (std::to_integer<uint32_t>(i_data[i_at]) << 8U) |
           std::to_integer<uint32_t>(i_data[i_at + 1U]);
  };
  const auto u32 = [&u16](const size_t i_at) -> std::optional<uint32_t> {
    const auto high = u16(i_at);
    const auto low = u16(i_at + 2U);
    if (!high || !low) {
      return std::nullopt;
    }
    return (*high << 16U) | *low;
  };
  // A table's offset in the data.
  const auto table = [&](const size_t i_font,
                         const uint32_t i_tag) -> std::optional<size_t> {
    const auto count = u16(i_font + 4U);
    for (uint32_t index = 0U; count && index < *count; ++index) {
      const size_t record = i_font + 12U + size_t{16U} * index;
      if (u32(record) == i_tag) {
        const auto offset = u32(record + 8U);
        return offset ? std::optional<size_t>(*offset) : std::nullopt;
      }
    }
    return std::nullopt;
  };
  constexpr uint32_t COLLECTION = 0x74746366U;  // "ttcf"
  constexpr uint32_t HEAD = 0x68656164U;        // "head"
  constexpr uint32_t HHEA = 0x68686561U;        // "hhea"
  size_t font = 0U;
  if (u32(0U) == COLLECTION) {
    const auto first = u32(12U);
    if (!first) {
      return std::nullopt;
    }
    font = *first;
  }
  const auto head = table(font, HEAD);
  const auto hhea = table(font, HHEA);
  if (!head || !hhea) {
    return std::nullopt;
  }
  const auto unitsPerEm = u16(*head + 18U);
  const auto ascender = u16(*hhea + 4U);
  const auto descender = u16(*hhea + 6U);
  if (!unitsPerEm || *unitsPerEm == 0U || !ascender || !descender) {
    return std::nullopt;
  }
  // Both are signed: the descender is below the baseline, so negative.
  const int32_t height =
      static_cast<int16_t>(*ascender) - static_cast<int16_t>(*descender);
  return static_cast<float>(height) / static_cast<float>(*unitsPerEm);
}

// One face: its own font at i_em pixels to the em, then the icons if it has
// them, then the fonts of other scripts, for the letters it lacks.
std::expected<FontRef, base::Error> face(
    const std::string& i_name, const std::span<const std::byte> i_data,
    const float i_em, const float i_heightInEms, const FontData& i_fonts,
    const bool i_withIcons) {
  const auto failure = [&i_name] {
    return std::unexpected(base::Error{base::ERROR_CODE_INVALID_ARGUMENT,
                                       "cannot load the " + i_name + " font"});
  };
  const float size = i_em * i_heightInEms;
  ImFont* const font = add(i_data, size, false, 0.0F,
                           i_withIcons ? PRIVATE_USE.data() : nullptr);
  if (font == nullptr) {
    return failure();
  }
  // Before the other scripts, so that the icons come from their own font.
  if (i_withIcons &&
      add(i_fonts.icons, ICON_SIZE, true, ICON_DROP, nullptr) == nullptr) {
    return failure();
  }
  // Sized so that an em is as wide as the face's own: Dear ImGui sizes each
  // file by its height, and these are taller than Latin fonts. A size of 0 is
  // the face's, for a font whose height cannot be read.
  for (const std::span<const std::byte> script :
       {i_fonts.korean, i_fonts.arabic}) {
    if (script.empty()) {
      continue;
    }
    const float scriptSize = i_em * heightInEms(script).value_or(0.0F);
    if (add(script, scriptSize, true, 0.0F, nullptr) == nullptr) {
      return failure();
    }
  }
  return FontRef{font, size};
}

}  // namespace

std::expected<FontSet, base::Error> Fonts::load(const FontData& i_data) {
  if (i_data.icons.empty()) {
    return std::unexpected(base::Error{base::ERROR_CODE_INVALID_ARGUMENT,
                                       "cannot load the icon font"});
  }
  // The text font comes first, which makes it Dear ImGui's default.
  const auto text =
      face("text", i_data.text, FONT_SIZE_TEXT, INTER_HEIGHT, i_data, true);
  if (!text) {
    return std::unexpected(text.error());
  }
  const auto header = face("header", i_data.textStrong, FONT_SIZE_HEADER,
                           INTER_HEIGHT, i_data, true);
  if (!header) {
    return std::unexpected(header.error());
  }
  const auto log = face("log", i_data.log, FONT_SIZE_LOG, JETBRAINS_MONO_HEIGHT,
                        i_data, false);
  if (!log) {
    return std::unexpected(log.error());
  }
  const auto logStrong = face("bold log", i_data.logStrong, FONT_SIZE_LOG,
                              JETBRAINS_MONO_HEIGHT, i_data, false);
  if (!logStrong) {
    return std::unexpected(logStrong.error());
  }
  ImGui::GetStyle().FontSizeBase = text->size;
  return FontSet{*text, *header, *log, *logStrong};
}

}  // namespace iv::ui
