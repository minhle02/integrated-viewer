#include "iv/platform/PollReactor.h"

#include <algorithm>
#include <chrono>
#include <limits>
#include <utility>
#include <variant>

#include "PollSockets.h"
#include "iv/base/Log.h"

namespace iv::platform {
namespace {

bool sameKey(const ports::ChannelKey i_one, const ports::ChannelKey i_other) {
  return i_one.owner == i_other.owner && i_one.local == i_other.local;
}

ports::ChannelKey keyOf(const ports::IoEvent& i_event) {
  return std::visit([](const auto& i_one) { return i_one.channel; }, i_event);
}

// Milliseconds to poll for, rounded up so that the deadline has passed.
int32_t timeoutUntil(const std::optional<base::Clock::time_point> i_deadline) {
  if (!i_deadline) {
    return -1;
  }
  const auto left = std::chrono::ceil<std::chrono::milliseconds>(
      *i_deadline - base::Clock::now());
  return static_cast<int32_t>(std::clamp<int64_t>(
      left.count(), 0, std::numeric_limits<int32_t>::max()));
}

}  // namespace

std::expected<std::unique_ptr<PollReactor>, base::Error> PollReactor::make(
    const uint16_t i_adbPort) {
  const auto pair = PollSockets::wakePair();
  if (!pair) {
    return std::unexpected(pair.error());
  }
  return std::unique_ptr<PollReactor>(new PollReactor(i_adbPort, *pair));
}

PollReactor::PollReactor(const uint16_t i_adbPort,
                         const std::pair<int64_t, int64_t> i_wake)
    : m_adbPort(i_adbPort),
      m_wakeReader(i_wake.first),
      m_wakeWriter(i_wake.second),
      m_buffer(READ_PIECE) {}

PollReactor::~PollReactor() {
  for (const Channel& channel : m_channels) {
    PollSockets::close(channel.socket);
  }
  PollSockets::close(m_wakeReader);
  PollSockets::close(m_wakeWriter);
}

void PollReactor::wait(
    const std::optional<base::Clock::time_point> i_deadline) {
  if (!m_pending.empty()) {
    sweep();
    deliverPending();
    return;
  }
  std::vector<PollEntry> entries;
  entries.push_back(PollEntry{m_wakeReader, true, false, false, false});
  std::vector<size_t> polled;  // the channel of each entry after the first
  for (size_t index = 0U; index < m_channels.size(); ++index) {
    const Channel& channel = m_channels[index];
    const bool wantWrite = channel.connecting || !channel.out.empty();
    const bool wantRead = !channel.connecting && !channel.paused;
    if (wantRead || wantWrite) {
      entries.push_back(
          PollEntry{channel.socket, wantRead, wantWrite, false, false});
      polled.push_back(index);
    }
  }
  const auto polledOk = PollSockets::poll(entries, timeoutUntil(i_deadline));
  if (!polledOk) {
    IV_LOG_ERROR("{}", polledOk.error().message);
    return;
  }
  if (entries.front().readable) {
    PollSockets::drain(m_wakeReader);
  }
  for (size_t entry = 1U; entry < entries.size(); ++entry) {
    Channel& channel = m_channels[polled[entry - 1U]];
    const PollEntry& ready = entries[entry];
    if (channel.connecting) {
      if (ready.writable || ready.readable) {
        if (auto error = PollSockets::connectError(channel.socket)) {
          fail(channel, std::move(error));
          continue;
        }
        channel.connecting = false;
        m_pending.emplace_back(ports::Opened{channel.key});
        flush(channel);
      }
      continue;
    }
    if (ready.writable && !channel.dead) {
      flush(channel);
    }
    if (ready.readable && !channel.dead && !channel.paused) {
      readOnce(channel);
    }
  }
  sweep();
  deliverPending();
}

void PollReactor::sweep() {
  std::erase_if(m_channels, [](const Channel& i_channel) {
    if (i_channel.dead) {
      PollSockets::close(i_channel.socket);
    }
    return i_channel.dead;
  });
}

void PollReactor::wake() { PollSockets::poke(m_wakeWriter); }

void PollReactor::setSink(ports::IoSink& i_sink) { m_sink = &i_sink; }

void PollReactor::open(const ports::ChannelKey i_channel,
                       const ports::Endpoint&) {
  // The only endpoint now is the adb server.
  bool connected = false;
  const auto socket = PollSockets::connectLoopback(m_adbPort, connected);
  if (!socket) {
    m_pending.emplace_back(ports::Closed{i_channel, socket.error()});
    return;
  }
  Channel channel;
  channel.key = i_channel;
  channel.socket = *socket;
  channel.connecting = !connected;
  m_channels.push_back(std::move(channel));
  if (connected) {
    m_pending.emplace_back(ports::Opened{i_channel});
  }
}

void PollReactor::send(const ports::ChannelKey i_channel,
                       std::vector<std::byte> i_bytes) {
  Channel* const channel = find(i_channel);
  if (channel == nullptr || i_bytes.empty()) {
    return;
  }
  channel->out.push_back(std::move(i_bytes));
  if (!channel->connecting) {
    flush(*channel);
  }
}

void PollReactor::pauseRead(const ports::ChannelKey i_channel) {
  if (Channel* const channel = find(i_channel)) {
    channel->paused = true;
  }
}

void PollReactor::resumeRead(const ports::ChannelKey i_channel) {
  if (Channel* const channel = find(i_channel)) {
    channel->paused = false;
  }
}

void PollReactor::close(const ports::ChannelKey i_channel) {
  std::erase_if(m_pending, [i_channel](const ports::IoEvent& i_event) {
    return sameKey(keyOf(i_event), i_channel);
  });
  const auto found =
      std::ranges::find_if(m_channels, [i_channel](const Channel& i_one) {
        return sameKey(i_one.key, i_channel);
      });
  if (found == m_channels.end()) {
    return;
  }
  PollSockets::close(found->socket);
  m_channels.erase(found);
}

PollReactor::Channel* PollReactor::find(const ports::ChannelKey i_channel) {
  const auto found =
      std::ranges::find_if(m_channels, [i_channel](const Channel& i_one) {
        return sameKey(i_one.key, i_channel) && !i_one.dead;
      });
  return found == m_channels.end() ? nullptr : &*found;
}

void PollReactor::flush(Channel& o_channel) {
  if (o_channel.out.empty()) {
    return;
  }
  while (!o_channel.out.empty()) {
    const std::vector<std::byte>& front = o_channel.out.front();
    const IoResult result = PollSockets::transmit(
        o_channel.socket,
        std::span<const std::byte>(front).subspan(o_channel.outTaken));
    if (result.status == IO_STATUS_WOULD_BLOCK) {
      return;
    }
    if (result.status != IO_STATUS_DONE) {
      fail(o_channel, result.error);
      return;
    }
    o_channel.outTaken += result.size;
    if (o_channel.outTaken == front.size()) {
      o_channel.out.pop_front();
      o_channel.outTaken = 0U;
    }
  }
  m_pending.emplace_back(ports::Sent{o_channel.key});
}

void PollReactor::readOnce(Channel& o_channel) {
  const IoResult result = PollSockets::receive(o_channel.socket, m_buffer);
  switch (result.status) {
    case IO_STATUS_DONE: {
      const auto size = static_cast<std::ptrdiff_t>(result.size);
      m_pending.emplace_back(ports::Received{
          o_channel.key,
          std::vector<std::byte>(m_buffer.begin(), m_buffer.begin() + size)});
      break;
    }
    case IO_STATUS_ENDED:
      fail(o_channel, std::nullopt);
      break;
    case IO_STATUS_FAILED:
      fail(o_channel, result.error);
      break;
    default:
      break;
  }
}

void PollReactor::fail(Channel& o_channel, std::optional<base::Error> i_error) {
  if (i_error) {
    IV_LOG_DEBUG("{}", i_error->message);
  }
  o_channel.dead = true;
  m_pending.emplace_back(ports::Closed{o_channel.key, std::move(i_error)});
}

void PollReactor::deliverPending() {
  // The sink may post, which wakes this reactor: that only makes the next
  // wait return at once.
  std::vector<ports::IoEvent> events = std::exchange(m_pending, {});
  for (ports::IoEvent& event : events) {
    m_sink->deliver(std::move(event));
  }
}

}  // namespace iv::platform
