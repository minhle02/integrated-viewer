#include "iv/logcat/wire/Wire.h"

#include <flatbuffers/flatbuffers.h>

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>

#include "logcat_generated.h"

namespace iv::logcat {
namespace {

using Builder = flatbuffers::FlatBufferBuilder;
template <typename T>
using Offset = flatbuffers::Offset<T>;

// The wire's own types, apart from the api's of the same names.
namespace fb = wire::fb;

// Optional fields are passed and given as they are.
static_assert(
    std::is_same_v<flatbuffers::Optional<uint32_t>, std::optional<uint32_t>>);

// The values of an api enum and of its wire enum are the same.
template <typename To, typename From>
To toWire(const From i_value) {
  return static_cast<To>(static_cast<uint8_t>(i_value));
}

std::vector<std::byte> finish(Builder& o_builder, const fb::Body i_type,
                              const Offset<void> i_body) {
  o_builder.Finish(fb::CreateMessage(o_builder, i_type, i_body),
                   fb::MessageIdentifier());
  const auto bytes = std::as_bytes(
      std::span(o_builder.GetBufferPointer(), o_builder.GetSize()));
  return {bytes.begin(), bytes.end()};
}

Offset<flatbuffers::String> text(Builder& o_builder,
                                 const std::string_view i_text) {
  return o_builder.CreateString(i_text.data(), i_text.size());
}

Offset<flatbuffers::String> pathText(Builder& o_builder,
                                     const std::filesystem::path& i_path) {
  const std::u8string utf8 = i_path.u8string();
  return o_builder.CreateString(reinterpret_cast<const char*>(utf8.data()),
                                utf8.size());
}

Offset<fb::FileRef> fileRef(Builder& o_builder, const ports::FileRef& i_file) {
  const auto path = pathText(o_builder, i_file.path);
  return fb::CreateFileRef(o_builder, toWire<fb::VolumeId>(i_file.volume),
                           path);
}

Offset<fb::Error> error(Builder& o_builder, const base::Error& i_error) {
  return fb::CreateError(o_builder, toWire<fb::ErrorCode>(i_error.code),
                         text(o_builder, i_error.message));
}

Offset<fb::Error> error(Builder& o_builder,
                        const std::optional<base::Error>& i_error) {
  return i_error ? error(o_builder, *i_error) : Offset<fb::Error>();
}

// Requests.

Offset<fb::TextMatch> textMatch(Builder& o_builder,
                                const std::optional<TextMatch>& i_match) {
  if (!i_match) {
    return {};
  }
  return fb::CreateTextMatch(o_builder, text(o_builder, i_match->pattern),
                             i_match->ignoreCase);
}

Offset<fb::Filter> filter(Builder& o_builder, const Filter& i_filter) {
  const Predicate& when = i_filter.when;
  const auto predicate = fb::CreatePredicate(
      o_builder, when.levels, textMatch(o_builder, when.pid),
      textMatch(o_builder, when.tid), textMatch(o_builder, when.tag),
      textMatch(o_builder, when.message), textMatch(o_builder, when.line));
  return fb::CreateFilter(o_builder, i_filter.id,
                          toWire<fb::FilterKind>(i_filter.kind),
                          i_filter.enabled, predicate);
}

struct RequestEncoder {
  Builder& builder;

  std::pair<fb::Request, Offset<void>> operator()(const OpenFiles& i_open) {
    std::vector<Offset<fb::FileRef>> files;
    files.reserve(i_open.files.size());
    for (const ports::FileRef& file : i_open.files) {
      files.push_back(fileRef(builder, file));
    }
    return {fb::Request::OpenFiles,
            fb::CreateOpenFiles(builder, builder.CreateVector(files)).Union()};
  }

  std::pair<fb::Request, Offset<void>> operator()(const FetchRows& i_fetch) {
    std::optional<fb::LineId> line;
    uint64_t row = 0U;
    if (const auto* const id = std::get_if<LineId>(&i_fetch.start)) {
      line = fb::LineId(id->segment, id->line);
    } else {
      row = std::get<uint64_t>(i_fetch.start);
    }
    return {fb::Request::FetchRows,
            fb::CreateFetchRows(builder, row, line ? &*line : nullptr,
                                i_fetch.count, i_fetch.ticket,
                                toWire<fb::Panel>(i_fetch.panel))
                .Union()};
  }

