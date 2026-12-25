#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "iv/io/Effect.h"
#include "iv/scrcpy/api/MirrorEvent.h"
#include "iv/scrcpy/mirror/MirrorHubUpdate.h"

namespace iv::scrcpy {

using HubOuts = std::vector<MirrorHubUpdate::Out>;

// The numbers of the hub's channels and timers, and the outputs of its steps.
class HubBook {
 public:
  // The count of numbers that a piece of work of the part uses.
  static uint32_t countOf(HubPart i_part);
  // Takes the numbers in a row for a piece of work, and gives the first.
  static uint32_t take(MirrorHubState& o_state, const HubTag& i_tag);
  // Gives the numbers back. Their channels and timers must be closed.
  static void give(MirrorHubState& o_state, HubPart i_part, uint32_t i_base);

  static void effect(HubOuts& o_out, io::Effect i_effect);
  static void tell(HubOuts& o_out, MirrorHubNews i_news);
  static void event(HubOuts& o_out, uint32_t i_mirror, MirrorEvent i_event);
  // Nothing for no bytes.
  static void send(HubOuts& o_out, uint32_t i_channel,
                   std::vector<std::byte> i_bytes);
  // Closes the channel and cancels the timer of a piece of work.
  static void endWork(HubOuts& o_out, uint32_t i_base);

  static void append(std::string& o_text, std::span<const std::byte> i_bytes);
  static std::vector<std::byte> bytesOf(const std::string& i_text);
};

}  // namespace iv::scrcpy
