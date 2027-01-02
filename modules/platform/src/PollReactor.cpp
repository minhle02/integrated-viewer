#include "iv/platform/PollReactor.h"

#include <algorithm>
#include <chrono>
#include <limits>
#include <memory>
#include <span>
#include <utility>
#include <variant>

#include "PollProcesses.h"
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

// A pass that reads the output of a process that ended, at most.
constexpr size_t MOST_LAST_READS = 16U;
// The reads of a pipe in one pass: the sink can pause it only between passes.
constexpr size_t MOST_PIPE_READS = 4U;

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
  // No grace at the end: the processes are killed now.
  for (const Channel& channel : m_channels) {
    if (channel.child == nullptr) {
      PollSockets::close(channel.socket);
      continue;
    }
    PollProcesses::closeIo(*channel.child);
    if (channel.child->process != -1) {
      PollProcesses::reap(*channel.child);
    }
    PollProcesses::release(*channel.child);
  }
  for (const Ending& ending : m_ending) {
    PollProcesses::reap(*ending.child);
    PollProcesses::release(*ending.child);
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
  // The channel of each entry after the first, and whether the entry is its
  // error output.
  std::vector<std::pair<size_t, bool>> polled;
  for (size_t index = 0U; index < m_channels.size(); ++index) {
    const Channel& channel = m_channels[index];
    if (channel.socket == NO_SOCKET) {
      continue;  // a process's pipes: checkProcesses tries them
    }
    const bool wantWrite = channel.connecting || !channel.out.empty();
    const bool wantRead =
        !channel.connecting && !channel.paused && !channel.outputEnded;
    if (wantRead || wantWrite) {
      entries.push_back(
          PollEntry{channel.socket, wantRead, wantWrite, false, false});
      polled.emplace_back(index, false);
    }
    if (channel.errorSocket != NO_SOCKET && !channel.paused &&
        !channel.errorsEnded) {
      entries.push_back(
          PollEntry{channel.errorSocket, true, false, false, false});
      polled.emplace_back(index, true);
    }
  }
  int32_t timeout = timeoutUntil(i_deadline);
  if (hasProcesses()) {
    const auto most = static_cast<int32_t>(base::Clock::now() < m_pipesBusyUntil
                                               ? PIPE_BUSY.count()
                                               : PROCESS_CHECK.count());
    timeout = timeout < 0 ? most : std::min(timeout, most);
  }
  const auto polledOk = PollSockets::poll(entries, timeout);
  if (!polledOk) {
    IV_LOG_ERROR("{}", polledOk.error().message);
    return;
  }
  if (entries.front().readable) {
    PollSockets::drain(m_wakeReader);
  }
  for (size_t entry = 1U; entry < entries.size(); ++entry) {
    const auto [index, errors] = polled[entry - 1U];
    Channel& channel = m_channels[index];
    const PollEntry& ready = entries[entry];
    if (errors) {
      if (ready.readable && !channel.dead && !channel.paused &&
          !channel.errorsEnded) {
        readErrorsOnce(channel);
      }
      continue;
    }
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
    if (ready.readable && !channel.dead && !channel.paused &&
        !channel.outputEnded) {
      readOnce(channel);
    }
  }
  checkProcesses();
  sweep();
  deliverPending();
}

bool PollReactor::hasProcesses() const {
  return !m_ending.empty() ||
         std::ranges::any_of(m_channels, [](const Channel& i_channel) {
           return i_channel.child != nullptr;
         });
}

void PollReactor::checkProcesses() {
  for (Channel& channel : m_channels) {
    if (channel.child == nullptr || channel.dead) {
      continue;
    }
    if (channel.socket == NO_SOCKET) {
      servicePipes(channel);
      if (channel.dead) {
        continue;
      }
    }
    std::optional<ChildExit> exit = PollProcesses::exited(*channel.child);
    if (!exit) {
      continue;
    }
    PollProcesses::release(*channel.child);
    // What it wrote before its end comes first. A paused channel loses it.
    for (size_t pass = 0U; pass < MOST_LAST_READS && !channel.paused &&
                           (!channel.outputEnded || !channel.errorsEnded);
         ++pass) {
      const size_t before = m_pending.size();
      readProcess(channel);
      if (m_pending.size() == before) {
        break;  // nothing more now
      }
    }
    channel.dead = true;
    m_pending.emplace_back(
        ports::Closed{channel.key, std::move(exit->error), exit->code});
  }
  const base::Clock::time_point now = base::Clock::now();
  for (const Ending& ending : m_ending) {
    if (PollProcesses::exited(*ending.child)) {
      PollProcesses::release(*ending.child);
    } else if (now >= ending.killAt) {
      IV_LOG_DEBUG("a closed process did not end in time: it is killed");
      PollProcesses::reap(*ending.child);
      PollProcesses::release(*ending.child);
    }
  }
  std::erase_if(m_ending, [](const Ending& i_ending) {
    return i_ending.child->process == -1;
  });
}

void PollReactor::servicePipes(Channel& o_channel) {
  const size_t pieces = o_channel.out.size();
  const size_t taken = o_channel.outTaken;
  flush(o_channel);
  bool moved = o_channel.out.size() != pieces || o_channel.outTaken != taken;
  for (size_t pass = 0U; pass < MOST_PIPE_READS && !o_channel.dead; ++pass) {
    const size_t before = m_pending.size();
    readProcess(o_channel);
    if (m_pending.size() == before) {
      break;  // nothing more now
    }
    moved = true;
  }
  if (moved) {
    m_pipesBusyUntil = base::Clock::now() + PIPE_BUSY_FOR;
  }
}

