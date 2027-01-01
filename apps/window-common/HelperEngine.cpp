#include "HelperEngine.h"

#include <algorithm>
#include <cstdint>
#include <format>
#include <utility>

namespace iv::apps {
namespace {

// The most bytes that one frame hands over. The next frame goes on.
constexpr size_t MOST_IN_FRAME = size_t{16} << 20U;

// The length in front of a message, the least byte first.
using Length = std::array<std::byte, 4U>;

Length lengthOf(const size_t i_size) {
  Length length{};
  for (size_t at = 0U; at < length.size(); ++at) {
    length.at(at) = static_cast<std::byte>((i_size >> (at * 8U)) & 0xFFU);
  }
  return length;
}

size_t sizeOf(const Length& i_length) {
  size_t size = 0U;
  for (size_t at = 0U; at < i_length.size(); ++at) {
    size |= std::to_integer<size_t>(i_length.at(at)) << (at * 8U);
  }
  return size;
}

std::string_view textOf(const std::span<const std::byte> i_bytes) {
  return {reinterpret_cast<const char*>(i_bytes.data()), i_bytes.size()};
}

}  // namespace

void HelperEngine::Link::send(const std::span<const std::byte> i_message) {
  m_helper.write(textOf(lengthOf(i_message.size())));
  m_helper.write(textOf(i_message));
}

HelperEngine::HelperEngine(std::shared_ptr<plugin::DeviceStream> i_helper,
                           Log i_log, std::function<void()> i_wake)
    : m_helper(std::move(i_helper)),
      m_log(std::move(i_log)),
      m_wake(std::move(i_wake)),
      m_link(*m_helper),
      m_bridge(m_link, m_wake) {}

HelperEngine::~HelperEngine() { m_helper->close(); }

std::optional<std::string> HelperEngine::poll() {
  // Before the output: once it has ended, no more comes to wait.
  const bool hasEnded = m_helper->phase() == plugin::STREAM_PHASE_ENDED;
  size_t handed = 0U;
  while (m_helper->waiting(plugin::STREAM_CHANNEL_STDOUT) > 0U) {
    if (handed >= MOST_IN_FRAME) {
      m_wake();
      return std::nullopt;
    }
    const std::string bytes = m_helper->take(plugin::STREAM_CHANNEL_STDOUT,
                                             plugin::DeviceStream::MOST_READ);
    handed += bytes.size();
    if (!receive(std::as_bytes(std::span(bytes)))) {
      logErrors();
      return "a message of the helper is too long";
    }
  }
  logErrors();
  if (auto why = m_bridge.lostWhy()) {
    return why;
  }
  return hasEnded ? std::optional(endOfHelper()) : std::nullopt;
}

bool HelperEngine::receive(std::span<const std::byte> i_bytes) {
  while (!i_bytes.empty()) {
    if (m_lengthCount < m_length.size()) {
      m_length.at(m_lengthCount) = i_bytes.front();
      ++m_lengthCount;
      i_bytes = i_bytes.subspan(1U);
    }
    if (m_lengthCount < m_length.size()) {
      continue;
    }
    const size_t size = sizeOf(m_length);
    if (size > LONGEST) {
      return false;
    }
    // Its own memory for each message, as the wire reads it where it is, and
    // needs it aligned.
    const size_t count = std::min(size - m_message.size(), i_bytes.size());
    const auto part = i_bytes.first(count);
    m_message.insert(m_message.end(), part.begin(), part.end());
    i_bytes = i_bytes.subspan(count);
    if (m_message.size() == size) {
      m_bridge.received(m_message);
      m_message = {};
      m_lengthCount = 0U;
    }
  }
  return true;
}

void HelperEngine::logErrors() {
  while (const std::optional<std::string> line =
             m_helper->takeLine(plugin::STREAM_CHANNEL_STDERR)) {
    if (!line->empty()) {
      m_lastError = *line;
    }
    m_log(*line);
  }
}

std::string HelperEngine::endOfHelper() const {
  if (!m_lastError.empty()) {
    return m_lastError;
  }
  if (std::string message = m_helper->message(); !message.empty()) {
    return message;
  }
  const std::optional<int32_t> code = m_helper->exitCode();
  return code ? std::format("the helper ended with {}", *code)
              : std::string("the helper ended");
}

}  // namespace iv::apps
