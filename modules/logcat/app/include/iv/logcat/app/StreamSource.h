#pragma once

#include "iv/logcat/api/Streamer.h"
#include "iv/logcat/app/AppMsg.h"
#include "iv/mvu/Dispatch.h"
#include "iv/mvu/Source.h"

namespace iv::logcat {

// Brings the devices, and how a stream is doing, to the app.
class StreamSource final : public mvu::Source<AppMsg> {
 public:
  // i_streamer must outlive this object.
  explicit StreamSource(Streamer& i_streamer);

  void poll(const mvu::Dispatch<AppMsg>& i_dispatch) override;

 private:
  Streamer& m_streamer;
};

}  // namespace iv::logcat
