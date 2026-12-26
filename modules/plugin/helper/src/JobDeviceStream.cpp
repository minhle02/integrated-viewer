#include "iv/plugin/helper/JobDeviceStream.h"

#include <utility>

namespace iv::plugin {
namespace {

namespace jobs = adbdevicejobs;

jobs::StreamOutput outputOf(const StreamChannel i_channel) {
  return i_channel == STREAM_CHANNEL_STDERR ? jobs::STREAM_OUTPUT_STDERR
                                            : jobs::STREAM_OUTPUT_STDOUT;
}

}  // namespace

JobDeviceStream::JobDeviceStream(std::shared_ptr<jobs::JobStream> i_stream)
    : m_stream(std::move(i_stream)) {}

JobDeviceStream::~JobDeviceStream() { m_stream->close(); }

StreamPhase JobDeviceStream::phase() const {
  switch (m_stream->state()) {
    case jobs::STREAM_STATE_OPENING:
      return STREAM_PHASE_OPENING;
    case jobs::STREAM_STATE_OPEN:
      return STREAM_PHASE_OPEN;
    case jobs::STREAM_STATE_ENDED:
    case jobs::STREAM_STATE_MAX:
      break;
  }
  return STREAM_PHASE_ENDED;
}

StreamError JobDeviceStream::error() const {
  switch (m_stream->fault()) {
    case jobs::STREAM_FAULT_NONE:
      return STREAM_ERROR_NONE;
    case jobs::STREAM_FAULT_NO_DEVICE:
      return STREAM_ERROR_NO_DEVICE;
    case jobs::STREAM_FAULT_FAILED:
    case jobs::STREAM_FAULT_MAX:
      break;
  }
  return STREAM_ERROR_FAILED;
}

std::string JobDeviceStream::message() const { return m_stream->message(); }

std::optional<int32_t> JobDeviceStream::exitCode() const {
  return m_stream->exitCode();
}

size_t JobDeviceStream::waiting(const StreamChannel i_channel) const {
  return m_stream->waiting(outputOf(i_channel));
}

bool JobDeviceStream::drained(const StreamChannel i_channel) const {
  return m_stream->drained(outputOf(i_channel));
}

std::string JobDeviceStream::take(const StreamChannel i_channel,
                                  const size_t i_most) {
  return m_stream->take(outputOf(i_channel), i_most);
}

bool JobDeviceStream::hasLine(const StreamChannel i_channel) const {
  return m_stream->hasLine(outputOf(i_channel));
}

std::optional<std::string> JobDeviceStream::takeLine(
    const StreamChannel i_channel) {
  return m_stream->takeLine(outputOf(i_channel));
}

bool JobDeviceStream::canWrite() const { return m_stream->canSend(); }

void JobDeviceStream::write(const std::string_view i_bytes) {
  m_stream->send(i_bytes);
}

void JobDeviceStream::closeInput() { m_stream->closeInput(); }

void JobDeviceStream::close() { m_stream->close(); }

}  // namespace iv::plugin
