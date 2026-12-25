#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include "iv/io/Reply.h"
#include "iv/logcat/capture/IngestUpdate.h"
#include "iv/ports/Executor.h"
#include "iv/ports/FileRef.h"
#include "iv/ports/TempFile.h"
#include "iv/ports/TempFileStore.h"

namespace iv::logcat {

// The file work of IngestUpdate, on the file worker. Each task ends with one
// message to the ingest, which gives the file back if the task had it.

// Makes the file of a stream.
class IngestMakeTask final : public ports::Task {
 public:
  IngestMakeTask(io::Reply<IngestMsg> i_reply, uint32_t i_capture,
                 ports::TempFileStore& o_store);
  ports::TaskPriority priority() const override {
    return ports::TASK_PRIORITY_NORMAL;
  }
  void run() noexcept override;

 private:
  io::Reply<IngestMsg> m_reply;
  uint32_t m_capture;
  ports::TempFileStore& m_store;
};

// Appends bytes to the file.
class IngestWriteTask final : public ports::Task {
 public:
  IngestWriteTask(io::Reply<IngestMsg> i_reply, uint32_t i_capture,
                  std::unique_ptr<ports::TempFile> i_file,
                  std::vector<std::byte> i_bytes);
  ports::TaskPriority priority() const override {
    return ports::TASK_PRIORITY_NORMAL;
  }
  void run() noexcept override;

 private:
  io::Reply<IngestMsg> m_reply;
  uint32_t m_capture;
  std::unique_ptr<ports::TempFile> m_file;
  std::vector<std::byte> m_bytes;
};

// Looks for the first line of a join in the other capture.
class IngestLookTask final : public ports::Task {
 public:
  IngestLookTask(io::Reply<IngestMsg> i_reply, uint32_t i_capture,
                 ports::TempFileStore& o_store, ports::FileRef i_from,
                 std::vector<std::byte> i_line, uint64_t i_seen);
  ports::TaskPriority priority() const override {
    return ports::TASK_PRIORITY_NORMAL;
  }
  void run() noexcept override;

 private:
  io::Reply<IngestMsg> m_reply;
  uint32_t m_capture;
  ports::TempFileStore& m_store;
  ports::FileRef m_from;
  std::vector<std::byte> m_line;
  uint64_t m_seen;
};

// Copies the other capture of a join into the file.
class IngestCopyTask final : public ports::Task {
 public:
  IngestCopyTask(io::Reply<IngestMsg> i_reply, uint32_t i_capture,
                 std::unique_ptr<ports::TempFile> i_file,
                 ports::TempFileStore& o_store, ports::FileRef i_from,
                 std::optional<uint64_t> i_end);
  ports::TaskPriority priority() const override {
    return ports::TASK_PRIORITY_NORMAL;
  }
  void run() noexcept override;

 private:
  io::Reply<IngestMsg> m_reply;
  uint32_t m_capture;
  std::unique_ptr<ports::TempFile> m_file;
  ports::TempFileStore& m_store;
  ports::FileRef m_from;
  std::optional<uint64_t> m_end;
};

// Lets the file go, which removes it if it is empty. A browser's store may not
// be used from the page's main thread, where the loop runs.
class IngestReleaseTask final : public ports::Task {
 public:
  IngestReleaseTask(io::Reply<IngestMsg> i_reply, uint32_t i_capture,
                    std::unique_ptr<ports::TempFile> i_file);
  ports::TaskPriority priority() const override {
    return ports::TASK_PRIORITY_NORMAL;
  }
  void run() noexcept override;

 private:
  io::Reply<IngestMsg> m_reply;
  uint32_t m_capture;
  std::unique_ptr<ports::TempFile> m_file;
};

}  // namespace iv::logcat
