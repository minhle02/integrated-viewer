#include "JobBook.h"

#include <utility>

namespace iv::adbdevicejobs {

uint32_t JobBook::take(AdbDeviceJobsState& o_state, const JobTag& i_tag) {
  constexpr uint32_t COUNT = AdbDeviceJobsUpdate::WORK_NUMBERS;
  const uint32_t base = o_state.nextNumber;
  o_state.nextNumber += COUNT;
  for (uint32_t offset = 0U; offset < COUNT; ++offset) {
    o_state.tags[base + offset] = i_tag;
  }
  return base;
}

void JobBook::give(AdbDeviceJobsState& o_state, const uint32_t i_base) {
  constexpr uint32_t COUNT = AdbDeviceJobsUpdate::WORK_NUMBERS;
  for (uint32_t offset = 0U; offset < COUNT; ++offset) {
    o_state.tags.erase(i_base + offset);
  }
}

void JobBook::send(JobOuts& o_out, const uint32_t i_channel,
                   std::vector<std::byte> i_bytes) {
  if (!i_bytes.empty()) {
    effect(o_out, io::Send{i_channel, std::move(i_bytes)});
  }
}

void JobBook::endWork(JobOuts& o_out, const uint32_t i_base) {
  effect(o_out, io::Close{i_base});
  effect(o_out, io::CancelTimer{i_base + 1U});
}

void JobBook::append(std::string& o_text,
                     const std::span<const std::byte> i_bytes) {
  for (const std::byte byte : i_bytes) {
    o_text.push_back(static_cast<char>(byte));
  }
}

std::vector<std::byte> JobBook::bytesOf(const std::string& i_text) {
  std::vector<std::byte> out;
  out.reserve(i_text.size());
  for (const char letter : i_text) {
    out.push_back(static_cast<std::byte>(letter));
  }
  return out;
}

}  // namespace iv::adbdevicejobs
