#include "iv/logcat/client/StateWriter.h"

#include <flatbuffers/flatbuffers.h>

#include <array>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "iv/logcat/api/RowText.h"
#include "iv/logcat/app/LoadBar.h"
#include "iv/logcat/app/RecentMatch.h"
#include "iv/logcat/app/bookmarks/BookmarkLimit.h"
#include "iv/logcat/app/bookmarks/BookmarkList.h"
#include "iv/logcat/app/files/ShownFiles.h"
#include "iv/logcat/app/filters/FilterChanges.h"
#include "iv/logcat/app/log/EmptyLog.h"
#include "iv/logcat/app/rows/RowCells.h"
#include "iv/logcat/app/rows/RowList.h"
#include "iv/logcat/app/rows/RowStyles.h"
#include "iv/logcat/app/rows/SelectedLines.h"
#include "iv/logcat/app/save/SaveUpdate.h"
#include "iv/logcat/app/stream/StreamUpdate.h"
#include "iv/ui/TableSelect.h"
#include "iv/ui/UserPalette.h"
#include "view_generated.h"

namespace iv::logcat {
namespace {

namespace fb = view::fb;
using Builder = flatbuffers::FlatBufferBuilder;
template <typename T>
using Offset = flatbuffers::Offset<T>;
using String = Offset<flatbuffers::String>;
using Bytes = Offset<flatbuffers::Vector<uint8_t>>;

String text(Builder& o_builder, const std::string_view i_text) {
  return o_builder.CreateString(i_text.data(), i_text.size());
}

String pathText(Builder& o_builder, const std::filesystem::path& i_path) {
  const std::u8string utf8 = i_path.generic_u8string();
  return o_builder.CreateString(reinterpret_cast<const char*>(utf8.data()),
                                utf8.size());
}

// Text of the log, which need not be UTF-8.
Bytes bytes(Builder& o_builder, const std::string_view i_text) {
  return o_builder.CreateVector(reinterpret_cast<const uint8_t*>(i_text.data()),
                                i_text.size());
}

template <class Value, class From>
flatbuffers::Optional<Value> optional(const std::optional<From>& i_value) {
  if (!i_value) {
    return flatbuffers::nullopt;
  }
  return static_cast<Value>(*i_value);
}

template <class Paths>
auto pathList(Builder& o_builder, const Paths& i_files) {
  std::vector<String> paths;
  paths.reserve(i_files.size());
  for (const ports::FileRef& file : i_files) {
    paths.push_back(pathText(o_builder, file.path));
  }
  return o_builder.CreateVector(paths);
}

auto problemList(Builder& o_builder,
                 const std::vector<FileProblem>& i_problems) {
  std::vector<Offset<fb::FileProblem>> problems;
  problems.reserve(i_problems.size());
  for (const FileProblem& problem : i_problems) {
    const String message = text(o_builder, problem.error.message);
    problems.push_back(fb::CreateFileProblem(o_builder, problem.file, message));
  }
  return o_builder.CreateVector(problems);
}

Offset<fb::FilesSection> files(Builder& o_builder, const AppState& i_state) {
  const FilesState& state = i_state.files;
  const auto open = pathList(o_builder, state.open);
  const auto ordering = pathList(
      o_builder, state.ordering.value_or(std::vector<ports::FileRef>{}));
  fb::FilesPhaseKind phase = fb::FilesPhaseKind::Closed;
  String failure;
  if (std::holds_alternative<FilesLoading>(state.phase)) {
    phase = fb::FilesPhaseKind::Loading;
  } else if (std::holds_alternative<FilesLoaded>(state.phase)) {
    phase = fb::FilesPhaseKind::Loaded;
  } else if (const auto* const failed =
                 std::get_if<FilesFailed>(&state.phase)) {
    phase = fb::FilesPhaseKind::Failed;
    failure = text(o_builder, failed->error.message);
  }
  Offset<fb::FilesCheck> check;
  if (state.checking) {
    check = fb::CreateFilesCheck(o_builder, state.checking->fileIndex,
                                 state.checking->fileCount);
  }
  std::optional<uint32_t> loading;
  if (phase == fb::FilesPhaseKind::Loading && state.progress) {
    loading = state.progress->fileIndex;
  }
  std::optional<uint64_t> lines;
  if (state.progress) {
    lines = state.progress->lineCount;
  }
  const auto problems = problemList(o_builder, state.problems);
  return fb::CreateFilesSection(
      o_builder, open, state.ordering.has_value(), ordering, phase, failure,
      check, optional<uint32_t>(loading), optional<uint64_t>(lines),
      optional<double>(LoadBar::done(i_state)), problems);
}

Offset<fb::Match> match(Builder& o_builder,
                        const std::optional<TextMatch>& i_match) {
  if (!i_match) {
    return {};
  }
  const String pattern = text(o_builder, i_match->pattern);
  return fb::CreateMatch(o_builder, pattern, i_match->ignoreCase);
}

Offset<fb::Predicate> predicate(Builder& o_builder, const Predicate& i_when) {
  const auto pid = match(o_builder, i_when.pid);
  const auto tid = match(o_builder, i_when.tid);
  const auto tag = match(o_builder, i_when.tag);
  const auto message = match(o_builder, i_when.message);
  return fb::CreatePredicate(o_builder, i_when.levels, pid, tid, tag, message);
}

Offset<fb::FilterProblem> filterProblem(Builder& o_builder,
                                        const RequestError& i_error) {
  const String message = text(o_builder, i_error.error.message);
  return fb::CreateFilterProblem(o_builder,
                                 optional<uint32_t>(i_error.filterId), message);
}

Offset<flatbuffers::Vector<Offset<fb::Suggestion>>> suggestions(
    Builder& o_builder, const RecentValues& i_recent,
    const std::string_view i_query) {
  std::vector<Offset<fb::Suggestion>> list;
  for (const Suggestion& found : RecentMatch::suggest(i_recent, i_query)) {
    const String value = text(o_builder, i_recent[found.index]);
    std::vector<uint32_t> marks;
    marks.reserve(found.marks.size());
    for (const size_t mark : found.marks) {
      marks.push_back(static_cast<uint32_t>(mark));
    }
    const auto offsets = o_builder.CreateVector(marks);
    list.push_back(fb::CreateSuggestion(
        o_builder, value, static_cast<uint8_t>(found.distance), offsets));
  }
  return o_builder.CreateVector(list);
}

// A user color as the wire has it, or none.
std::optional<fb::UserColor> userColor(
    const std::optional<ui::UserColor>& i_color) {
  if (!i_color) {
    return std::nullopt;
  }
  return fb::UserColor(i_color->hue, i_color->shade);
}

const fb::UserColor* pointer(const std::optional<fb::UserColor>& i_color) {
  return i_color ? &*i_color : nullptr;
}

Offset<fb::FiltersSection> filters(Builder& o_builder,
                                   const AppState& i_state) {
  const FiltersState& state = i_state.filters;
  std::vector<Offset<fb::FilterSpec>> items;
  items.reserve(state.active.size());
  for (const FilterItem& item : state.active) {
    const String name = text(o_builder, item.name);
    const auto when = predicate(o_builder, item.filter.when);
    const std::optional<fb::UserColor> color = userColor(item.color);
    items.push_back(
        fb::CreateFilterSpec(o_builder, item.filter.id,
                             static_cast<fb::FilterKind>(item.filter.kind),
                             item.filter.enabled, name, when, pointer(color),
                             static_cast<fb::UserColorStyle>(item.style)));
  }
  const auto list = o_builder.CreateVector(items);
  const auto quick = predicate(o_builder, state.quick);
  const auto* const refused = std::get_if<FiltersRejected>(&state.phase);
  Offset<fb::FilterProblem> rejected;
  if (refused != nullptr) {
    rejected = filterProblem(o_builder, refused->error);
  }
  Offset<fb::FilterProblem> colorError;
  if (state.colorError) {
    colorError = filterProblem(o_builder, *state.colorError);
  }
  const std::array<const std::optional<TextMatch>*, QUICK_FIELD_MAX> typed = {
      &state.quick.pid, &state.quick.tid, &state.quick.tag,
      &state.quick.message};
  std::vector<Offset<fb::SuggestionList>> lists;
  for (size_t field = 0U; field < typed.size(); ++field) {
    const std::optional<TextMatch>& entered = *typed[field];
    const std::string_view query = entered.has_value()
                                       ? std::string_view(entered->pattern)
                                       : std::string_view();
    const auto matches = suggestions(o_builder, state.recent[field], query);
    lists.push_back(fb::CreateSuggestionList(o_builder, matches));
  }
  const auto perField = o_builder.CreateVector(lists);
  const auto matchCase = o_builder.CreateVector(std::vector<uint8_t>(
      state.quickMatchCase.begin(), state.quickMatchCase.end()));
  return fb::CreateFiltersSection(
      o_builder, list, quick, FilterChanges::isSet(state.quick),
      refused != nullptr && !refused->error.filterId,
      std::holds_alternative<FiltersApplying>(state.phase), rejected,
      colorError, FilterChanges::listNeedsReading(state), perField, matchCase);
}

Offset<fb::Cell> cell(Builder& o_builder, const Row& i_row,
                      const LogColumn i_column,
                      const Highlighter& i_highlighter,
                      std::vector<ui::TextSpan>& o_spans) {
  const std::optional<TextRange> range = RowCells::range(i_row, i_column);
  if (!range || range->length == 0U) {
    return {};
  }
  const Bytes content = bytes(o_builder, RowText::of(i_row, *range));
  i_highlighter.find(i_row, i_column, o_spans);
  std::vector<fb::Span> spans;
  spans.reserve(o_spans.size());
  for (const ui::TextSpan& span : o_spans) {
    spans.emplace_back(span.offset, span.length);
  }
  return fb::CreateCell(o_builder, content,
                        o_builder.CreateVectorOfStructs(spans));
}

// What a right-click menu about the selection offers.
Offset<fb::RowMenu> rowMenu(Builder& o_builder, const RowListState& i_list,
                            const BookmarksState& i_bookmarks) {
  if (!i_list.selection) {
    return {};
  }
  const ui::TableSelection& selection = *i_list.selection;
  const uint64_t count = ui::TableSelect::count(selection);
  flatbuffers::Optional<fb::BookmarkChoice> bookmark = flatbuffers::nullopt;
  if (count == 1U) {
    const uint64_t row = ui::TableSelect::ranges(selection).front().first;
    bookmark = static_cast<fb::BookmarkChoice>(
        BookmarkList::choiceFor(i_bookmarks, RowList::at(i_list, row)));
  }
  return fb::CreateRowMenu(o_builder, count, SelectedLines::MOST, bookmark);
}

// What a table of rows is drawn from.
struct Table {
  const RowListState& list;
  const std::vector<FilterItem>& filters;
  const BookmarksState& bookmarks;
  const TableControl& control;
  const Highlighter& highlighter;
};

Offset<fb::RowsView> rowsView(Builder& o_builder, const Table& i_table) {
  const RowListState& list = i_table.list;
  std::vector<Offset<fb::Row>> rows;
  rows.reserve(list.held.size());
  std::vector<ui::TextSpan> spans;
  for (size_t index = 0U; index < list.held.size(); ++index) {
    const Row& row = list.held[index];
    const auto of = [&](const LogColumn i_column) {
      return cell(o_builder, row, i_column, i_table.highlighter, spans);
    };
    const auto time = of(LOG_COLUMN_TIME);
    const auto pid = of(LOG_COLUMN_PID);
    const auto tid = of(LOG_COLUMN_TID);
    const auto level = of(LOG_COLUMN_LEVEL);
    const auto tag = of(LOG_COLUMN_TAG);
    const auto message = of(LOG_COLUMN_MESSAGE);
    const ui::RowStyle style =
        RowStyles::of(list, i_table.filters, list.firstHeld + index)
            .value_or(ui::RowStyle{});
    std::optional<ui::UserColor> lookColor;
    auto lookStyle = ui::USER_COLOR_STYLE_TEXT;
    if (style.look) {
      lookColor = style.look->color;
      lookStyle = style.look->style;
    }
    const std::optional<fb::UserColor> color = userColor(lookColor);
    rows.push_back(fb::CreateRow(
        o_builder, row.lineNumber + 1U, optional<uint8_t>(style.mark),
        style.dim, style.faint, time, pid, tid, level, tag, message,
        pointer(color), static_cast<fb::UserColorStyle>(lookStyle)));
  }
  const auto held = o_builder.CreateVector(rows);
  Offset<fb::Selection> selection;
  if (list.selection) {
    const ui::RowRange range = ui::TableSelect::run(*list.selection);
    std::vector<fb::Range> runs;
    for (const ui::RowRange& run : ui::TableSelect::ranges(*list.selection)) {
      runs.emplace_back(run.first, run.count);
    }
    selection = fb::CreateSelection(o_builder, range.first, range.count,
                                    list.selection->cursor,
                                    o_builder.CreateVectorOfStructs(runs));
  }
  Offset<fb::Thumb> thumb;
  if (const auto drawn = i_table.control.thumb(list)) {
    thumb = fb::CreateThumb(o_builder, drawn->top, drawn->height);
  }
  const auto menu = rowMenu(o_builder, list, i_table.bookmarks);
  return fb::CreateRowsView(o_builder, list.rowCount, list.scroll.position.row,
                            list.scroll.position.offset, list.scroll.following,
                            std::holds_alternative<RowsSeeking>(list.phase),
                            selection, thumb, list.firstHeld, held, menu);
}

Offset<fb::Detail> detail(Builder& o_builder, const AppState& i_state) {
  if (!i_state.log.detail) {
    return {};
  }
  const Row& row = i_state.log.detail->line;
  const std::span<const ports::FileRef> shown =
      ShownFiles::of(i_state.stream, i_state.files);
  String file;
  if (row.id.segment < shown.size()) {
    file = pathText(o_builder, shown[row.id.segment].path);
  }
  const auto time = bytes(o_builder, RowText::time(row));
  const auto level = bytes(o_builder, RowText::of(row, row.levelText));
  const auto pid = bytes(o_builder, RowText::of(row, row.pid));
  const auto tid = bytes(o_builder, RowText::of(row, row.tid));
  const auto tag = bytes(o_builder, RowText::of(row, row.tag));
  const auto message = bytes(o_builder, RowText::of(row, row.message));
  return fb::CreateDetail(o_builder, i_state.log.detail->row,
                          row.lineNumber + 1U, file, time, level, pid, tid, tag,
                          message);
}

Offset<fb::LogSection> logSection(Builder& o_builder, const AppState& i_state,
                                  const TableControl& i_control,
                                  Highlighter& o_highlighter) {
  o_highlighter.use(Highlighter::patternsOf(i_state.filters));
  const auto rows =
      rowsView(o_builder, {i_state.log.rows, i_state.filters.active,
                           i_state.bookmarks, i_control, o_highlighter});
  const auto line = detail(o_builder, i_state);
  Offset<fb::Building> building;
  if (i_state.log.building) {
    building = fb::CreateBuilding(o_builder, i_state.log.building->linesChecked,
                                  i_state.log.building->linesToCheck);
  }
  return fb::CreateLogSection(o_builder, rows, line, building,
                              static_cast<fb::Emptiness>(EmptyLog::of(
                                  i_state.files, i_state.stream, i_state.log)));
}

Offset<fb::SearchSection> searchSection(Builder& o_builder,
                                        const AppState& i_state,
                                        const TableControl& i_control,
                                        Highlighter& o_highlighter) {
  const SearchState& state = i_state.search;
  o_highlighter.use(Highlighter::patternsOf(state));
  const String pattern = text(o_builder, state.entered.pattern);
  String refusal;
  if (state.refusal) {
    refusal = text(o_builder, state.refusal->error.message);
  }
  fb::SearchPhaseKind phase = fb::SearchPhaseKind::Idle;
  String failure;
  if (std::holds_alternative<SearchStarting>(state.phase)) {
    phase = fb::SearchPhaseKind::Starting;
  } else if (std::holds_alternative<SearchRunning>(state.phase)) {
    phase = fb::SearchPhaseKind::Running;
  } else if (std::holds_alternative<SearchDone>(state.phase)) {
    phase = fb::SearchPhaseKind::Done;
  } else if (const auto* const stopped =
                 std::get_if<SearchStopped>(&state.phase)) {
    phase = fb::SearchPhaseKind::Stopped;
    failure = text(o_builder, stopped->error.message);
  }
  const auto problems = problemList(o_builder, state.problems);
  const auto rows =
      rowsView(o_builder, {state.results, i_state.filters.active,
                           i_state.bookmarks, i_control, o_highlighter});
  const auto matches =
      suggestions(o_builder, state.recent, state.entered.pattern);
  return fb::CreateSearchSection(
      o_builder, pattern, state.entered.ignoreCase, state.regex, refusal, phase,
      failure, state.rowsCovered, state.rowsSearched, problems, rows, matches);
}

Offset<fb::StreamSection> streamSection(Builder& o_builder,
                                        const AppState& i_state,
                                        const bool i_offered) {
  const StreamState& state = i_state.stream;
  std::vector<Offset<fb::Device>> devices;
  devices.reserve(state.devices.size());
  for (const ports::Device& device : state.devices) {
    const String serial = text(o_builder, device.serial);
    devices.push_back(fb::CreateDevice(
        o_builder, serial, static_cast<fb::DeviceStatus>(device.status)));
  }
  const auto list = o_builder.CreateVector(devices);
  String devicesError;
  if (state.devicesError) {
    devicesError = text(o_builder, state.devicesError->message);
  }
  String chosen;
  if (state.chosen) {
    chosen = text(o_builder, *state.chosen);
  }
  fb::StreamPhaseKind phase = fb::StreamPhaseKind::None;
  String failure;
  if (std::holds_alternative<StreamStarting>(state.phase)) {
    phase = fb::StreamPhaseKind::Starting;
  } else if (std::holds_alternative<StreamRunning>(state.phase)) {
    phase = fb::StreamPhaseKind::Running;
  } else if (const auto* const stopped =
                 std::get_if<StreamStopped>(&state.phase)) {
    phase = fb::StreamPhaseKind::Stopped;
    if (stopped->error) {
      failure = text(o_builder, stopped->error->message);
    }
  }
  String readError;
  if (state.readError) {
    readError = text(o_builder, state.readError->message);
  }
  const String serial = text(o_builder, state.serial);
  const String file = pathText(o_builder, state.file.path);
  const bool active = StreamUpdate::isActive(state);
  const bool canSave =
      active && !state.file.path.empty() && !SaveUpdate::isBusy(i_state.save) &&
      SaveUpdate::kindOf(i_state.save, ports::VOLUME_ID_CAPTURES) !=
          SAVE_KIND_NONE;
  return fb::CreateStreamSection(
      o_builder, i_offered, list, devicesError, chosen, phase, failure,
      readError, serial, file, state.lineCount, StreamUpdate::isShown(state),
      active, StreamUpdate::canStart(state), canSave);
}

Offset<fb::BookmarksSection> bookmarksSection(Builder& o_builder,
                                              const AppState& i_state) {
  std::vector<Offset<fb::Bookmark>> items;
  items.reserve(i_state.bookmarks.items.size());
  for (const Bookmark& bookmark : i_state.bookmarks.items) {
    const Row& line = bookmark.line;
    const auto tag = bytes(o_builder, RowText::of(line, line.tag));
    const auto message = bytes(o_builder, RowText::of(line, line.message));
    items.push_back(fb::CreateBookmark(o_builder, line.id.segment, line.id.line,
                                       line.lineNumber + 1U, tag, message,
                                       bookmark.hidden));
  }
  const auto list = o_builder.CreateVector(items);
  return fb::CreateBookmarksSection(o_builder, list,
                                    static_cast<uint32_t>(MOST_BOOKMARKS));
}

Offset<fb::NoticesSection> noticesSection(Builder& o_builder,
                                          const AppState& i_state) {
  fb::CopyNotice copy = fb::CopyNotice::None;
  uint64_t copied = 0U;
  bool cut = false;
  CopyAs as;
  uint64_t values = 0U;
  if (std::holds_alternative<CopyCollecting>(i_state.copy.phase)) {
    copy = fb::CopyNotice::Collecting;
  } else if (std::holds_alternative<CopyIncomplete>(i_state.copy.phase)) {
    copy = fb::CopyNotice::Incomplete;
  } else if (const auto* const done =
                 std::get_if<CopyDone>(&i_state.copy.phase)) {
    copy = fb::CopyNotice::Done;
    copied = done->lineCount;
    cut = done->cut;
    as = done->as;
    values = done->valueCount;
  }
  fb::SaveNotice save = fb::SaveNotice::None;
  uint64_t saved = 0U;
  String destination;
  String error;
  if (std::holds_alternative<SaveWriting>(i_state.save.phase)) {
    save = fb::SaveNotice::Writing;
  } else if (const auto* const done =
                 std::get_if<SaveSaved>(&i_state.save.phase)) {
    save = fb::SaveNotice::Saved;
    saved = done->bytes;
    destination = pathText(o_builder, done->destination);
  } else if (const auto* const failed =
                 std::get_if<SaveFailed>(&i_state.save.phase)) {
    save = fb::SaveNotice::Failed;
    error = text(o_builder, failed->error.message);
  }
  return fb::CreateNoticesSection(
      o_builder, copy, copied, cut, save, saved, destination, error,
      static_cast<fb::CopyField>(as.field), as.filter, values);
}

// The 40 user colors, from the palette alone.
Offset<fb::UserColorsSection> userColorsSection(Builder& o_builder) {
  std::vector<String> hues;
  hues.reserve(ui::USER_HUE_MAX);
  for (uint8_t hue = 0U; hue < ui::USER_HUE_MAX; ++hue) {
    hues.push_back(text(
        o_builder, ui::UserPalette::hueLabel(static_cast<ui::UserHue>(hue))));
  }
  std::vector<String> shades;
  shades.reserve(ui::USER_SHADE_MAX);
  for (uint8_t shade = 0U; shade < ui::USER_SHADE_MAX; ++shade) {
    shades.push_back(text(o_builder, ui::UserPalette::shadeLabel(
                                         static_cast<ui::UserShade>(shade))));
  }
  std::vector<fb::UserSwatch> swatches;
  for (uint8_t shade = 0U; shade < ui::USER_SHADE_MAX; ++shade) {
    for (uint8_t hue = 0U; hue < ui::USER_HUE_MAX; ++hue) {
      const ui::UserColor color{static_cast<ui::UserHue>(hue),
                                static_cast<ui::UserShade>(shade)};
      swatches.emplace_back(ui::UserPalette::rgb(color),
                            ui::UserPalette::ink(color));
    }
  }
  const auto hueList = o_builder.CreateVector(hues);
  const auto shadeList = o_builder.CreateVector(shades);
  const auto swatchList = o_builder.CreateVectorOfStructs(swatches);
  return fb::CreateUserColorsSection(o_builder, hueList, shadeList,
                                     ui::USER_SHADE_TRUE, swatchList);
}

}  // namespace

StateWriter::StateWriter(const bool i_offersStreams)
    : m_offersStreams(i_offersStreams) {}

std::vector<std::byte> StateWriter::write(
    const SectionKind i_kind, const AppState& i_state,
    const std::array<TableControl, PANEL_MAX>& i_tables) {
  Builder builder;
  fb::Section type = fb::Section::NONE;
  Offset<void> section;
  switch (i_kind) {
    case SECTION_KIND_FILES:
      type = fb::Section::FilesSection;
      section = files(builder, i_state).Union();
      break;
    case SECTION_KIND_FILTERS:
      type = fb::Section::FiltersSection;
      section = filters(builder, i_state).Union();
      break;
    case SECTION_KIND_LOG:
      type = fb::Section::LogSection;
      section = logSection(builder, i_state, i_tables[PANEL_LOG],
                           m_highlighters[PANEL_LOG])
                    .Union();
      break;
    case SECTION_KIND_SEARCH:
      type = fb::Section::SearchSection;
      section = searchSection(builder, i_state, i_tables[PANEL_SEARCH],
                              m_highlighters[PANEL_SEARCH])
                    .Union();
      break;
    case SECTION_KIND_STREAM:
      type = fb::Section::StreamSection;
      section = streamSection(builder, i_state, m_offersStreams).Union();
      break;
    case SECTION_KIND_BOOKMARKS:
      type = fb::Section::BookmarksSection;
      section = bookmarksSection(builder, i_state).Union();
      break;
    case SECTION_KIND_NOTICES:
      type = fb::Section::NoticesSection;
      section = noticesSection(builder, i_state).Union();
      break;
    case SECTION_KIND_USER_COLORS:
      type = fb::Section::UserColorsSection;
      section = userColorsSection(builder).Union();
      break;
    default:
      return {};
  }
  builder.Finish(fb::CreateState(builder, type, section), "IVVW");
  const auto written =
      std::as_bytes(std::span(builder.GetBufferPointer(), builder.GetSize()));
  return {written.begin(), written.end()};
}

}  // namespace iv::logcat
