#include "LogcatPart.h"

#include <cstdint>
#include <expected>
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

}  // namespace

options::OptionPart LogcatPart::make(
    const std::span<const logcat::LogViewKind> i_views,
    const std::function<logcat::MaxLinesOfViews()>& i_read,
    const std::function<void(logcat::MaxLinesSet)>& i_set) {
  std::vector<options::OptionEntry> entries;
  for (const logcat::LogViewKind view : i_views) {
    entries.push_back(
        {.spec = specOf(view),
         .read = [i_read, view]() -> options::OptionValue {
           return int64_t{i_read().at(view)};
         },
         .write = [i_set, view](const options::OptionValue& i_value)
             -> std::expected<void, std::string> {
           const auto* const lines = std::get_if<int64_t>(&i_value);
           if (lines == nullptr || !logcat::MaxLines::fits(*lines)) {
             return std::unexpected("Must be a whole number from 1 to 10");
           }
           i_set({view, static_cast<uint32_t>(*lines)});
           return {};
         },
         .reset = [i_set, view] { i_set({view, logcat::MaxLines::LEAST}); }});
  }
  return {
      .id = std::string(ID), .title = "Logcat", .entries = std::move(entries)};
}

}  // namespace iv::apps
