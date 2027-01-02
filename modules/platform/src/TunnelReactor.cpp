#include "iv/platform/TunnelReactor.h"

#include <algorithm>
#include <span>
#include <utility>
#include <variant>

#include "iv/base/Log.h"

namespace iv::platform {
namespace {

constexpr const char* ENDED = "the helper of the source ended";

bool sameKey(const ports::ChannelKey i_one, const ports::ChannelKey i_other) {
  return i_one.owner == i_other.owner && i_one.local == i_other.local;
}

ports::ChannelKey keyOf(const ports::IoEvent& i_event) {
  return std::visit([](const auto& i_one) { return i_one.channel; }, i_event);
}

ports::Closed closedWith(const ports::ChannelKey i_channel,
                         const std::string& i_why) {
  return ports::Closed{i_channel, base::Error{base::ERROR_CODE_IO, i_why},
                       std::nullopt};
}

}  // namespace

TunnelReactor::TunnelReactor(std::unique_ptr<ports::Reactor> i_inner)
    : m_inner(std::move(i_inner)) {
  m_inner->setSink(*this);
}

void TunnelReactor::wait(
    const std::optional<base::Clock::time_point> i_deadline) {
  if (!m_pending.empty()) {
    m_inner->wake();  // no sleep while events wait
  }
  m_inner->wait(i_deadline);
  // Those that wait now. What the sink asks for comes at the next wait.
  for (size_t left = m_pending.size(); left > 0U && !m_pending.empty();
       --left) {
    ports::IoEvent event = std::move(m_pending.front());
    m_pending.pop_front();
    if (m_sink != nullptr) {
      m_sink->deliver(std::move(event));
    }
  }
}

void TunnelReactor::wake() { m_inner->wake(); }

void TunnelReactor::setSink(ports::IoSink& i_sink) { m_sink = &i_sink; }

void TunnelReactor::open(const ports::ChannelKey i_channel,
                         const ports::Endpoint& i_to) {
  if (std::holds_alternative<ports::MirrorHelper>(i_to)) {
    if (!m_mirrorHelper) {
      queue(closedWith(i_channel, "the mirror source is not connected"));
      return;
    }
    m_mirrors.push_back({.key = i_channel, .number = ++m_lastNumber});
    queue(ports::Opened{i_channel});
    return;
  }
  if (!std::holds_alternative<ports::AdbServer>(i_to)) {
    m_inner->open(i_channel, i_to);
    return;
  }
  if (!m_remote) {
    m_local.push_back(i_channel);
    m_inner->open(i_channel, i_to);
    return;
  }
  if (!m_adbHelper) {
    queue(closedWith(i_channel, "the remote ADB source is not connected"));
    return;
  }
  Remote channel;
  channel.key = i_channel;
  channel.number = ++m_lastNumber;
  request(TUNNEL_KIND_OPEN, channel.number);
  m_channels.push_back(std::move(channel));
}

void TunnelReactor::send(const ports::ChannelKey i_channel,
                         std::vector<std::byte> i_bytes) {
  if (const Mirror* const mirror = findMirror(i_channel)) {
    std::vector<std::byte> frame =
        TunnelFrames::wrap(std::move(i_bytes), mirror->number);
    if (frame.empty()) {
      IV_LOG_ERROR("a message for the mirror source is not of the schema");
      return;
    }
    m_inner->send(*m_mirrorHelper, std::move(frame));
    return;
  }
  Remote* const channel = find(i_channel);
  if (channel == nullptr) {
    m_inner->send(i_channel, std::move(i_bytes));
    return;
  }
  if (i_bytes.empty()) {
    return;
  }
  channel->out.push_back(std::move(i_bytes));
  write(*channel);
}

void TunnelReactor::closeInput(const ports::ChannelKey i_channel) {
  if (findMirror(i_channel) == nullptr) {
    m_inner->closeInput(i_channel);  // a channel to adb ignores it
  }
}

void TunnelReactor::pauseRead(const ports::ChannelKey i_channel) {
  if (Remote* const channel = find(i_channel)) {
    channel->paused = true;
    return;
  }
  if (findMirror(i_channel) == nullptr) {
    m_inner->pauseRead(i_channel);
  }
}

void TunnelReactor::resumeRead(const ports::ChannelKey i_channel) {
  Remote* const channel = find(i_channel);
  if (channel == nullptr) {
    if (findMirror(i_channel) == nullptr) {
      m_inner->resumeRead(i_channel);
    }
    return;
  }
  channel->paused = false;
  if (!channel->held.empty()) {
    queue(ports::Received{channel->key, std::exchange(channel->held, {})});
  }
  receive(*channel);
}

void TunnelReactor::close(const ports::ChannelKey i_channel) {
  std::erase_if(m_pending, [i_channel](const ports::IoEvent& i_event) {
    return sameKey(keyOf(i_event), i_channel);
  });
  if (const Remote* const channel = find(i_channel)) {
    request(TUNNEL_KIND_CLOSE, channel->number);
    erase(channel->number);
    return;
  }
  if (const Mirror* const mirror = findMirror(i_channel)) {
    m_inner->send(*m_mirrorHelper,
                  TunnelFrames::encode(TUNNEL_KIND_CLOSE, mirror->number));
    std::erase_if(m_mirrors, [i_channel](const Mirror& i_one) {
      return sameKey(i_one.key, i_channel);
    });
    return;
  }
  std::erase_if(m_local, [i_channel](const ports::ChannelKey i_one) {
    return sameKey(i_one, i_channel);
  });
  m_inner->close(i_channel);
  loseHelper(i_channel, ENDED);
}

void TunnelReactor::useAdb(const bool i_remote) {
  m_remote = i_remote;
  dropAdb("the ADB source changed");
  for (const ports::ChannelKey channel : std::exchange(m_local, {})) {
    m_inner->close(channel);
    queue(closedWith(channel, "the ADB source changed"));
  }
}

void TunnelReactor::serveAdbFrom(const ports::ChannelKey i_helper) {
  if (!m_remote) {
    return;
  }
  dropAdb("the helper of the remote ADB source was replaced");
  m_adbHelper = i_helper;
  greet(i_helper);
}

void TunnelReactor::serveMirrorsFrom(
    const std::optional<ports::ChannelKey> i_helper) {
  if (i_helper && m_mirrorHelper && sameKey(*i_helper, *m_mirrorHelper)) {
    return;
  }
  dropMirrors("the mirror source changed");
  m_mirrorHelper = i_helper;
  if (i_helper) {
    greet(*i_helper);
  }
}

void TunnelReactor::deliver(ports::IoEvent i_event) {
  const ports::ChannelKey key = keyOf(i_event);
  if (findHelper(key) != nullptr) {
    if (const auto* const received = std::get_if<ports::Received>(&i_event);
        received != nullptr && !received->errors) {
      read(key, received->bytes);
      return;
    }
    if (std::holds_alternative<ports::Closed>(i_event)) {
      loseHelper(key, ENDED);
    }
  } else if (std::holds_alternative<ports::Closed>(i_event)) {
    std::erase_if(m_local, [key](const ports::ChannelKey i_one) {
      return sameKey(i_one, key);
    });
  }
  if (m_sink != nullptr) {
    m_sink->deliver(std::move(i_event));
  }
}

TunnelReactor::Helper* TunnelReactor::findHelper(
    const ports::ChannelKey i_channel) {
  const auto found =
      std::ranges::find_if(m_helpers, [i_channel](const Helper& i_one) {
        return sameKey(i_one.key, i_channel);
      });
  return found == m_helpers.end() ? nullptr : &*found;
}

void TunnelReactor::greet(const ports::ChannelKey i_helper) {
  if (findHelper(i_helper) != nullptr) {
    return;  // it serves the other source
  }
  m_helpers.push_back({.key = i_helper, .frames = TunnelFrames{}});
  m_inner->send(i_helper, TunnelFrames::encode(TUNNEL_KIND_HELLO, 0U));
}

void TunnelReactor::read(const ports::ChannelKey i_helper,
                         const std::span<const std::byte> i_bytes) {
  Helper* const helper = findHelper(i_helper);
  helper->frames.feed(i_bytes);
  while (true) {
    auto frame = helper->frames.next();
    if (!frame) {
      IV_LOG_ERROR("{}", frame.error().message);
      // It ends when its input does, and its owner hears of that.
      m_inner->closeInput(i_helper);
      loseHelper(i_helper, frame.error().message);
      return;
    }
    if (!*frame) {
      return;
    }
    take(i_helper, std::move(**frame));
  }
}

TunnelReactor::Remote* TunnelReactor::find(const ports::ChannelKey i_channel) {
  const auto found =
      std::ranges::find_if(m_channels, [i_channel](const Remote& i_one) {
        return sameKey(i_one.key, i_channel);
      });
  return found == m_channels.end() ? nullptr : &*found;
}

TunnelReactor::Mirror* TunnelReactor::findMirror(
    const ports::ChannelKey i_channel) {
  const auto found =
      std::ranges::find_if(m_mirrors, [i_channel](const Mirror& i_one) {
        return sameKey(i_one.key, i_channel);
      });
  return found == m_mirrors.end() ? nullptr : &*found;
}

void TunnelReactor::take(const ports::ChannelKey i_helper,
                         TunnelFrame&& i_frame) {
  if (i_frame.kind == TUNNEL_KIND_STATUS) {
    const bool connected =
        !i_frame.payload.empty() && i_frame.payload.front() == std::byte{1};
    queue(ports::Received{.channel = i_helper,
                          .bytes = {std::byte{connected}},
                          .sourceStatus = true});
    return;
  }
  const auto mirror =
      std::ranges::find(m_mirrors, i_frame.channel, &Mirror::number);
  if (mirror != m_mirrors.end()) {
    if (m_mirrorHelper && sameKey(*m_mirrorHelper, i_helper)) {
      queue(ports::Received{mirror->key, std::move(i_frame.message)});
    }
    return;
  }
  const auto found =
      std::ranges::find(m_channels, i_frame.channel, &Remote::number);
  if (found == m_channels.end() || !m_adbHelper ||
      !sameKey(*m_adbHelper, i_helper)) {
    return;  // a late reply of a channel that closed
  }
  Remote& channel = *found;
  switch (i_frame.kind) {
    case TUNNEL_KIND_OPENED:
      if (channel.opened) {
        break;
      }
      channel.opened = true;
      queue(ports::Opened{channel.key});
      receive(channel);
      write(channel);
      break;
    case TUNNEL_KIND_WRITTEN:
      if (!channel.writing) {
        break;
      }
      channel.writing = false;
      if (channel.out.empty()) {
        queue(ports::Sent{channel.key});
      } else {
        write(channel);
      }
      break;
    case TUNNEL_KIND_DATA:
      channel.receiving = false;
      if (i_frame.payload.empty()) {
        queue(ports::Closed{channel.key, std::nullopt, std::nullopt});
        erase(channel.number);
        break;
      }
      if (channel.paused) {
        channel.held = std::move(i_frame.payload);
        break;
      }
      queue(ports::Received{channel.key, std::move(i_frame.payload)});
      receive(channel);
      break;
    case TUNNEL_KIND_FAILED:
      queue(closedWith(channel.key, std::string(reinterpret_cast<const char*>(
                                                    i_frame.payload.data()),
                                                i_frame.payload.size())));
      erase(channel.number);
      break;
    case TUNNEL_KIND_NONE:
    case TUNNEL_KIND_HELLO:
    case TUNNEL_KIND_OPEN:
    case TUNNEL_KIND_WRITE:
    case TUNNEL_KIND_RECEIVE:
    case TUNNEL_KIND_CLOSE:
    case TUNNEL_KIND_STATUS:
    case TUNNEL_KIND_LIST_DISPLAYS:
    case TUNNEL_KIND_OPEN_MIRROR:
    case TUNNEL_KIND_MIRROR_INPUT:
    case TUNNEL_KIND_REQUEST_KEY_FRAME:
    case TUNNEL_KIND_DISPLAYS:
    case TUNNEL_KIND_MIRROR_STARTED:
    case TUNNEL_KIND_MIRROR_SIZED:
    case TUNNEL_KIND_MIRROR_PACKET:
    case TUNNEL_KIND_LINK:
    case TUNNEL_KIND_MAX:
      break;  // none of a channel
  }
}

void TunnelReactor::request(const TunnelKind i_kind, const uint32_t i_number,
                            const std::span<const std::byte> i_payload) {
  if (m_adbHelper) {
    m_inner->send(*m_adbHelper,
                  TunnelFrames::encode(i_kind, i_number, i_payload));
  }
}

void TunnelReactor::receive(Remote& o_channel) {
  if (!o_channel.opened || o_channel.paused || o_channel.receiving) {
    return;
  }
  o_channel.receiving = true;
  request(TUNNEL_KIND_RECEIVE, o_channel.number,
          TunnelFrames::number(static_cast<uint32_t>(PIECE)));
}

void TunnelReactor::write(Remote& o_channel) {
  if (!o_channel.opened || o_channel.writing || o_channel.out.empty()) {
    return;
  }
  const std::vector<std::byte>& front = o_channel.out.front();
  const std::span<const std::byte> rest =
      std::span<const std::byte>(front).subspan(o_channel.outTaken);
  const std::span<const std::byte> piece =
      rest.first(std::min(rest.size(), PIECE));
  o_channel.writing = true;
  request(TUNNEL_KIND_WRITE, o_channel.number, piece);
  o_channel.outTaken += piece.size();
  if (o_channel.outTaken == front.size()) {
    o_channel.out.pop_front();
    o_channel.outTaken = 0U;
  }
}

void TunnelReactor::queue(ports::IoEvent i_event) {
  m_pending.push_back(std::move(i_event));
  m_inner->wake();
}

void TunnelReactor::erase(const uint32_t i_number) {
  std::erase_if(m_channels, [i_number](const Remote& i_one) {
    return i_one.number == i_number;
  });
}

void TunnelReactor::dropAdb(const std::string& i_why) {
  // A helper that goes on with the mirrors must free them.
  for (const Remote& channel : m_channels) {
    request(TUNNEL_KIND_CLOSE, channel.number);
  }
  m_adbHelper.reset();
  for (const Remote& channel : std::exchange(m_channels, {})) {
    queue(closedWith(channel.key, i_why));
  }
}

void TunnelReactor::dropMirrors(const std::string& i_why) {
  if (m_mirrorHelper) {
    for (const Mirror& mirror : m_mirrors) {
      m_inner->send(*m_mirrorHelper,
                    TunnelFrames::encode(TUNNEL_KIND_CLOSE, mirror.number));
    }
  }
  m_mirrorHelper.reset();
  for (const Mirror& mirror : std::exchange(m_mirrors, {})) {
    queue(closedWith(mirror.key, i_why));
  }
}

void TunnelReactor::loseHelper(const ports::ChannelKey i_helper,
                               const std::string& i_why) {
  // Reset first, so that nothing is written to it.
  if (m_adbHelper && sameKey(*m_adbHelper, i_helper)) {
    m_adbHelper.reset();
    dropAdb(i_why);
  }
  if (m_mirrorHelper && sameKey(*m_mirrorHelper, i_helper)) {
    m_mirrorHelper.reset();
    dropMirrors(i_why);
  }
  std::erase_if(m_helpers, [i_helper](const Helper& i_one) {
    return sameKey(i_one.key, i_helper);
  });
}

}  // namespace iv::platform
