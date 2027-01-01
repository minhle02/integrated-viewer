#include "IntegratedOptions.h"

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string_view>
#include <system_error>

#include "iv/base/PathText.h"
#include "iv/logcat/app/MaxLines.h"
#include "iv/ui/Theme.h"

namespace iv::integrated {
namespace {

// The theme that a word names, if it names one.
std::optional<ui::ThemeId> themeOf(const std::string_view i_word) {
  if (i_word == "dark" || i_word == "light") {
    return ui::Theme::forSystem(i_word == "dark");
  }
  return ui::Theme::find(i_word);
}

// Whether a word that does not start with -- sets up a picture. Only after
// --screenshot does it: before, it is a file.
bool takeSetUpWord(Options& o_options, const std::string_view i_word) {
  if (!o_options.screenshot) {
    return false;
  }
  bool* const flag = i_word == "select"     ? &o_options.select
                     : i_word == "bookmark" ? &o_options.bookmark
                     : i_word == "filter"   ? &o_options.filterDialog
                     : i_word == "order"    ? &o_options.order
                     : i_word == "stream"   ? &o_options.stream
                     : i_word == "pause"    ? &o_options.pause
                                            : nullptr;
  if (flag != nullptr) {
    *flag = true;
    return true;
  }
  if (const auto theme = themeOf(i_word)) {
    o_options.theme = theme;
    return true;
  }
  return false;
}

// The text option of a picture that a word names. Empty if it names none, or
// if no --screenshot came before it.
std::optional<std::string>* textOf(Options& o_options,
                                   const std::string_view i_word) {
  if (!o_options.screenshot) {
    return nullptr;
  }
  return i_word == "--quick"       ? &o_options.quickMessage
         : i_word == "--search"    ? &o_options.search
         : i_word == "--color-tag" ? &o_options.colorTag
         : i_word == "--hide-tag"  ? &o_options.hideTag
         : i_word == "--from"      ? &o_options.from
         : i_word == "--to"        ? &o_options.to
                                   : nullptr;
}

// The most lines of a message, or nothing if the number does not fit.
std::optional<uint32_t> linesOf(const std::string_view i_text) {
  uint32_t lines = 0U;
  const char* const end = std::to_address(i_text.end());
  const auto [stop, error] =
      std::from_chars(std::to_address(i_text.begin()), end, lines);
  return error == std::errc{} && stop == end && logcat::MaxLines::fits(lines)
             ? std::optional(lines)
             : std::nullopt;
}

// Takes an option with its value. Whether the two make sense.
bool takeOption(Options& o_options, const std::string_view i_word,
                const std::string& i_value) {
  if (i_word == "--adb") {
    o_options.adb = base::PathText::fromUtf8(i_value);
  } else if (i_word == "--screenshot") {
    o_options.screenshot = base::PathText::fromUtf8(i_value);
  } else if (i_word == "--fork") {
    o_options.fork = i_value;
  } else if (i_word == "--title") {
    o_options.title = i_value;
  } else if (i_word == "--layout") {
    // An iterator, which MSVC does not make a pointer.
    const auto found = std::ranges::find(LAYOUTS, i_value, &LayoutGrid::key);
    if (found == LAYOUTS.end()) {
      return false;
    }
    o_options.layout = static_cast<Layout>(found - LAYOUTS.begin());
  } else if (i_word == "--page") {
    if (i_value == "logcat") {
      o_options.page = PAGE_LOGCAT;
    } else if (i_value == "settings") {
      o_options.page = PAGE_SETTINGS;
    } else if (i_value == "integrated") {
      o_options.page = PAGE_INTEGRATED;
    } else if (i_value.starts_with("plugin:") &&
               i_value.find('/') != std::string_view::npos) {
      // plugin:NAME/ID
      const std::string_view ref = std::string_view(i_value).substr(7U);
      const size_t slash = ref.find('/');
      o_options.page = PAGE_PLUGIN;
      o_options.pluginPage = {.plugin = std::string(ref.substr(0U, slash)),
                              .id = std::string(ref.substr(slash + 1U))};
    } else {
      return false;
    }
  } else if (i_word == "--plugins") {
    o_options.plugins = base::PathText::fromUtf8(i_value);
  } else if (i_word == "--lines" && o_options.screenshot) {
    o_options.lines = linesOf(i_value);
    return o_options.lines.has_value();
  } else if (auto* const text = textOf(o_options, i_word)) {
    *text = i_value;
  } else {
    return false;
  }
  return true;
}

}  // namespace

std::optional<Options> OptionsParser::parse(
    const std::vector<std::string>& i_arguments) {
  Options options;
  for (size_t index = 0U; index < i_arguments.size(); ++index) {
    const std::string_view word = i_arguments[index];
    if (!word.starts_with("--")) {
      if (!takeSetUpWord(options, word)) {
        options.files.push_back(base::PathText::fromUtf8(i_arguments[index]));
      }
      continue;
    }
    if (index + 1U >= i_arguments.size() ||
        !takeOption(options, word, i_arguments[index + 1U])) {
      return std::nullopt;
    }
    ++index;
  }
  return options;
}

}  // namespace iv::integrated
