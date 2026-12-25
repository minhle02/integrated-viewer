#include "HubBook.h"

#include <utility>

namespace iv::scrcpy {

uint32_t HubBook::countOf(const HubPart i_part) {
  return i_part == HUB_PART_RUN ? MirrorHubUpdate::RUN_NUMBERS
                                : MirrorHubUpdate::WORK_NUMBERS;
}

uint32_t HubBook::take(MirrorHubState& o_state, const HubTag& i_tag) {
  const uint32_t count = countOf(i_tag.part);
  const uint32_t base = o_state.nextNumber;
  o_state.nextNumber += count;
  for (uint32_t offset = 0U; offset < count; ++offset) {
    o_state.tags[base + offset] = i_tag;
  }
  return base;
}

void HubBook::give(MirrorHubState& o_state, const HubPart i_part,
                   const uint32_t i_base) {
  const uint32_t count = countOf(i_part);
  for (uint32_t offset = 0U; offset < count; ++offset) {
    o_state.tags.erase(i_base + offset);
  }
}

void HubBook::effect(HubOuts& o_out, io::Effect i_effect) {
  o_out.emplace_back(std::move(i_effect));
}

void HubBook::tell(HubOuts& o_out, MirrorHubNews i_news) {
  o_out.emplace_back(std::move(i_news));
}

void HubBook::event(HubOuts& o_out, const uint32_t i_mirror,
                    MirrorEvent i_event) {
  tell(o_out, HubEvent{i_mirror, std::move(i_event)});
}

void HubBook::send(HubOuts& o_out, const uint32_t i_channel,
                   std::vector<std::byte> i_bytes) {
  if (!i_bytes.empty()) {
    effect(o_out, io::Send{i_channel, std::move(i_bytes)});
  }
}

void HubBook::endWork(HubOuts& o_out, const uint32_t i_base) {
  effect(o_out, io::Close{i_base});
  effect(o_out, io::CancelTimer{i_base + 1U});
}

void HubBook::append(std::string& o_text,
                     const std::span<const std::byte> i_bytes) {
  for (const std::byte byte : i_bytes) {
    o_text.push_back(static_cast<char>(byte));
  }
}

std::vector<std::byte> HubBook::bytesOf(const std::string& i_text) {
  std::vector<std::byte> out;
  out.reserve(i_text.size());
  for (const char letter : i_text) {
    out.push_back(static_cast<std::byte>(letter));
  }
  return out;
}

}  // namespace iv::scrcpy
