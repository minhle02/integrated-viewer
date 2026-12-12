#include "iv/host/LogWire.h"

#include <flatbuffers/flatbuffers.h>

#include "log_generated.h"

namespace iv::host {
std::vector<std::byte> LogWire::encode(const LogRecord& i_record) {
  flatbuffers::FlatBufferBuilder builder;
  const auto text =
      builder.CreateString(i_record.text.data(), i_record.text.size());
  builder.Finish(
      fb::CreateLogRecord(builder, static_cast<fb::Severity>(i_record.severity),
                          i_record.timeMs, text, i_record.dropped),
      fb::LogRecordIdentifier());
  const auto bytes =
      std::as_bytes(std::span(builder.GetBufferPointer(), builder.GetSize()));
  return {bytes.begin(), bytes.end()};
}

std::expected<LogRecord, base::Error> LogWire::decode(
    const std::span<const std::byte> i_bytes) {
  const auto* const data = reinterpret_cast<const uint8_t*>(i_bytes.data());
  flatbuffers::Verifier verifier(data, i_bytes.size());
  if (!fb::VerifyLogRecordBuffer(verifier)) {
    return std::unexpected(
        base::Error{base::ERROR_CODE_INVALID_ARGUMENT, "not a log record"});
  }
  const auto* const record = flatbuffers::GetRoot<fb::LogRecord>(data);
  if (record->severity() < fb::Severity::MIN ||
      record->severity() > fb::Severity::MAX ||
      record->severity() == fb::Severity::Unused) {
    return std::unexpected(base::Error{base::ERROR_CODE_INVALID_ARGUMENT,
                                       "a log record of a severity not known"});
  }
  return LogRecord{static_cast<uint8_t>(record->severity()), record->time_ms(),
                   record->text()->str(), record->dropped()};
}

}  // namespace iv::host
