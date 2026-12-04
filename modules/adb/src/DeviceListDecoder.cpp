#include "iv/adb/DeviceListDecoder.h"

#include <string_view>
#include <utility>

#include "HexLength.h"

namespace iv::adb {
namespace {

base::Error notUnderstood() {
  return {base::ERROR_CODE_IO,
          "the adb server's device list is not understood"};
}

// One "serial<TAB>state" line for each device.
std::optional<std::vector<DeviceEntry>> parseList(
    const std::string_view i_list) {
  std::vector<DeviceEntry> devices;
  std::string_view rest = i_list;
  while (!rest.empty()) {
    const size_t end = rest.find('\n');
    const std::string_view line = rest.substr(0U, end);
    rest.remove_prefix(end == std::string_view::npos ? rest.size() : end + 1U);
    if (line.empty()) {
      continue;
    }
    const size_t tab = line.find('\t');
    if (tab == 0U || tab == std::string_view::npos) {
      return std::nullopt;
    }
    devices.push_back(DeviceEntry{std::string(line.substr(0U, tab)),
                                  std::string(line.substr(tab + 1U))});
  }
  return devices;
}

}  // namespace

std::expected<std::optional<std::vector<DeviceEntry>>, base::Error>
DeviceListDecoder::feed(const std::span<const std::byte> i_bytes) {
  for (const std::byte byte : i_bytes) {
    m_pending.push_back(static_cast<char>(byte));
  }

  std::optional<std::vector<DeviceEntry>> newest;
  size_t used = 0U;
  while (m_pending.size() - used >= HexLength::DIGITS) {
    const std::string_view rest = std::string_view(m_pending).substr(used);
    const auto size = HexLength::parse(rest.substr(0U, HexLength::DIGITS));
    if (!size) {
      return std::unexpected(notUnderstood());
    }
    if (rest.size() - HexLength::DIGITS < *size) {
      break;  // the rest of the list is still to come
    }
    auto devices = parseList(rest.substr(HexLength::DIGITS, *size));
    if (!devices) {
      return std::unexpected(notUnderstood());
    }
    newest = std::move(devices);
    used += HexLength::DIGITS + *size;
  }
  m_pending.erase(0U, used);
  return newest;
}

}  // namespace iv::adb