  std::pair<fb::Request, Offset<void>> operator()(const CloseSession&) {
    return {fb::Request::CloseSession, fb::CreateCloseSession(builder).Union()};
  }

  std::pair<fb::Request, Offset<void>> operator()(const SetLayer& i_set) {
    std::vector<Offset<fb::Filter>> filters;
    filters.reserve(i_set.filters.size());
    for (const Filter& each : i_set.filters) {
      filters.push_back(filter(builder, each));
    }
    return {fb::Request::SetLayer,
            fb::CreateSetLayer(builder, toWire<fb::Layer>(i_set.layer),
                               builder.CreateVector(filters),
                               toWire<fb::LayerExtent>(i_set.extent))
                .Union()};
  }

  std::pair<fb::Request, Offset<void>> operator()(const FetchCopy& i_copy) {
    std::vector<fb::RowSpan> spans;
    spans.reserve(i_copy.spans.size());
    for (const RowSpan& span : i_copy.spans) {
      spans.emplace_back(span.first, span.count);
    }
    return {
        fb::Request::FetchCopy,
        fb::CreateFetchCopy(builder, toWire<fb::Panel>(i_copy.from),
                            builder.CreateVectorOfStructs(spans), i_copy.ticket)
            .Union()};
  }

  std::pair<fb::Request, Offset<void>> operator()(const StartStream& i_start) {
    return {
        fb::Request::StartStream,
        fb::CreateStartStream(builder, text(builder, i_start.serial)).Union()};
  }

  std::pair<fb::Request, Offset<void>> operator()(const StopStream&) {
    return {fb::Request::StopStream, fb::CreateStopStream(builder).Union()};
  }

  std::pair<fb::Request, Offset<void>> operator()(const RetryDevices&) {
    return {fb::Request::RetryDevices, fb::CreateRetryDevices(builder).Union()};
  }
};

// Events.

fb::TextRange range(const TextRange& i_range) {
  return {i_range.offset, i_range.length};
}

Offset<flatbuffers::Vector<Offset<fb::Row>>> rows(
    Builder& o_builder, const std::vector<Row>& i_rows) {
  std::vector<Offset<fb::Row>> rows;
  rows.reserve(i_rows.size());
  for (const Row& row : i_rows) {
    const fb::LineId id(row.id.segment, row.id.line);
    const fb::RowRanges ranges(
        range(row.date), range(row.clockTime), range(row.pid), range(row.tid),
        range(row.levelText), range(row.tag), range(row.message));
    rows.push_back(fb::CreateRow(o_builder, &id, text(o_builder, row.line),
                                 &ranges, toWire<fb::LogLevel>(row.level),
                                 row.lineNumber));
  }
  return o_builder.CreateVector(rows);
}

struct EventEncoder {
  Builder& builder;

  std::pair<fb::Event, Offset<void>> operator()(const LoadProgress& i_event) {
    return {fb::Event::LoadProgress,
            fb::CreateLoadProgress(builder, i_event.run, i_event.fileIndex,
                                   i_event.fileCount, i_event.fileBytesDone,
                                   i_event.fileSize, i_event.lineCount)
                .Union()};
  }

  std::pair<fb::Event, Offset<void>> operator()(const PanelProgress& i_event) {
    return {fb::Event::PanelProgress,
            fb::CreatePanelProgress(builder, i_event.run,
                                    toWire<fb::Panel>(i_event.panel),
                                    i_event.view, i_event.rowCount,
                                    i_event.linesChecked, i_event.linesToCheck)
                .Union()};
  }

  std::pair<fb::Event, Offset<void>> operator()(const PanelFinished& i_event) {
    return {
        fb::Event::PanelFinished,
        fb::CreatePanelFinished(builder, i_event.run,
                                toWire<fb::Panel>(i_event.panel), i_event.view)
            .Union()};
  }

