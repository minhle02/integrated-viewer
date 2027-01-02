#pragma once

// What the stores of the browser's private file system share: the calls of
// BrowserOpfs.js, and reading a file. Web only.

#include <emscripten/proxying.h>
#include <pthread.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <string>
#include <utility>

#include "BrowserCall.h"
#include "iv/base/Error.h"
#include "iv/ports/ByteSource.h"

// In BrowserOpfs.js. All run on the store's thread. i_folder and i_name need to
// live only as long as the call itself, which the sleeping caller sees to.
extern "C" {

// Answers 0, or -1 if the name is taken.
void ivWebOpfsCreate(const char* const i_folder, const char* const i_name,
                     em_proxying_ctx* const i_context, double* const o_value,
                     char* const o_error);
void ivWebOpfsAppend(const char* const i_folder, const char* const i_name,
                     const void* const i_source, const uint32_t i_length,
                     em_proxying_ctx* const i_context, double* const o_value,
                     char* const o_error);
// Closes a file that was being written, and removes it if i_remove.
void ivWebOpfsClose(const char* const i_folder, const char* const i_name,
                    const int32_t i_remove, em_proxying_ctx* const i_context,
                    double* const o_value, char* const o_error);
// Answers the size, or -1 if there is no such file.
void ivWebOpfsSize(const char* const i_folder, const char* const i_name,
                   em_proxying_ctx* const i_context, double* const o_value,
                   char* const o_error);
// Answers the count of bytes read.
void ivWebOpfsRead(const char* const i_folder, const char* const i_name,
                   const double i_offset, void* const o_target,
                   const uint32_t i_length, em_proxying_ctx* const i_context,
                   double* const o_value, char* const o_error);
// Calls ivWebOpfsListed, with the name, time and size, for every file of the
// folder.
void ivWebOpfsList(const char* const i_folder, void* const o_list,
                   em_proxying_ctx* const i_context, double* const o_value,
                   char* const o_error);
// Answers 0 if the file was removed, 1 if it is held open and so left, and 2 if
// it was not there. Neither of the last two is a failure. i_isFolder: the name
// is of a folder, which goes with all that is in it.
void ivWebOpfsRemove(const char* const i_folder, const char* const i_name,
                     const int32_t i_isFolder, em_proxying_ctx* const i_context,
                     double* const o_value, char* const o_error);
// Makes the folder i_name in i_folder, which is made too. Answers 0, or -1 if
// it is there already.
void ivWebOpfsMakeFolder(const char* const i_folder, const char* const i_name,
                         em_proxying_ctx* const i_context,
                         double* const o_value, char* const o_error);
// Calls ivWebOpfsListed, with the name and two zeros, for every folder of the
// folder. One that is not there has none.
void ivWebOpfsListFolders(const char* const i_folder, void* const o_list,
                          em_proxying_ctx* const i_context,
                          double* const o_value, char* const o_error);
// Answers 1 if a writer holds the file, in this tab or another, 0 if not, and
// -1 if it is not there.
void ivWebOpfsIsWritten(const char* const i_folder, const char* const i_name,
                        em_proxying_ctx* const i_context, double* const o_value,
                        char* const o_error);
// Opens a file to append to it, made if there is none, after cutting it to
// i_keep bytes if it is longer. Answers its size.
void ivWebOpfsOpenAppend(const char* const i_folder, const char* const i_name,
                         const double i_keep, em_proxying_ctx* const i_context,
                         double* const o_value, char* const o_error);
// Holds a file, made if there is none, as a lock. Answers the lock's number,
// or -1 if another holds it.
void ivWebOpfsLock(const char* const i_folder, const char* const i_name,
                   em_proxying_ctx* const i_context, double* const o_value,
                   char* const o_error);
void ivWebOpfsUnlock(const double i_lock, em_proxying_ctx* const i_context,
                     double* const o_value, char* const o_error);
// Removes the caches whose lock is free from the folders in i_root, each of
// which holds the caches of files of one name.
void ivWebOpfsRemoveCaches(const char* const i_root,
                           em_proxying_ctx* const i_context,
                           double* const o_value, char* const o_error);

}  // extern "C"

namespace iv::platform {

// What ivWebOpfsSize answers for a file that is not there.
constexpr double OPFS_SIZE_NO_FILE = -1.0;
// What ivWebOpfsRemove answers besides 0, which is removed.
constexpr double OPFS_REMOVE_HELD = 1.0;
constexpr double OPFS_REMOVE_ABSENT = 2.0;
// The most read at once. A larger read takes several.
constexpr uint64_t OPFS_MOST_AT_ONCE = uint64_t{1} << 24U;

// A file of the private file system, as it was when opened. Its reads are
// made on the store's thread.
class OpfsByteSource final : public ports::ByteSource {
 public:
  OpfsByteSource(std::string i_folder, std::string i_name,
                 const uint64_t i_size, emscripten::ProxyingQueue& o_queue,
                 const pthread_t i_thread)
      : m_folder(std::move(i_folder)),
        m_name(std::move(i_name)),
        m_size(i_size),
        m_queue(o_queue),
        m_thread(i_thread) {}

  uint64_t size() const override { return m_size; }

  std::expected<size_t, base::Error> read(
      const uint64_t i_offset, const std::span<std::byte> o_buffer) override {
    if (i_offset >= m_size || o_buffer.empty()) {
      return 0U;
    }
    const auto wanted = static_cast<uint32_t>(std::min<uint64_t>(
        {o_buffer.size(), m_size - i_offset, OPFS_MOST_AT_ONCE}));
    const auto count = BrowserCall::make(
        m_queue, m_thread,
        [this, i_offset, o_buffer,
         wanted](const BrowserCall::Answer& i_answer) {
          // JavaScript's numbers hold offsets up to 2^53 exactly.
          ivWebOpfsRead(m_folder.c_str(), m_name.c_str(),
                        static_cast<double>(i_offset), o_buffer.data(), wanted,
                        i_answer.context, i_answer.value, i_answer.error);
        });
    if (!count) {
      return std::unexpected(count.error());
    }
    return static_cast<size_t>(*count);
  }

 private:
  std::string m_folder;
  std::string m_name;
  uint64_t m_size;  // when it was opened
  emscripten::ProxyingQueue& m_queue;
  pthread_t m_thread;
};

}  // namespace iv::platform
