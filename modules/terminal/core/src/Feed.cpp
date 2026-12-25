#include "iv/terminal/core/Feed.h"

#include <functional>
#include <utility>

namespace iv::terminal {

Feed::Feed(const size_t i_limit) : m_limit(i_limit) {}

void Feed::onFill(std::function<void(bool)> i_fill) {
  const std::lock_guard lock(m_mutex);
  m_fill = std::move(i_fill);
}

PushResult Feed::push(const uint64_t i_ticket,
                      const std::span<const std::byte> i_bytes) {
  const std::lock_guard lock(m_mutex);
  if (m_closed || i_ticket < m_floor) {
    return {false, false, false};
  }
  const bool wasEmpty = m_pieces.empty();
  Piece piece;
  piece.ticket = i_ticket;
  piece.bytes.assign(i_bytes.begin(), i_bytes.end());
  m_bytes += piece.bytes.size();
  m_pieces.push_back(std::move(piece));
  const bool full = m_bytes >= m_limit;
  if (full && !m_full) {
    m_full = true;
    if (m_fill) {
      m_fill(true);
    }
  }
  return {true, wasEmpty, full};
}

void Feed::note(const uint64_t i_ticket, std::string i_text,
                const bool i_error) {
  const std::lock_guard lock(m_mutex);
  if (m_closed || i_ticket < m_floor) {
    return;
  }
  Piece piece;
  piece.kind = PIECE_KIND_NOTE;
  piece.ticket = i_ticket;
  piece.text = std::move(i_text);
  piece.error = i_error;
  m_pieces.push_back(std::move(piece));
}

void Feed::reset(const uint64_t i_ticket) {
  {
    const std::lock_guard lock(m_mutex);
    m_pieces.clear();
    m_bytes = 0U;
    m_floor = i_ticket;
    Piece piece;
    piece.kind = PIECE_KIND_RESET;
    piece.ticket = i_ticket;
    m_pieces.push_back(std::move(piece));
    tellRoom();
  }
}

void Feed::close() {
  const std::lock_guard lock(m_mutex);
  m_closed = true;
}

void Feed::tellRoom() {
  if (!m_full || m_bytes >= m_limit) {
    return;
  }
  m_full = false;
  if (m_fill) {
    m_fill(false);
  }
}

std::vector<Piece> Feed::take(const size_t i_maxBytes) {
  std::vector<Piece> out;
  size_t taken = 0U;
  {
    const std::lock_guard lock(m_mutex);
    while (!m_pieces.empty()) {
      const size_t size = m_pieces.front().bytes.size();
      if (!out.empty() && taken + size > i_maxBytes) {
        break;
      }
      taken += size;
      m_bytes -= size;
      out.push_back(std::move(m_pieces.front()));
      m_pieces.pop_front();
    }
    tellRoom();
  }
  return out;
}

bool Feed::waiting() const {
  const std::lock_guard lock(m_mutex);
  return !m_pieces.empty();
}

}  // namespace iv::terminal