  std::pair<fb::Event, Offset<void>> operator()(const PanelError& i_event) {
    const auto fault = error(builder, i_event.error);
    return {fb::Event::PanelError,
            fb::CreatePanelError(builder, i_event.run,
                                 toWire<fb::Panel>(i_event.panel), i_event.view,
                                 i_event.fileIndex, fault)
                .Union()};
  }

  std::pair<fb::Event, Offset<void>> operator()(const RowsReady& i_event) {
    const auto each = rows(builder, i_event.rows);
    return {fb::Event::RowsReady,
            fb::CreateRowsReady(builder, i_event.run,
                                toWire<fb::Panel>(i_event.panel), i_event.view,
                                i_event.firstRow, i_event.rowCount,
                                i_event.anchorRow, each, i_event.ticket)
                .Union()};
  }

  std::pair<fb::Event, Offset<void>> operator()(const LoadFinished& i_event) {
    return {fb::Event::LoadFinished,
            fb::CreateLoadFinished(builder, i_event.run).Union()};
  }

  std::pair<fb::Event, Offset<void>> operator()(const EngineError& i_event) {
    const auto fault = error(builder, i_event.error);
    return {
        fb::Event::EngineError,
        fb::CreateEngineError(builder, i_event.run, i_event.fileIndex, fault)
            .Union()};
  }

  std::pair<fb::Event, Offset<void>> operator()(const CopyReady& i_event) {
    const auto each = rows(builder, i_event.rows);
    return {fb::Event::CopyReady,
            fb::CreateCopyReady(builder, i_event.run, i_event.ticket, each)
                .Union()};
  }

  std::pair<fb::Event, Offset<void>> operator()(const DeviceList& i_event) {
    std::vector<Offset<fb::Device>> devices;
    devices.reserve(i_event.devices.size());
    for (const ports::Device& device : i_event.devices) {
      devices.push_back(
          fb::CreateDevice(builder, text(builder, device.serial),
                           toWire<fb::DeviceStatus>(device.status)));
    }
    const auto all = builder.CreateVector(devices);
    return {fb::Event::DeviceList,
            fb::CreateDeviceList(builder, all, error(builder, i_event.error))
                .Union()};
  }

  std::pair<fb::Event, Offset<void>> operator()(const StreamChanged& i_event) {
    const auto fault = error(builder, i_event.error);
    const auto file = fileRef(builder, i_event.file);
    return {fb::Event::StreamChanged,
            fb::CreateStreamChanged(builder, i_event.run,
                                    toWire<fb::StreamStatus>(i_event.status),
                                    fault, file)
                .Union()};
  }

  std::pair<fb::Event, Offset<void>> operator()(const CacheChecking& i_event) {
    return {fb::Event::CacheChecking,
            fb::CreateCacheChecking(builder, i_event.run, i_event.fileIndex,
                                    i_event.fileCount)
                .Union()};
  }

  std::pair<fb::Event, Offset<void>> operator()(const CacheChecked& i_event) {
    std::vector<fb::CacheState> files;
    files.reserve(i_event.files.size());
    for (const CacheState state : i_event.files) {
      files.push_back(toWire<fb::CacheState>(state));
    }
    return {fb::Event::CacheChecked,
            fb::CreateCacheChecked(builder, i_event.run,
                                   builder.CreateVector(files))
                .Union()};
  }
};

// Decoding. A Reader takes the values of a message apart, and keeps the first
// thing it finds wrong. What it gives after that does not matter: the caller
// sees the error.
class Reader {
 public:
  bool failed() const { return m_error.has_value(); }
  base::Error error() const { return m_error.value_or(base::Error{}); }

  void fail(std::string i_message) {
    if (!m_error) {
      m_error = base::Error{base::ERROR_CODE_INVALID_ARGUMENT,
                            "not a message: " + std::move(i_message)};
    }
  }

  // An api enum from a wire value, which must be below i_max.
  template <typename Api, typename From>
  Api value(const From i_wire, const Api i_max, const char* const i_what) {
    const auto raw = static_cast<uint8_t>(i_wire);
    if (raw >= static_cast<uint8_t>(i_max)) {
      fail(std::string("no such ") + i_what);
      return Api{};
    }
    return static_cast<Api>(raw);
  }

