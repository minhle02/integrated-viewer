#include "LogcatPart.h"

#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace iv::apps {
namespace {

options::OptionSpec specOf(const logcat::LogViewKind i_view) {
  const bool widget = i_view == logcat::LOG_VIEW_KIND_WIDGET;
  return {
      .key =
          std::string(widget ? LogcatPart::WIDGET_KEY : LogcatPart::PAGE_KEY),
      .title = widget ? "Max lines per message in the widget"
                      : "Max lines per message",
      .description =
          widget
              ? "The same, for the logcat widget of the Integrated page."
              : "For the log and the search results of the Logcat page. A "
                "message that is too long for its column goes on more lines, "
                "up to this number. The rest is cut with \u201c\u2026\u201d. "
                "With 1, each message stays on one line.",
      .kind = options::OPTION_KIND_INTEGER,
      .fallback = int64_t{logcat::MaxLines::LEAST},
      .min = double{logcat::MaxLines::LEAST},
      .max = double{logcat::MaxLines::MOST},
      .choices = {}};
}

options::OptionSpec bordersSpec() {
  return {.key = std::string(LogcatPart::BORDERS_KEY),
          .title = "Table borders",
          .description =
              "Lines between the rows and the columns of the log, in "
              "every view that shows it.",
          .kind = options::OPTION_KIND_BOOLEAN,
          .fallback = false,
          .min = std::nullopt,
          .max = std::nullopt,
          .choices = {}};
}

}  // namespace

options::OptionPart LogcatPart::make(
    const std::span<const logcat::LogViewKind> i_views,
    const std::function<const logcat::AppState&()>& i_read,
    const std::function<void(logcat::AppMsg)>& i_send) {
  std::vector<options::OptionEntry> entries;
  for (const logcat::LogViewKind view : i_views) {
    entries.push_back(
        {.spec = specOf(view),
         .read = [i_read, view]() -> options::OptionValue {
           return int64_t{i_read().maxLines.at(view)};
         },
         .write = [i_send, view](const options::OptionValue& i_value)
             -> std::expected<void, std::string> {
           const auto* const lines = std::get_if<int64_t>(&i_value);
           if (lines == nullptr || !logcat::MaxLines::fits(*lines)) {
             return std::unexpected("Must be a whole number from 1 to 10");
           }
           i_send(logcat::MaxLinesSet{view, static_cast<uint32_t>(*lines)});
           return {};
         },
         .reset =
             [i_send, view] {
               i_send(logcat::MaxLinesSet{view, logcat::MaxLines::LEAST});
             }});
  }
  entries.push_back({.spec = bordersSpec(),
                     .read = [i_read]() -> options::OptionValue {
                       return i_read().tableBorders;
                     },
                     .write = [i_send](const options::OptionValue& i_value)
                         -> std::expected<void, std::string> {
                       const bool* const on = std::get_if<bool>(&i_value);
                       if (on == nullptr) {
                         return std::unexpected("Must be on or off");
                       }
                       i_send(logcat::TableBordersSet{*on});
                       return {};
                     },
                     .reset = [i_send] { i_send(logcat::TableBordersSet{}); }});
  return {
      .id = std::string(ID), .title = "Logcat", .entries = std::move(entries)};
}

}  // namespace iv::apps
