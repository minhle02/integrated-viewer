#include "iv/logcat/client/IntentReader.h"

#include <flatbuffers/flatbuffers.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <string>
#include <utility>

#include "iv/logcat/app/filters/FilterRules.h"
#include "iv/logcat/core/LogLine.h"
#include "iv/ports/FileRef.h"
#include "iv/ui/UserColor.h"
#include "view_generated.h"

namespace iv::logcat {
namespace {

namespace fb = view::fb;

// view.fbs numbers the fields as CopyAs.h does.
static_assert(static_cast<size_t>(fb::CopyField::MAX) + 1U == COPY_FIELD_MAX);
static_assert(static_cast<uint8_t>(fb::CopyField::Message) ==
              COPY_FIELD_MESSAGE);

// No view is as tall as this, in rows.
constexpr double TALLEST_VIEW = 10000.0;

std::string textOf(const flatbuffers::String* const i_text) {
  return i_text == nullptr ? std::string() : i_text->str();
}

std::filesystem::path pathOf(const flatbuffers::String& i_utf8) {
  const std::string text = i_utf8.str();
  return std::filesystem::path(std::u8string(text.begin(), text.end()));
}

// A field's pattern, where an empty one is none.
std::optional<TextMatch> matchOf(const fb::Match* const i_match) {
  if (i_match == nullptr || i_match->pattern()->size() == 0U) {
    return std::nullopt;
  }
  return TextMatch{i_match->pattern()->str(), i_match->ignore_case()};
}

std::optional<FilterItem> filterOf(const fb::FilterSpec& i_spec) {
  const auto kind = static_cast<uint8_t>(i_spec.kind());
  const auto style = static_cast<uint8_t>(i_spec.style());
  const fb::UserColor* const color = i_spec.user_color();
  if (kind >= FILTER_KIND_MAX || style >= ui::USER_COLOR_STYLE_MAX ||
      (color != nullptr && (color->hue() >= ui::USER_HUE_MAX ||
                            color->shade() >= ui::USER_SHADE_MAX))) {
    return std::nullopt;
  }
  const fb::Predicate& when = *i_spec.when();
  FilterItem item;
  item.filter.id = i_spec.id();
  item.filter.kind = static_cast<FilterKind>(kind);
  item.filter.enabled = i_spec.enabled();
  item.filter.when.levels = when.levels();
  item.filter.when.pid = matchOf(when.pid());
  item.filter.when.tid = matchOf(when.tid());
  item.filter.when.tag = matchOf(when.tag());
  item.filter.when.message = matchOf(when.message());
  item.name = textOf(i_spec.name());
  if (color != nullptr) {
    item.color = ui::UserColor{static_cast<ui::UserHue>(color->hue()),
                               static_cast<ui::UserShade>(color->shade())};
  }
  item.style = static_cast<ui::UserColorStyle>(style);
  item = FilterRules::normalized(std::move(item));
  if (FilterRules::isBlank(item)) {
    return std::nullopt;
  }
  return item;
}

template <class Msg>
ReadIntent toApp(Msg i_msg) {
  AppMessages messages;
  messages.msgs.emplace_back(std::move(i_msg));
  return messages;
}

ReadIntent toFiles(FilesMsg i_msg) { return toApp(ToFiles{std::move(i_msg)}); }
ReadIntent toFilters(FiltersMsg i_msg) {
  return toApp(ToFilters{std::move(i_msg)});
}
ReadIntent toSearch(SearchMsg i_msg) {
  return toApp(ToSearch{std::move(i_msg)});
}
ReadIntent toStream(StreamMsg i_msg) {
  return toApp(ToStream{std::move(i_msg)});
}

std::optional<Panel> panelOf(const fb::PanelId i_panel) {
  const auto raw = static_cast<uint8_t>(i_panel);
  if (raw >= PANEL_MAX) {
    return std::nullopt;
  }
  return static_cast<Panel>(raw);
}

std::optional<ReadIntent> toTable(const fb::PanelId i_panel,
                                  const TableGesture& i_gesture) {
  const std::optional<Panel> panel = panelOf(i_panel);
  if (!panel) {
    return std::nullopt;
  }
  return TableAsked{*panel, i_gesture};
}

ReadIntent openPaths(const fb::OpenPaths& i_open) {
  std::vector<ports::FileRef> files;
  files.reserve(i_open.paths()->size());
  for (const flatbuffers::String* const path : *i_open.paths()) {
    files.push_back({ports::VOLUME_ID_FILES, pathOf(*path)});
  }
  AppMessages messages;
  messages.msgs.emplace_back(ToFiles{FilesChosen{std::move(files)}});
  if (!i_open.arrange()) {
    messages.msgs.emplace_back(ToFiles{FilesOpenPressed{}});
  }
  return messages;
}

std::optional<ReadIntent> resized(const fb::TableResized& i_resized) {
  const double rows = i_resized.visible_rows();
  const double length = i_resized.track()->length();
  const double thumb = i_resized.track()->minimum_thumb();
  if (!std::isfinite(rows) || !std::isfinite(length) || !std::isfinite(thumb)) {
    return std::nullopt;
  }
  return toTable(i_resized.panel(),
                 TableResized{std::clamp(rows, 0.0, TALLEST_VIEW),
                              {std::max(0.0, length), std::max(0.0, thumb)}});
}

// Files, filters, the quick filter and the search.
std::optional<ReadIntent> ofPanels(const fb::Intent& i_intent) {
  switch (i_intent.body_type()) {
    case fb::IntentBody::OpenPaths:
      return openPaths(*i_intent.body_as_OpenPaths());
    case fb::IntentBody::FilesBrowse:
      return toFiles(FilesBrowsePressed{});
    case fb::IntentBody::FilesArrange:
      return toFiles(FilesArrangePressed{});
    case fb::IntentBody::FilesMove: {
      const auto& move = *i_intent.body_as_FilesMove();
      return toFiles(
          FilesMoved{move.index(), move.up() ? FILE_STEP_UP : FILE_STEP_DOWN});
    }
    case fb::IntentBody::FilesRemove:
      return toFiles(FilesRemoved{i_intent.body_as_FilesRemove()->index()});
    case fb::IntentBody::FilesOpen:
      return toFiles(FilesOpenPressed{});
    case fb::IntentBody::FilesCancel:
      return toFiles(FilesCancelPressed{});
    case fb::IntentBody::FilesClose:
      return toFiles(FilesClosePressed{});
    case fb::IntentBody::FilterAdd: {
      auto item = filterOf(*i_intent.body_as_FilterAdd()->filter());
      if (!item) {
        return std::nullopt;
      }
      return toFilters(FilterAdded{std::move(*item)});
    }
    case fb::IntentBody::FilterChange: {
      auto item = filterOf(*i_intent.body_as_FilterChange()->filter());
      if (!item) {
        return std::nullopt;
      }
      return toFilters(FilterChanged{std::move(*item)});
    }
    case fb::IntentBody::FilterRemove:
      return toFilters(FilterRemoved{i_intent.body_as_FilterRemove()->id()});
    case fb::IntentBody::FilterMove: {
      const auto& move = *i_intent.body_as_FilterMove();
      return toFilters(FilterMoved{
          move.id(), move.up() ? FILTER_STEP_UP : FILTER_STEP_DOWN});
    }
    case fb::IntentBody::FilterToggle: {
      const auto& toggle = *i_intent.body_as_FilterToggle();
      return toFilters(FilterToggled{toggle.id(), toggle.enabled()});
    }
    case fb::IntentBody::FiltersToggleAll:
      return toFilters(
          FiltersAllToggled{i_intent.body_as_FiltersToggleAll()->enabled()});
    case fb::IntentBody::FiltersApply:
      return toFilters(FiltersApplyPressed{});
    case fb::IntentBody::QuickEdit: {
      const auto& edit = *i_intent.body_as_QuickEdit();
      return toFilters(QuickEdited{matchOf(edit.pid()), matchOf(edit.tid()),
                                   matchOf(edit.tag()),
                                   matchOf(edit.message())});
    }
    case fb::IntentBody::QuickApply:
      return toFilters(QuickApplyPressed{});
    case fb::IntentBody::QuickCommit: {
      const uint8_t field = i_intent.body_as_QuickCommit()->field();
      if (field >= QUICK_FIELD_MAX) {
        return std::nullopt;
      }
      return toFilters(QuickCommitted{static_cast<QuickField>(field)});
    }
    case fb::IntentBody::QuickClear:
      return toFilters(QuickCleared{});
    case fb::IntentBody::QuickCase: {
      const auto& pressed = *i_intent.body_as_QuickCase();
      if (pressed.field() >= QUICK_FIELD_MAX) {
        return std::nullopt;
      }
      return toFilters(QuickCaseSet{static_cast<QuickField>(pressed.field()),
                                    pressed.match_case()});
    }
    case fb::IntentBody::LevelToggle: {
      const uint8_t level = i_intent.body_as_LevelToggle()->level();
      if (level == LOG_LEVEL_UNKNOWN || level >= LOG_LEVEL_MAX) {
        return std::nullopt;
      }
      return toFilters(LevelToggled{static_cast<LogLevel>(level)});
    }
    case fb::IntentBody::SearchEdit: {
      const auto& edit = *i_intent.body_as_SearchEdit();
      return toSearch(
          SearchEdited{TextMatch{edit.pattern()->str(), edit.ignore_case()}});
    }
    case fb::IntentBody::SearchRegex:
      return toSearch(SearchRegexSet{i_intent.body_as_SearchRegex()->regex()});
    case fb::IntentBody::Search:
      return toSearch(SearchPressed{});
    case fb::IntentBody::SearchClear:
      return toSearch(SearchClearPressed{});
    default:
      return std::nullopt;
  }
}

// The tables, the bookmarks and the stream.
std::optional<ReadIntent> ofRows(const fb::Intent& i_intent) {
  switch (i_intent.body_type()) {
    case fb::IntentBody::TableResized:
      return resized(*i_intent.body_as_TableResized());
    case fb::IntentBody::TableScrolled: {
      const auto& scrolled = *i_intent.body_as_TableScrolled();
      if (!std::isfinite(scrolled.rows())) {
        return std::nullopt;
      }
      return toTable(scrolled.panel(), TableScrolled{scrolled.rows()});
    }
    case fb::IntentBody::TablePaged: {
      const auto& paged = *i_intent.body_as_TablePaged();
      return toTable(paged.panel(), TablePaged{paged.up()});
    }
    case fb::IntentBody::TableToEnd: {
      const auto& ended = *i_intent.body_as_TableToEnd();
      return toTable(ended.panel(), TableToEnd{ended.bottom()});
    }
    case fb::IntentBody::ThumbDragged: {
      const auto& dragged = *i_intent.body_as_ThumbDragged();
      if (!std::isfinite(dragged.top())) {
        return std::nullopt;
      }
      return toTable(dragged.panel(), ThumbDragged{dragged.top()});
    }
    case fb::IntentBody::ThumbReleased:
      return toTable(i_intent.body_as_ThumbReleased()->panel(),
                     ThumbReleased{});
    case fb::IntentBody::RowPressed: {
      const auto& pressed = *i_intent.body_as_RowPressed();
      return toTable(
          pressed.panel(),
          RowPressed{pressed.row(), pressed.extend(), pressed.toggle()});
    }
    case fb::IntentBody::RowDragged: {
      const auto& dragged = *i_intent.body_as_RowDragged();
      return toTable(dragged.panel(), RowDragged{dragged.row()});
    }
    case fb::IntentBody::RowMenuOpened: {
      const auto& menu = *i_intent.body_as_RowMenuOpened();
      return toTable(menu.panel(), RowMenuOpened{menu.row()});
    }
    case fb::IntentBody::SelectionStepped: {
      const auto& stepped = *i_intent.body_as_SelectionStepped();
      return toTable(stepped.panel(),
                     SelectionStepped{stepped.up(), stepped.extend()});
    }
    case fb::IntentBody::CopySelection: {
      const auto& copy = *i_intent.body_as_CopySelection();
      const auto panel = panelOf(copy.panel());
      const auto field = static_cast<uint8_t>(copy.field());
      if (!panel || field >= COPY_FIELD_MAX) {
        return std::nullopt;
      }
      return CopyAsked{*panel, {static_cast<CopyField>(field), copy.filter()}};
    }
    case fb::IntentBody::BookmarkRow: {
      const auto& row = *i_intent.body_as_BookmarkRow();
      const auto panel = panelOf(row.panel());
      if (!panel) {
        return std::nullopt;
      }
      return BookmarkRowAsked{*panel, row.row()};
    }
    case fb::IntentBody::BookmarkPress: {
      const auto& bookmark = *i_intent.body_as_BookmarkPress();
      return toApp(
          ToBookmarks{BookmarkPressed{{bookmark.segment(), bookmark.line()}}});
    }
    case fb::IntentBody::BookmarkRemove: {
      const auto& bookmark = *i_intent.body_as_BookmarkRemove();
      return toApp(
          ToBookmarks{BookmarkRemoved{{bookmark.segment(), bookmark.line()}}});
    }
    case fb::IntentBody::DeviceChoose:
      return toStream(
          DeviceChosen{i_intent.body_as_DeviceChoose()->serial()->str()});
    case fb::IntentBody::StreamStart:
      return toStream(StreamStartPressed{});
    case fb::IntentBody::StreamStop:
      return toStream(StreamStopPressed{});
    case fb::IntentBody::DevicesRetry:
      return toStream(DevicesRetryPressed{});
    case fb::IntentBody::StreamPause:
      return toStream(StreamPausePressed{});
    case fb::IntentBody::StreamResume:
      return toStream(StreamResumePressed{});
    case fb::IntentBody::StreamSave:
      return StreamSaveAsked{};
    default:
      return ofPanels(i_intent);
  }
}

}  // namespace

std::optional<ReadIntent> IntentReader::read(
    const std::span<const std::byte> i_bytes) {
  const auto* const data = reinterpret_cast<const uint8_t*>(i_bytes.data());
  flatbuffers::Verifier verifier(data, i_bytes.size());
  if (!verifier.VerifyBuffer<fb::Intent>("IVVW")) {
    return std::nullopt;
  }
  return ofRows(*flatbuffers::GetRoot<fb::Intent>(data));
}

}  // namespace iv::logcat