  static std::string text(const flatbuffers::String* const i_text) {
    return i_text == nullptr ? std::string() : i_text->str();
  }

  static std::filesystem::path path(const flatbuffers::String* const i_text) {
    if (i_text == nullptr) {
      return {};
    }
    const std::u8string utf8(reinterpret_cast<const char8_t*>(i_text->data()),
                             i_text->size());
    return {utf8};
  }

  ports::FileRef file(const fb::FileRef* const i_file) {
    if (i_file == nullptr) {
      fail("a file without its fields");
      return {};
    }
    return {value(i_file->volume(), ports::VOLUME_ID_MAX, "volume"),
            path(i_file->path())};
  }

  base::Error error(const fb::Error* const i_error) {
    if (i_error == nullptr) {
      fail("an error without its fields");
      return {};
    }
    return {value(i_error->code(), base::ERROR_CODE_MAX, "error code"),
            text(i_error->message())};
  }

  std::optional<base::Error> optionalError(const fb::Error* const i_error) {
    if (i_error == nullptr) {
      return std::nullopt;
    }
    return error(i_error);
  }

  static std::optional<TextMatch> textMatch(
      const fb::TextMatch* const i_match) {
    if (i_match == nullptr) {
      return std::nullopt;
    }
    return TextMatch{text(i_match->pattern()), i_match->ignore_case()};
  }

  Filter filter(const fb::Filter& i_filter) {
    Filter filter{i_filter.id(),
                  value(i_filter.kind(), FILTER_KIND_MAX, "filter kind"),
                  i_filter.enabled(),
                  {}};
    if (const fb::Predicate* const when = i_filter.when()) {
      filter.when = Predicate{when->levels(),
                              textMatch(when->pid()),
                              textMatch(when->tid()),
                              textMatch(when->tag()),
                              textMatch(when->message()),
                              textMatch(when->line())};
    }
    return filter;
  }

  Request request(const fb::RequestBody& i_body) {
    switch (i_body.request_type()) {
      case fb::Request::OpenFiles: {
        OpenFiles open;
        if (const auto* const files = i_body.request_as_OpenFiles()->files()) {
          for (const fb::FileRef* const each : *files) {
            open.files.push_back(file(each));
          }
        }
        return open;
      }
      case fb::Request::FetchRows: {
        const fb::FetchRows& fetch = *i_body.request_as_FetchRows();
        FetchRows rows{fetch.start_row(), fetch.count(), fetch.ticket(),
                       value(fetch.panel(), PANEL_MAX, "panel")};
        if (const fb::LineId* const line = fetch.start_line()) {
          rows.start = LineId{line->segment(), line->line()};
        }
        return rows;
      }
      case fb::Request::CloseSession:
        return CloseSession{};
      case fb::Request::SetLayer: {
        const fb::SetLayer& set = *i_body.request_as_SetLayer();
        SetLayer layer{value(set.layer(), LAYER_MAX, "layer"),
                       {},
                       value(set.extent(), LAYER_EXTENT_MAX, "layer extent")};
        if (const auto* const filters = set.filters()) {
          for (const fb::Filter* const each : *filters) {
            layer.filters.push_back(filter(*each));
          }
        }
        return layer;
      }
      case fb::Request::FetchCopy: {
        const fb::FetchCopy& fetch = *i_body.request_as_FetchCopy();
        FetchCopy copy{
            value(fetch.from(), PANEL_MAX, "panel"), {}, fetch.ticket()};
        if (const auto* const spans = fetch.spans()) {
          for (const fb::RowSpan* const span : *spans) {
            copy.spans.push_back(RowSpan{span->first(), span->count()});
          }
        }
        return copy;
      }
      case fb::Request::StartStream:
        return StartStream{text(i_body.request_as_StartStream()->serial())};
      case fb::Request::StopStream:
        return StopStream{};
      case fb::Request::RetryDevices:
        return RetryDevices{};
      case fb::Request::NONE:
        break;
    }
    fail("a request of a kind this engine does not know");
    return CloseSession{};
  }

  TextRange range(const fb::TextRange& i_range) {
    return {i_range.offset(), i_range.length()};
  }

