#include "iv/adb/Handshake.h"

#include <algorithm>
#include <cassert>
#include <utility>

#include "HexLength.h"

namespace iv::adb {
namespace {

constexpr size_t STATUS_SIZE = 4U;  // "OKAY" or "FAIL"

}  // namespace

Handshake::Handshake(std::vector<std::string> i_services)
    : m_services(std::move(i_services)) {
  prepare();
}

std::span<const std::byte> Handshake::request() const {
  if (m_phase != PHASE_SEND) {
    return {};
  }
  return std::as_bytes(std::span(m_request));
}

void Handshake::requestSent() {
  assert(m_phase == PHASE_SEND);
  m_phase = PHASE_STATUS;
}

std::expected<size_t, base::Error> Handshake::feed(
    const std::span<const std::byte> i_bytes) {
  std::span<const std::byte> rest = i_bytes;
  while (!rest.empty() && m_phase != PHASE_FAILED) {
    if (m_phase == PHASE_STATUS) {
      if (!collect(rest, STATUS_SIZE)) {
        break;
      }
      if (m_reply == "OKAY") {
        m_reply.clear();
        ++m_index;
        prepare();
      } else if (m_reply == "FAIL") {
        m_reply.clear();
        m_phase = PHASE_FAIL_LENGTH;
      } else {
        fail("the adb server's reply is not understood");
      }
    } else if (m_phase == PHASE_FAIL_LENGTH) {
      if (!collect(rest, HexLength::DIGITS)) {
        break;
      }
      const auto size = HexLength::parse(m_reply);
      m_reply.clear();
      if (!size) {
        fail("the adb server's reply is not understood");
      } else if (*size == 0U) {
        fail("the adb server refused, without saying why");
      } else {
        m_messageSize = *size;
        m_phase = PHASE_FAIL_MESSAGE;
      }
    } else if (m_phase == PHASE_FAIL_MESSAGE) {
      if (collect(rest, m_messageSize)) {
        fail(std::move(m_reply));
      }
    } else {
      break;  // done, or the next request has to be written first
    }
  }
  if (m_phase == PHASE_FAILED) {
    return std::unexpected(m_error);
  }
  return i_bytes.size() - rest.size();
}

bool Handshake::isDone() const { return m_phase == PHASE_DONE; }

void Handshake::prepare() {
  if (m_index >= m_services.size()) {
    m_phase = PHASE_DONE;
    return;
  }
  const std::string& service = m_services[m_index];
  if (service.size() > HexLength::LARGEST) {
    fail("a service name is too long");
    return;
  }
  m_request = HexLength::write(service.size()) + service;
  m_phase = PHASE_SEND;
}

bool Handshake::collect(std::span<const std::byte>& o_bytes,
                        const size_t i_size) {
  const size_t count = std::min(i_size - m_reply.size(), o_bytes.size());
  for (const std::byte byte : o_bytes.first(count)) {
    m_reply.push_back(static_cast<char>(byte));
  }
  o_bytes = o_bytes.subspan(count);
  return m_reply.size() == i_size;
}

void Handshake::fail(std::string i_message) {
  m_error = base::Error{base::ERROR_CODE_IO, std::move(i_message)};
  m_phase = PHASE_FAILED;
}

}  // namespace iv::adb
