#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <string>
#include <vector>

#include "iv/base/Error.h"

namespace iv::adb {

// The exchange that comes before a service's data: each service is asked for in
// turn, and the server answers OKAY, or FAIL with the reason. It does no I/O.
//
// Write request() while it is not empty and call requestSent, then feed what
// arrives, until isDone.
class Handshake {
 public:
  // i_services in the order to ask for them, such as "host:transport:SERIAL"
  // and then "exec:logcat".
  explicit Handshake(std::vector<std::string> i_services);

  // What to write now. Empty while a reply is awaited, and when done.
  std::span<const std::byte> request() const;
  void requestSent();

  /**
   * @brief Takes what arrived from the server.
   *
   * @return How many bytes of i_bytes belonged to the handshake: the rest is
   *         the service's data, or is to be fed again after the next request.
   *         An error is the server's reason, or a reply that is not
   *         understood. Every later call gives the same error.
   */
  std::expected<size_t, base::Error> feed(
      const std::span<const std::byte> i_bytes);

  bool isDone() const;

 private:
  enum Phase : uint8_t {
    PHASE_SEND = 0,
    PHASE_STATUS,
    PHASE_FAIL_LENGTH,
    PHASE_FAIL_MESSAGE,
    PHASE_DONE,
    PHASE_FAILED,
    PHASE_MAX,
  };

  // Makes the request for the service at m_index, or ends the handshake.
  void prepare();

  // Moves bytes from o_bytes into m_reply until it holds i_size of them. False
  // if there were not enough.
  bool collect(std::span<const std::byte>& o_bytes, const size_t i_size);

  void fail(std::string i_message);

  std::vector<std::string> m_services;
  size_t m_index = 0U;    // the service being asked for
  std::string m_request;  // that service, with its length
  std::string m_reply;    // the part of the reply being collected
  size_t m_messageSize = 0U;
  base::Error m_error;
  Phase m_phase = PHASE_SEND;
};

}  // namespace iv::adb
