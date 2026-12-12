#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <memory>
#include <string>
#include <vector>

#include "FakePipes.h"
#include "iv/base/Log.h"
#include "iv/host/FrameLogHandler.h"
#include "iv/host/FrameReader.h"

namespace iv::host {
namespace {

void ignore(const base::Error&) {}

// The records that were sent, after the writer has written them.
std::vector<LogRecord> recordsOf(MemoryPipeOut& i_out) {
  FrameReader reader;
  REQUIRE(reader.feed(i_out.bytes()).has_value());
  std::vector<LogRecord> records;
  while (const auto frame = reader.next()) {
    REQUIRE(frame->kind == FRAME_KIND_LOG_MESSAGE);
    records.push_back(LogWire::decode(frame->payload).value_or(LogRecord{}));
  }
  return records;
}

}  // namespace

TEST_CASE("FrameLogHandler: a message goes out as a record, by its level",
          "[host][log]") {
  MemoryPipeOut out;
  const auto writer = std::make_shared<FrameWriter>(out, ignore);
  const auto before = std::chrono::duration_cast<std::chrono::milliseconds>(
                          std::chrono::system_clock::now().time_since_epoch())
                          .count();
  {
    FrameLogHandler handler(writer, IV_LOG_LEVEL_WARNING);
    handler.error("an error");
    handler.warning("a warning");
    handler.info("not sent");
    handler.debug("not sent");
    handler.verbose("not sent");
  }
  writer->finish();

  const auto records = recordsOf(out);
  REQUIRE(records.size() == 2U);
  CHECK(records[0].severity == IV_LOG_LEVEL_ERROR);
  CHECK(records[0].text == "an error");
  CHECK(records[1].severity == IV_LOG_LEVEL_WARNING);
  CHECK(records[1].text == "a warning");
  CHECK(static_cast<int64_t>(records[0].timeMs) >= before);
}

TEST_CASE("FrameLogHandler: every severity has its own value", "[host][log]") {
  MemoryPipeOut out;
  const auto writer = std::make_shared<FrameWriter>(out, ignore);
  FrameLogHandler handler(writer, IV_LOG_LEVEL_VERBOSE);
  handler.error("e");
  handler.warning("w");
  handler.info("i");
  handler.debug("d");
  handler.verbose("v");
  writer->finish();

  const auto records = recordsOf(out);
  REQUIRE(records.size() == 5U);
  CHECK(records[0].severity == IV_LOG_LEVEL_ERROR);
  CHECK(records[1].severity == IV_LOG_LEVEL_WARNING);
  CHECK(records[2].severity == IV_LOG_LEVEL_INFO);
  CHECK(records[3].severity == IV_LOG_LEVEL_DEBUG);
  CHECK(records[4].severity == IV_LOG_LEVEL_VERBOSE);
}

TEST_CASE("FrameLogHandler: a log after the writer finished is dropped",
          "[host][log]") {
  MemoryPipeOut out;
  const auto writer = std::make_shared<FrameWriter>(out, ignore);
  FrameLogHandler handler(writer, IV_LOG_LEVEL_VERBOSE);
  writer->finish();
  handler.error("too late");
  CHECK(out.bytes().empty());
}

}  // namespace iv::host