  std::vector<Row> rows(
      const flatbuffers::Vector<Offset<fb::Row>>* const i_rows) {
    std::vector<Row> rows;
    if (i_rows == nullptr) {
      return rows;
    }
    rows.reserve(i_rows->size());
    for (const fb::Row* const each : *i_rows) {
      Row row;
      if (const fb::LineId* const id = each->id()) {
        row.id = LineId{id->segment(), id->line()};
      }
      row.line = text(each->line());
      if (const fb::RowRanges* const ranges = each->ranges()) {
        row.date = range(ranges->date());
        row.clockTime = range(ranges->clock_time());
        row.pid = range(ranges->pid());
        row.tid = range(ranges->tid());
        row.levelText = range(ranges->level_text());
        row.tag = range(ranges->tag());
        row.message = range(ranges->message());
      }
      row.level = value(each->level(), LOG_LEVEL_MAX, "level");
      row.lineNumber = each->line_number();
      rows.push_back(std::move(row));
    }
    return rows;
  }

  Event event(const fb::EventItem& i_item) {
    switch (i_item.event_type()) {
      case fb::Event::LoadProgress: {
        const fb::LoadProgress& event = *i_item.event_as_LoadProgress();
        return LoadProgress{event.run(),        event.file_index(),
                            event.file_count(), event.file_bytes_done(),
                            event.file_size(),  event.line_count()};
      }
      case fb::Event::PanelProgress: {
        const fb::PanelProgress& event = *i_item.event_as_PanelProgress();
        return PanelProgress{
            event.run(),           value(event.panel(), PANEL_MAX, "panel"),
            event.view(),          event.row_count(),
            event.lines_checked(), event.lines_to_check()};
      }
      case fb::Event::PanelFinished: {
        const fb::PanelFinished& event = *i_item.event_as_PanelFinished();
        return PanelFinished{event.run(),
                             value(event.panel(), PANEL_MAX, "panel"),
                             event.view()};
      }
      case fb::Event::PanelError: {
        const fb::PanelError& event = *i_item.event_as_PanelError();
        return PanelError{event.run(), value(event.panel(), PANEL_MAX, "panel"),
                          event.view(), event.file_index(),
                          error(event.error())};
      }
      case fb::Event::RowsReady: {
        const fb::RowsReady& event = *i_item.event_as_RowsReady();
        return RowsReady{
            event.run(),        value(event.panel(), PANEL_MAX, "panel"),
            event.view(),       event.first_row(),
            event.row_count(),  event.anchor_row(),
            rows(event.rows()), event.ticket()};
      }
      case fb::Event::LoadFinished:
        return LoadFinished{i_item.event_as_LoadFinished()->run()};
      case fb::Event::EngineError: {
        const fb::EngineError& event = *i_item.event_as_EngineError();
        return EngineError{event.run(), event.file_index(),
                           error(event.error())};
      }
      case fb::Event::CopyReady: {
        const fb::CopyReady& event = *i_item.event_as_CopyReady();
        return CopyReady{event.run(), event.ticket(), rows(event.rows())};
      }
      case fb::Event::DeviceList: {
        const fb::DeviceList& event = *i_item.event_as_DeviceList();
        DeviceList list{{}, optionalError(event.error())};
        if (const auto* const devices = event.devices()) {
          for (const fb::Device* const device : *devices) {
            list.devices.push_back(
                ports::Device{text(device->serial()),
                              value(device->status(), ports::DEVICE_STATUS_MAX,
                                    "device status")});
          }
        }
        return list;
      }
      case fb::Event::StreamChanged: {
        const fb::StreamChanged& event = *i_item.event_as_StreamChanged();
        return StreamChanged{
            event.run(),
            value(event.status(), STREAM_STATUS_MAX, "stream status"),
            optionalError(event.error()), file(event.file())};
      }
      case fb::Event::CacheChecking: {
        const fb::CacheChecking& event = *i_item.event_as_CacheChecking();
        return CacheChecking{event.run(), event.file_index(),
                             event.file_count()};
      }
      case fb::Event::CacheChecked: {
        const fb::CacheChecked& event = *i_item.event_as_CacheChecked();
        CacheChecked checked{event.run(), {}};
        if (const auto* const files = event.files()) {
          for (const auto state : *files) {
            checked.files.push_back(value(static_cast<fb::CacheState>(state),
                                          CACHE_STATE_MAX, "cache state"));
          }
        }
        return checked;
      }
      case fb::Event::NONE:
        break;
    }
    fail("an event of a kind this app does not know");
    return LoadFinished{};
  }

