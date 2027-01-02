#include "iv/platform/BrowserFileDrop.h"

#include <emscripten/em_macros.h>

#include <utility>

extern "C" {

// In BrowserFileDrop.js. Starts the calls below with i_drop, and ends them.
void ivWebDropAttach(void* i_drop);
void ivWebDropDetach();

EMSCRIPTEN_KEEPALIVE void ivWebDragMoved(void* const o_drop, const double i_x,
                                         const double i_y) {
  static_cast<iv::platform::BrowserFileDrop*>(o_drop)->moved(
      {static_cast<float>(i_x), static_cast<float>(i_y)});
}

EMSCRIPTEN_KEEPALIVE void ivWebDragEnded(void* const o_drop) {
  static_cast<iv::platform::BrowserFileDrop*>(o_drop)->ended();
}

EMSCRIPTEN_KEEPALIVE int32_t ivWebDropBegan(void* const o_drop,
                                            const double i_x,
                                            const double i_y) {
  return static_cast<iv::platform::BrowserFileDrop*>(o_drop)->begin(
             {static_cast<float>(i_x), static_cast<float>(i_y)})
             ? 1
             : 0;
}

EMSCRIPTEN_KEEPALIVE void ivWebDroppedFile(void* const o_drop,
                                           const uint32_t i_browserId,
                                           const char* const i_name,
                                           const double i_size,
                                           const double i_modifiedMs) {
  static_cast<iv::platform::BrowserFileDrop*>(o_drop)->addFile(
      {i_browserId, static_cast<uint64_t>(i_size),
       static_cast<int64_t>(i_modifiedMs)},
      i_name);
}

EMSCRIPTEN_KEEPALIVE void ivWebDroppedFolder(void* const o_drop,
                                             const char* const i_name) {
  static_cast<iv::platform::BrowserFileDrop*>(o_drop)->addFolder(i_name);
}

EMSCRIPTEN_KEEPALIVE void ivWebDropDone(void* const o_drop) {
  static_cast<iv::platform::BrowserFileDrop*>(o_drop)->finish();
}

}  // extern "C"

namespace iv::platform {

BrowserFileDrop::BrowserFileDrop(PickedFiles& o_files, Accepts i_accepts,
                                 Done i_done, std::function<void()> i_wake)
    : m_files(o_files),
      m_accepts(std::move(i_accepts)),
      m_done(std::move(i_done)),
      m_wake(std::move(i_wake)) {
  ivWebDropAttach(this);
}

BrowserFileDrop::~BrowserFileDrop() { ivWebDropDetach(); }

void BrowserFileDrop::moved(const BrowserPlace i_at) {
  // A browser also tells of a drag that stays where it is.
  if (m_at && m_at->x == i_at.x && m_at->y == i_at.y) {
    return;
  }
  m_at = i_at;
  m_wake();
}

void BrowserFileDrop::ended() {
  if (m_at) {
    m_at.reset();
    m_wake();
  }
}

bool BrowserFileDrop::begin(const BrowserPlace i_at) {
  m_drop = {};
  return m_accepts(i_at);
}

void BrowserFileDrop::addFile(const PickedFile i_file,
                              const std::string& i_name) {
  m_drop.files.push_back(m_files.add(i_file, i_name));
}

void BrowserFileDrop::addFolder(const std::string& i_name) {
  m_drop.folders.emplace_back(i_name);
}

void BrowserFileDrop::finish() {
  m_done(std::exchange(m_drop, {}));
  m_wake();
}

}  // namespace iv::platform
