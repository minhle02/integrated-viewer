#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "iv/adbdevicejobs/JobStream.h"
#include "iv/plugin/core/DeviceStream.h"

namespace iv::plugin {

// A JobStream as the plugins see it: a stream of the device, or a helper. The
// stream ends when this object goes, as Lua no longer holds it.
class JobDeviceStream final : public DeviceStream {
 public:
  explicit JobDeviceStream(std::shared_ptr<adbdevicejobs::JobStream> i_stream);
  ~JobDeviceStream() override;
  JobDeviceStream(const JobDeviceStream&) = delete;
  JobDeviceStream& operator=(const JobDeviceStream&) = delete;

  StreamPhase phase() const override;
  StreamError error() const override;
  std::string message() const override;
  std::optional<int32_t> exitCode() const override;
  size_t waiting(StreamChannel i_channel) const override;
  bool drained(StreamChannel i_channel) const override;
  std::string take(StreamChannel i_channel, size_t i_most) override;
  bool hasLine(StreamChannel i_channel) const override;
  std::optional<std::string> takeLine(StreamChannel i_channel) override;
  bool canWrite() const override;
  void write(std::string_view i_bytes) override;
  void closeInput() override;
  void close() override;

 private:
  std::shared_ptr<adbdevicejobs::JobStream> m_stream;
};

}  // namespace iv::plugin