 private:
  std::optional<base::Error> m_error;
};

// The message the bytes hold, if they hold one whose body is of this kind.
std::expected<const fb::Message*, base::Error> messageOf(
    const std::span<const std::byte> i_bytes, const fb::Body i_kind) {
  const auto* const data = reinterpret_cast<const uint8_t*>(i_bytes.data());
  flatbuffers::Verifier verifier(data, i_bytes.size());
  if (!fb::VerifyMessageBuffer(verifier)) {
    return std::unexpected(base::Error{base::ERROR_CODE_INVALID_ARGUMENT,
                                       "not a message of this engine"});
  }
  const auto* const message = flatbuffers::GetRoot<fb::Message>(data);
  if (message->body_type() != i_kind) {
    return std::unexpected(base::Error{base::ERROR_CODE_INVALID_ARGUMENT,
                                       "not a message of the kind expected"});
  }
  return message;
}

}  // namespace

std::vector<std::byte> Wire::encode(const Request& i_request) {
  Builder builder;
  const auto [type, request] = std::visit(RequestEncoder{builder}, i_request);
  return finish(builder, fb::Body::RequestBody,
                fb::CreateRequestBody(builder, type, request).Union());
}

std::expected<Request, base::Error> Wire::decodeRequest(
    const std::span<const std::byte> i_bytes) {
  const auto message = messageOf(i_bytes, fb::Body::RequestBody);
  if (!message) {
    return std::unexpected(message.error());
  }
  Reader reader;
  Request request = reader.request(*(*message)->body_as_RequestBody());
  if (reader.failed()) {
    return std::unexpected(reader.error());
  }
  return request;
}

std::vector<std::byte> Wire::encode(const std::span<const Event> i_events) {
  Builder builder;
  std::vector<Offset<fb::EventItem>> items;
  items.reserve(i_events.size());
  for (const Event& event : i_events) {
    const auto [type, body] = std::visit(EventEncoder{builder}, event);
    items.push_back(fb::CreateEventItem(builder, type, body));
  }
  const auto batch = fb::CreateEventBatch(builder, builder.CreateVector(items));
  return finish(builder, fb::Body::EventBatch, batch.Union());
}

std::expected<std::vector<Event>, base::Error> Wire::decodeEvents(
    const std::span<const std::byte> i_bytes) {
  const auto message = messageOf(i_bytes, fb::Body::EventBatch);
  if (!message) {
    return std::unexpected(message.error());
  }
  std::vector<Event> events;
  Reader reader;
  if (const auto* const items = (*message)->body_as_EventBatch()->events()) {
    events.reserve(items->size());
    for (const fb::EventItem* const item : *items) {
      events.push_back(reader.event(*item));
    }
  }
  if (reader.failed()) {
    return std::unexpected(reader.error());
  }
  return events;
}

std::vector<std::byte> Wire::encode(const RequestError& i_error) {
  Builder builder;
  const auto fault = error(builder, i_error.error);
  return finish(
      builder, fb::Body::RequestErrorBody,
      fb::CreateRequestErrorBody(builder, i_error.filterId, fault).Union());
}

std::expected<RequestError, base::Error> Wire::decodeRequestError(
    const std::span<const std::byte> i_bytes) {
  const auto message = messageOf(i_bytes, fb::Body::RequestErrorBody);
  if (!message) {
    return std::unexpected(message.error());
  }
  const fb::RequestErrorBody& body = *(*message)->body_as_RequestErrorBody();
  Reader reader;
  RequestError rejected{body.filter_id(), reader.error(body.error())};
  if (reader.failed()) {
    return std::unexpected(reader.error());
  }
  return rejected;
}

}  // namespace iv::logcat
