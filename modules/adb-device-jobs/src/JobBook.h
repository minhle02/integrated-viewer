#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "iv/adbdevicejobs/AdbDeviceJobsUpdate.h"
#include "iv/io/Effect.h"

namespace iv::adbdevicejobs {

using JobOuts = std::vector<AdbDeviceJobsUpdate::Out>;

// The numbers of the hub's channels and timers, and the outputs of its steps.
class JobBook {
 public:
  // Takes the numbers in a row for a piece of work, and gives the first.
  static uint32_t take(AdbDeviceJobsState& o_state, const JobTag& i_tag);
  // Gives the numbers back. Their channels and timers must be closed.
  static void give(AdbDeviceJobsState& o_state, uint32_t i_base);

  // Each puts its output in place, so that no variant is moved: GCC 14 warns
  // about the alternatives that a moved variant does not hold.
  template <class Effect>
  static void effect(JobOuts& o_out, Effect&& i_effect) {
    o_out.emplace_back(std::in_place_type<io::Effect>,
                       std::forward<Effect>(i_effect));
  }
  template <class News>
  static void tell(JobOuts& o_out, News&& i_news) {
    o_out.emplace_back(std::in_place_type<AdbDeviceJobsNews>,
                       std::forward<News>(i_news));
  }
  // Nothing for no bytes.
  static void send(JobOuts& o_out, uint32_t i_channel,
                   std::vector<std::byte> i_bytes);
  // Closes the channel and cancels the timer of a piece of work.
  static void endWork(JobOuts& o_out, uint32_t i_base);

  static void append(std::string& o_text, std::span<const std::byte> i_bytes);
  static std::vector<std::byte> bytesOf(const std::string& i_text);
};

}  // namespace iv::adbdevicejobs
