#include "iv/platform/TunnelReactor.h"

#include <algorithm>
#include <format>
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

std::string textOf(const std::vector<std::byte>& i_bytes) {
  return {reinterpret_cast<const char*>(i_bytes.data()), i_bytes.size()};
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
  if (const auto* const wanted = std::get_if<ports::HelperService>(&i_to)) {
    const auto service =
        std::ranges::find(m_services, wanted->name, &Service::name);
    if (service == m_services.end()) {
      queue(closedWith(i_channel, std::format("the {} source is not connected",
                                              wanted->name)));
      return;
    }
    m_serviceChannels.push_back(
        {.key = i_channel, .number = ++m_lastNumber, .service = *service});
    m_inner->send(service->helper,
                  TunnelFrames::encode(TUNNEL_KIND_OPEN_SERVICE, m_lastNumber,
                                       std::as_bytes(std::span(wanted->name))));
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
  if (const ServiceChannel* const service = findService(i_channel)) {
    m_inner->send(
        service->service.helper,
        TunnelFrames::encode(TUNNEL_KIND_PAYLOAD, service->number, i_bytes));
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
  if (findService(i_channel) == nullptr) {
    m_inner->closeInput(i_channel);  // a channel to adb ignores it
  }
}

void TunnelReactor::pauseRead(const ports::ChannelKey i_channel) {
  if (Remote* const channel = find(i_channel)) {
    channel->paused = true;
    return;
  }
  if (findService(i_channel) == nullptr) {
    m_inner->pauseRead(i_channel);
  }
}

void TunnelReactor::resumeRead(const ports::ChannelKey i_channel) {
  Remote* const channel = find(i_channel);
  if (channel == nullptr) {
    if (findService(i_channel) == nullptr) {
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
  if (const ServiceChannel* const service = findService(i_channel)) {
    m_inner->send(service->service.helper,
                  TunnelFrames::encode(TUNNEL_KIND_CLOSE, service->number));
    std::erase_if(m_serviceChannels, [i_channel](const ServiceChannel& i_one) {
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

void TunnelReactor::serveFrom(const std::string& i_service,
                              const std::optional<ports::ChannelKey> i_helper) {
  const auto now = std::ranges::find(m_services, i_service, &Service::name);
  if (i_helper && now != m_services.end() && sameKey(*i_helper, now->helper)) {
    return;
  }
  dropService(i_service, std::format("the {} source changed", i_service));
  if (i_helper) {
    m_services.push_back({.name = i_service, .helper = *i_helper});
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

const TunnelReactor::ServiceChannel* TunnelReactor::findService(
    const ports::ChannelKey i_channel) const {
  const auto found = std::ranges::find_if(
      m_serviceChannels, [i_channel](const ServiceChannel& i_one) {
        return sameKey(i_one.key, i_channel);
      });
  return found == m_serviceChannels.end() ? nullptr : &*found;
}

void TunnelReactor::takeOfService(const ServiceChannel& i_channel,
                                  TunnelFrame&& i_frame) {
  if (i_frame.kind == TUNNEL_KIND_PAYLOAD) {
    queue(ports::Received{i_channel.key, std::move(i_frame.payload)});
  } else if (i_frame.kind == TUNNEL_KIND_FAILED) {
    queue(closedWith(i_channel.key, textOf(i_frame.payload)));
    std::erase_if(m_serviceChannels,
                  [number = i_channel.number](const ServiceChannel& i_one) {
                    return i_one.number == number;
                  });
  }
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
  const auto service = std::ranges::find(m_serviceChannels, i_frame.channel,
                                         &ServiceChannel::number);
  if (service != m_serviceChannels.end()) {
    if (sameKey(service->service.helper, i_helper)) {
      takeOfService(*service, std::move(i_frame));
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
      queue(closedWith(channel.key, textOf(i_frame.payload)));
      erase(channel.number);
      break;
    case TUNNEL_KIND_NONE:
    case TUNNEL_KIND_HELLO:
    case TUNNEL_KIND_OPEN:
    case TUNNEL_KIND_WRITE:
    case TUNNEL_KIND_RECEIVE:
    case TUNNEL_KIND_CLOSE:
    case TUNNEL_KIND_STATUS:
    case TUNNEL_KIND_OPEN_SERVICE:
    case TUNNEL_KIND_PAYLOAD:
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
  // A helper that goes on with a service must free them.
  for (const Remote& channel : m_channels) {
    request(TUNNEL_KIND_CLOSE, channel.number);
  }
  m_adbHelper.reset();
  for (const Remote& channel : std::exchange(m_channels, {})) {
    queue(closedWith(channel.key, i_why));
  }
}

void TunnelReactor::dropService(const std::string& i_service,
                                const std::string& i_why) {
  std::erase_if(m_services, [&i_service](const Service& i_one) {
    return i_one.name == i_service;
  });
  std::erase_if(m_serviceChannels, [&](const ServiceChannel& i_one) {
    if (i_one.service.name != i_service) {
      return false;
    }
    m_inner->send(i_one.service.helper,
                  TunnelFrames::encode(TUNNEL_KIND_CLOSE, i_one.number));
    queue(closedWith(i_one.key, i_why));
    return true;
  });
}

void TunnelReactor::loseHelper(const ports::ChannelKey i_helper,
                               const std::string& i_why) {
  // Nothing is written to it any more.
  if (m_adbHelper && sameKey(*m_adbHelper, i_helper)) {
    m_adbHelper.reset();
    dropAdb(i_why);
  }
  std::erase_if(m_services, [i_helper](const Service& i_one) {
    return sameKey(i_one.helper, i_helper);
  });
  std::erase_if(m_serviceChannels, [&](const ServiceChannel& i_one) {
    if (!sameKey(i_one.service.helper, i_helper)) {
      return false;
    }
    queue(closedWith(i_one.key, i_why));
    return true;
  });
  std::erase_if(m_helpers, [i_helper](const Helper& i_one) {
    return sameKey(i_one.key, i_helper);
  });
}

}  // namespace iv::platform
