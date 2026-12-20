#pragma once

#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <mutex>
#include <span>
#include <string>
#include <vector>

namespace iv::terminal {

enum PieceKind : uint8_t {
  PIECE_KIND_BYTES = 0,  // what the shell wrote
  PIECE_KIND_NOTE,       // a line of the app
  PIECE_KIND_RESET,      // the screen is cleared before what follows
  PIECE_KIND_MAX,
};

// The answer to a push.
struct PushResult {
  bool accepted = false;
  // Nothing waited before this push: whoever shows the output must be woken.
  // When something waited, it is going to take this too.
  bool wasEmpty = false;
};

// One thing that waits to be shown.
struct Piece {
  PieceKind kind = PIECE_KIND_BYTES;
  uint64_t ticket = 0U;
  std::vector<std::byte> bytes;  // with PIECE_KIND_BYTES
  std::string text;              // with PIECE_KIND_NOTE
  bool error = false;
};

// What the shell wrote, and the notes of the app, in the order they come, on
// the way from the thread that reads the shell to the UI thread. Any thread may
// call it.
class Feed {
 public:
  // i_limit is how many bytes of output may wait. A push beyond it waits, so
  // that no output is lost.
  explicit Feed(const size_t i_limit);

  // Adds output of the shell of i_ticket. It waits while the feed is full.
  // Not accepted, and nothing is added, if the ticket is older than the last
  // reset, or the feed is closed. A reset or a close ends the wait.
  PushResult push(const uint64_t i_ticket,
                  const std::span<const std::byte> i_bytes);

  // Adds a line of the app. It does not wait.
  void note(const uint64_t i_ticket, std::string i_text, const bool i_error);

  // Drops what waits, and makes the screen clear at the next take. Later
  // pushes of an older ticket are dropped.
  void reset(const uint64_t i_ticket);

  // Ends every wait of push, and makes later pushes fail.
  void close();

  // The oldest pieces, up to i_maxBytes of output. The first piece is given
  // even if it is larger.
  std::vector<Piece> take(const size_t i_maxBytes);

  // Whether pieces wait.
  bool waiting() const;

 private:
  size_t m_limit;
  mutable std::mutex m_mutex;
  std::condition_variable m_room;
  std::deque<Piece> m_pieces;
  size_t m_bytes = 0U;
  uint64_t m_floor = 0U;
  bool m_closed = false;
};

}  // namespace iv::terminal
