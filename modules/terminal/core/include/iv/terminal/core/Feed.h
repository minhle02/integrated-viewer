#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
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
  // The feed holds its limit or more: push no more until it tells of room.
  bool full = false;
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
// the way from the loop that reads the shell to the UI thread. Any thread may
// call it. No call waits.
class Feed {
 public:
  // i_limit is how many bytes of output should wait at most. A push beyond it
  // is still taken, so that no output is lost, and says that the feed is full.
  explicit Feed(const size_t i_limit);

  // i_fill is called with true when the feed becomes full, and with false when
  // it has room again, by the thread that pushes, takes or resets. It is
  // called with the feed's lock held, so the calls come in order: it must not
  // call the feed, and must not throw. None stops the calls.
  void onFill(std::function<void(bool)> i_fill);

  // Adds output of the shell of i_ticket. Not accepted, and nothing is added,
  // if the ticket is older than the last reset, or the feed is closed.
  PushResult push(const uint64_t i_ticket,
                  const std::span<const std::byte> i_bytes);

  // Adds a line of the app. It does not wait.
  void note(const uint64_t i_ticket, std::string i_text, const bool i_error);

  // Drops what waits, and makes the screen clear at the next take. Later
  // pushes of an older ticket are dropped.
  void reset(const uint64_t i_ticket);

  // Makes later pushes fail.
  void close();

  // The oldest pieces, up to i_maxBytes of output. The first piece is given
  // even if it is larger.
  std::vector<Piece> take(const size_t i_maxBytes);

  // Whether pieces wait.
  bool waiting() const;

 private:
  // Tells of room, if the feed was full and has room now. The lock is held.
  void tellRoom();

  size_t m_limit;
  mutable std::mutex m_mutex;
  std::function<void(bool)> m_fill;
  std::deque<Piece> m_pieces;
  size_t m_bytes = 0U;
  uint64_t m_floor = 0U;
  bool m_closed = false;
  bool m_full = false;  // told so, and there has been no room since
};

}  // namespace iv::terminal