void PollReactor::release(Channel& o_channel) {
  if (o_channel.child == nullptr) {
    PollSockets::close(o_channel.socket);
    return;
  }
  PollProcesses::closeIo(*o_channel.child);
  if (o_channel.child->process != -1) {
    // It still runs: it is asked to end, and killed after the grace.
    PollProcesses::stop(*o_channel.child);
    m_ending.push_back(
        Ending{o_channel.child, base::Clock::now() + STOP_GRACE});
  }
  o_channel.child.reset();
}

void PollReactor::sweep() {
  std::erase_if(m_channels, [this](Channel& i_channel) {
    if (i_channel.dead) {
      release(i_channel);
    }
    return i_channel.dead;
  });
}

void PollReactor::wake() { PollSockets::poke(m_wakeWriter); }

void PollReactor::setSink(ports::IoSink& i_sink) { m_sink = &i_sink; }

void PollReactor::open(const ports::ChannelKey i_channel,
                       const ports::Endpoint& i_to) {
  if (const auto* const process = std::get_if<ports::Process>(&i_to)) {
    openProcess(i_channel, *process);
    return;
  }
  if (!std::holds_alternative<ports::AdbServer>(i_to)) {
    // TunnelReactor has the channels to the helper of the mirrors.
    m_pending.emplace_back(ports::Closed{
        i_channel,
        base::Error{base::ERROR_CODE_IO, "no mirror source is connected"},
        std::nullopt});
    return;
  }
  bool connected = false;
  const auto socket = PollSockets::connectLoopback(m_adbPort, connected);
  if (!socket) {
    m_pending.emplace_back(
        ports::Closed{i_channel, socket.error(), std::nullopt});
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

void PollReactor::openProcess(const ports::ChannelKey i_channel,
                              const ports::Process& i_to) {
  auto child = PollProcesses::spawn(i_to);
  if (!child) {
    IV_LOG_DEBUG("{}", child.error().message);
    m_pending.emplace_back(
        ports::Closed{i_channel, child.error(), std::nullopt});
    return;
  }
  Channel channel;
  channel.key = i_channel;
  channel.socket = child->socket;
  channel.errorSocket = child->errors;
  channel.errorsEnded = !i_to.separateErrors;
  channel.child = std::make_shared<ChildProcess>(*child);
  m_channels.push_back(std::move(channel));
  m_pending.emplace_back(ports::Opened{i_channel});
}

void PollReactor::send(const ports::ChannelKey i_channel,
                       std::vector<std::byte> i_bytes) {
  Channel* const channel = find(i_channel);
  if (channel == nullptr || i_bytes.empty() || channel->inputEnds) {
    return;
  }
  channel->out.push_back(std::move(i_bytes));
  if (!channel->connecting) {
    flush(*channel);
  }
}

void PollReactor::closeInput(const ports::ChannelKey i_channel) {
  Channel* const channel = find(i_channel);
  if (channel == nullptr || channel->child == nullptr) {
    return;
  }
  channel->inputEnds = true;
  endInputIfWritten(*channel);
}

void PollReactor::endInputIfWritten(Channel& o_channel) {
  if (o_channel.inputEnds && !o_channel.inputClosed && o_channel.out.empty() &&
      o_channel.child != nullptr) {
    o_channel.inputClosed = true;
    PollProcesses::closeInput(*o_channel.child);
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
  release(*found);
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
    const std::span<const std::byte> rest =
        std::span<const std::byte>(front).subspan(o_channel.outTaken);
    const IoResult result = o_channel.child != nullptr
                                ? PollProcesses::write(*o_channel.child, rest)
                                : PollSockets::transmit(o_channel.socket, rest);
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
  endInputIfWritten(o_channel);
}

void PollReactor::readOnce(Channel& o_channel) {
  const IoResult result =
      o_channel.child != nullptr
          ? PollProcesses::read(*o_channel.child, m_buffer)
          : PollSockets::receive(o_channel.socket, m_buffer);
  if (o_channel.child != nullptr &&
      (result.status == IO_STATUS_ENDED || result.status == IO_STATUS_FAILED)) {
    // Not the end of the process, which checkProcesses finds.
    if (result.error) {
      IV_LOG_DEBUG("{}", result.error->message);
    }
    o_channel.outputEnded = true;
    return;
  }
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

void PollReactor::readErrorsOnce(Channel& o_channel) {
  const IoResult result = PollProcesses::readErrors(*o_channel.child, m_buffer);
  if (result.status == IO_STATUS_DONE) {
    const auto size = static_cast<std::ptrdiff_t>(result.size);
    m_pending.emplace_back(ports::Received{
        o_channel.key,
        std::vector<std::byte>(m_buffer.begin(), m_buffer.begin() + size),
        true});
    return;
  }
  if (result.status == IO_STATUS_ENDED || result.status == IO_STATUS_FAILED) {
    // Not the end of the process, which checkProcesses finds.
    if (result.error) {
      IV_LOG_DEBUG("{}", result.error->message);
    }
    o_channel.errorsEnded = true;
  }
}

void PollReactor::readProcess(Channel& o_channel) {
  if (o_channel.paused) {
    return;
  }
  if (!o_channel.outputEnded) {
    readOnce(o_channel);
  }
  if (!o_channel.dead && !o_channel.errorsEnded) {
    readErrorsOnce(o_channel);
  }
}

void PollReactor::fail(Channel& o_channel, std::optional<base::Error> i_error) {
  if (i_error) {
    IV_LOG_DEBUG("{}", i_error->message);
  }
  o_channel.dead = true;
  m_pending.emplace_back(
      ports::Closed{o_channel.key, std::move(i_error), std::nullopt});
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
