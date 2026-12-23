#include "iv/device/AdbDeviceLink.h"

#include <algorithm>
#include <charconv>
#include <chrono>
#include <ctime>
#include <optional>
#include <sstream>
#include <string_view>
#include <utility>
#include <vector>

#include "AdbConnect.h"
#include "ProcessStream.h"
#include "Shake.h"
#include "ShellStream.h"
#include "StreamChannel.h"
#include "iv/adb/Handshake.h"
#include "iv/adb/ServiceName.h"
#include "iv/adb/ShellPacket.h"
#include "iv/adb/SyncPush.h"
#include "iv/base/Log.h"
#include "iv/base/ReadResult.h"

namespace iv::device {
namespace {

constexpr size_t READ_SIZE = 4096U;
constexpr size_t LENGTH_DIGITS = 4U;
constexpr std::string_view OKAY = "OKAY";

// Reads from a channel until it ends, until i_enough says so, or until the time
// is up. Gives what arrived.
template <typename Enough>
std::expected<std::string, base::Error> readText(
    ports::DeviceChannel& o_channel, const std::chrono::milliseconds i_timeout,
    const Enough& i_enough, bool* const o_timedOut) {
  const auto deadline = std::chrono::steady_clock::now() + i_timeout;
  std::string text;
  std::vector<std::byte> buffer(READ_SIZE);
  while (!i_enough(text)) {
    const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(
        deadline - std::chrono::steady_clock::now());
    if (left.count() <= 0) {
      *o_timedOut = true;
      return text;
    }
    const auto result = o_channel.read(buffer, left);
    if (!result) {
      return std::unexpected(result.error());
    }
    if (result->state == base::READ_STATE_END) {
      return text;
    }
    if (result->state == base::READ_STATE_DATA) {
      for (size_t index = 0U; index < result->size; ++index) {
        text.push_back(static_cast<char>(buffer[index]));
      }
    }
  }
  return text;
}

// The length that starts a text of the server, if all its digits are there.
std::optional<size_t> lengthOf(const std::string& i_text) {
  if (i_text.size() < LENGTH_DIGITS) {
    return std::nullopt;
  }
  size_t size = 0U;
  const auto parsed =
      std::from_chars(i_text.data(), i_text.data() + LENGTH_DIGITS, size, 16);
  if (parsed.ec != std::errc()) {
    return std::nullopt;
  }
  return size;
}

std::string trimmed(const std::string& i_text) {
  const size_t first = i_text.find_first_not_of(" \t\r\n");
  if (first == std::string::npos) {
    return {};
  }
  const size_t last = i_text.find_last_not_of(" \t\r\n");
  return i_text.substr(first, last - first + 1U);
}

}  // namespace

AdbDeviceLink::AdbDeviceLink(adb::Transport& i_transport,
                             ports::ServerLauncher& i_launcher,
                             const AdbTimes& i_times)
    : m_transport(i_transport), m_launcher(&i_launcher), m_times(i_times) {}

AdbDeviceLink::AdbDeviceLink(adb::Transport& i_transport,
                             const AdbTimes& i_times)
    : m_transport(i_transport), m_times(i_times) {}

std::expected<std::unique_ptr<ports::DeviceChannel>, base::Error>
AdbDeviceLink::open(const std::string& i_serial, const std::string& i_service) {
  auto stream = AdbConnect::open(m_transport, m_launcher, m_startMutex, true);
  if (!stream) {
    IV_LOG_WARNING("cannot connect to adb for device {}: {}", i_serial,
                   stream.error().message);
    return std::unexpected(std::move(stream.error()));
  }
  adb::Handshake handshake({adb::ServiceName::transport(i_serial), i_service});
  auto first = Shake::run(**stream, handshake, m_times.reply);
  if (!first) {
    IV_LOG_DEBUG("handshake for {} failed on device {}: {}", i_service,
                 i_serial, first.error().message);
    return std::unexpected(std::move(first.error()));
  }
  return std::make_unique<StreamChannel>(std::move(*stream), std::move(*first));
}

std::expected<std::unique_ptr<ports::DeviceChannel>, base::Error>
AdbDeviceLink::openHost(const std::string& i_service) {
  auto stream = AdbConnect::open(m_transport, m_launcher, m_startMutex, true);
  if (!stream) {
    return std::unexpected(std::move(stream.error()));
  }
  adb::Handshake handshake({i_service});
  auto first = Shake::run(**stream, handshake, m_times.reply);
  if (!first) {
    return std::unexpected(std::move(first.error()));
  }
  return std::make_unique<StreamChannel>(std::move(*stream), std::move(*first));
}

std::expected<void, base::Error> AdbDeviceLink::push(
    const std::string& i_serial, const base::ByteSource& i_source,
    const std::string& i_remotePath, const uint32_t i_mode) {
  auto opened = open(i_serial, adb::ServiceName::sync());
  if (!opened) {
    return std::unexpected(std::move(opened.error()));
  }
  ports::DeviceChannel& channel = **opened;
  const auto modified = static_cast<uint32_t>(std::time(nullptr));
  const uint64_t size = i_source.size();
  // Each write is one piece, with SEND before the first and DONE after the
  // last: a small file is one write.
  std::vector<std::byte> request;
  adb::SyncPush::addSend(request, i_remotePath, i_mode);
  std::vector<std::byte> piece(adb::SyncPush::MAX_DATA);
  uint64_t offset = 0U;
  while (true) {
    if (offset < size) {
      const auto most = static_cast<size_t>(
          std::min<uint64_t>(adb::SyncPush::MAX_DATA, size - offset));
      const size_t count = i_source.read(offset, std::span(piece).first(most));
      if (count == 0U) {
        return std::unexpected(base::Error{
            base::ERROR_CODE_IO, "the file could not be read to the end"});
      }
      adb::SyncPush::addData(request, std::span(piece).first(count));
      offset += count;
    }
    const bool last = offset >= size;
    if (last) {
      adb::SyncPush::addDone(request, modified);
    }
    if (auto written = channel.write(request, m_times.reply * 3); !written) {
      return written;
    }
    request.clear();
    if (last) {
      break;
    }
  }
  // The device answers once it has the whole file.
  std::vector<std::byte> answer;
  std::vector<std::byte> buffer(READ_SIZE);
  const auto deadline = std::chrono::steady_clock::now() + m_times.reply * 3;
  while (true) {
    if (const auto done = adb::SyncPush::reply(answer)) {
      return *done;
    }
    const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(
        deadline - std::chrono::steady_clock::now());
    if (left.count() <= 0) {
      return std::unexpected(base::Error{
          base::ERROR_CODE_IO, "the device did not answer to the copy"});
    }
    const auto result = channel.read(buffer, left);
    if (!result) {
      return std::unexpected(result.error());
    }
    if (result->state == base::READ_STATE_END) {
      return std::unexpected(base::Error{
          base::ERROR_CODE_IO, "the connection ended before the copy did"});
    }
    if (result->state == base::READ_STATE_DATA) {
      answer.insert(answer.end(), buffer.begin(),
                    buffer.begin() + static_cast<std::ptrdiff_t>(result->size));
    }
  }
}

std::expected<std::unique_ptr<ports::LiveSource>, base::Error>
AdbDeviceLink::run(const std::string& i_serial, const std::string& i_command) {
  auto opened = open(i_serial, adb::ServiceName::shell(i_command));
  if (!opened) {
    return std::unexpected(std::move(opened.error()));
  }
  return std::move(*opened);
}

std::expected<std::unique_ptr<ports::DeviceChannel>, base::Error>
AdbDeviceLink::connect(const std::string& i_serial,
                       const std::string& i_socketName) {
  auto opened = open(i_serial, adb::ServiceName::localAbstract(i_socketName));
  if (!opened) {
    return std::unexpected(std::move(opened.error()));
  }
  return std::move(*opened);
}

std::expected<std::unique_ptr<ports::ProcessChannel>, base::Error>
AdbDeviceLink::spawn(const std::string& i_serial,
                     const std::string& i_command) {
  const auto known = features(i_serial);
  if (!known) {
    return std::unexpected(known.error());
  }
  if (known->contains("shell_v2")) {
    auto opened = open(i_serial, adb::ServiceName::shellRaw(i_command));
    if (!opened) {
      return std::unexpected(std::move(opened.error()));
    }
    return std::make_unique<ProcessStream>(std::move(*opened));
  }
  auto opened = open(i_serial, adb::ServiceName::shell(i_command));
  if (!opened) {
    return std::unexpected(std::move(opened.error()));
  }
  return std::make_unique<ports::PlainProcess>(std::move(*opened));
}

std::expected<std::unique_ptr<ports::DeviceChannel>, base::Error>
AdbDeviceLink::connectTcp(const std::string& i_serial, const uint16_t i_port) {
  return open(i_serial, adb::ServiceName::tcp(i_port));
}

std::expected<std::set<std::string>, base::Error> AdbDeviceLink::features(
    const std::string& i_serial) {
  auto opened = openHost(adb::ServiceName::features(i_serial));
  if (!opened) {
    return std::unexpected(std::move(opened.error()));
  }
  // The list comes with its length, as 4 hex digits.
  const auto complete = [](const std::string& i_text) {
    const auto size = lengthOf(i_text);
    return size && i_text.size() >= LENGTH_DIGITS + *size;
  };
  bool timedOut = false;
  const auto text = readText(**opened, m_times.reply, complete, &timedOut);
  if (!text) {
    return std::unexpected(text.error());
  }
  const auto size = lengthOf(*text);
  if (!size || text->size() < LENGTH_DIGITS + *size) {
    return std::unexpected(base::Error{
        base::ERROR_CODE_IO, "the adb server's list of features is not whole"});
  }
  std::set<std::string> out;
  std::istringstream list(text->substr(LENGTH_DIGITS, *size));
  std::string name;
  while (std::getline(list, name, ',')) {
    name = trimmed(name);
    if (!name.empty()) {
      out.insert(name);
    }
  }
  return out;
}

std::expected<std::unique_ptr<ports::ShellChannel>, base::Error>
AdbDeviceLink::openShell(const std::string& i_serial,
                         const ports::ShellSpec& i_spec) {
  auto opened = open(i_serial, adb::ServiceName::shellPty(i_spec.term));
  if (!opened) {
    return std::unexpected(std::move(opened.error()));
  }
  auto shell = std::make_unique<ShellStream>(std::move(*opened));
  if (auto sized = shell->resize(i_spec.cols, i_spec.rows); !sized) {
    return std::unexpected(std::move(sized.error()));
  }
  return shell;
}

std::expected<std::string, base::Error> AdbDeviceLink::restartAdbd(
    const std::string& i_serial, const ports::AdbdUser i_user) {
  auto opened = open(i_serial, i_user == ports::ADBD_USER_ROOT
                                   ? adb::ServiceName::root()
                                   : adb::ServiceName::unroot());
  if (!opened) {
    return std::unexpected(std::move(opened.error()));
  }
  // The daemon answers with a line, and closes the connection.
  bool timedOut = false;
  const auto text = readText(
      **opened, m_times.reply * 3, [](const std::string&) { return false; },
      &timedOut);
  if (!text) {
    return std::unexpected(text.error());
  }
  return trimmed(*text);
}

std::expected<bool, base::Error> AdbDeviceLink::waitFor(
    const std::string& i_service, const std::chrono::milliseconds i_timeout) {
  auto opened = openHost(i_service);
  if (!opened) {
    return std::unexpected(std::move(opened.error()));
  }
  bool timedOut = false;
  const auto text = readText(
      **opened, i_timeout,
      [](const std::string& i_text) { return i_text.size() >= OKAY.size(); },
      &timedOut);
  if (!text) {
    return std::unexpected(text.error());
  }
  if (timedOut) {
    return false;
  }
  if (!text->starts_with(OKAY)) {
    return std::unexpected(base::Error{
        base::ERROR_CODE_IO, "the adb server did not say that it waited"});
  }
  return true;
}

std::expected<bool, base::Error> AdbDeviceLink::waitForDisconnect(
    const std::string& i_serial, const std::chrono::milliseconds i_timeout) {
  return waitFor(adb::ServiceName::waitForDisconnect(i_serial), i_timeout);
}

std::expected<bool, base::Error> AdbDeviceLink::waitForDevice(
    const std::string& i_serial, const std::chrono::milliseconds i_timeout) {
  return waitFor(adb::ServiceName::waitForDevice(i_serial), i_timeout);
}

}  // namespace iv::device
