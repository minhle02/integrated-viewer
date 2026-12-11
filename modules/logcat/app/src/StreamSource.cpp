#include "iv/logcat/app/StreamSource.h"

#include <utility>
#include <variant>

#include "iv/mvu/Overloaded.h"

namespace iv::logcat {

StreamSource::StreamSource(Streamer& i_streamer) : m_streamer(i_streamer) {}

void StreamSource::poll(const mvu::Dispatch<AppMsg>& i_dispatch) {
  for (StreamEvent& event : m_streamer.drain()) {
    std::visit(
        mvu::Overloaded{
            [&i_dispatch](DeviceList& i_list) {
              i_dispatch.send(ToStream{DevicesListed{std::move(i_list)}});
            },
            [&i_dispatch](StreamChanged& i_change) {
              i_dispatch.send(ToStream{StreamReported{std::move(i_change)}});
            },
        },
        event);
  }
}

}  // namespace iv::logcat
