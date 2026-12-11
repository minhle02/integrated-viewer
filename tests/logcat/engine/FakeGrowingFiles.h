#pragma once

// The captures of a test of the engine: files in memory that grow as the test
// writes them. Everything happens on the test's thread, so nothing is timed.

#include <cstddef>
#include <cstdint>
#include <expected>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <utility>

#include "MemoryByteSource.h"
#include "iv/logcat/core/LineAssembler.h"
#include "iv/ports/FileSystem.h"
#include "iv/ports/GrowingFiles.h"

namespace iv::logcat {

// As CaptureService does for the engine: only whole lines enter a file, and a
// file is followed by who asks first.
class FakeGrowingFiles final : public ports::FileSystem,
                               public ports::GrowingFiles {
 public:
  // A new capture of that name, which send then writes.
  ports::FileRef add(const std::string& i_name) {
    m_name = i_name;
    m_assembler = LineAssembler{};
    m_files[i_name] = File{};
    return {ports::VOLUME_ID_CAPTURES, i_name};
  }

  // send and end write to this capture from now on.
  void writeTo(const std::string& i_name) {
    m_name = i_name;
    m_assembler = LineAssembler{};
  }

  void send(const std::string& i_bytes) {
    m_assembler.add(std::as_bytes(std::span(i_bytes)));
    append(m_assembler.lines());
    m_assembler.takeLines();
    tell();
  }

  // Writes the line that has no end, and says that no more will come.
  void end() {
    append(m_assembler.unfinished());
    m_files[m_name].extent.ended = true;
    tell();
  }

  // Of the capture written to.
  const std::string& content() const { return m_files.at(m_name).content; }

  bool isFollowed() const { return m_follower != nullptr; }

  std::optional<ports::FileExtent> follow(
      const ports::FileRef& i_file,
      ports::GrowthListener& i_listener) override {
    const std::string name = i_file.path.string();
    const auto found = m_files.find(name);
    if (found == m_files.end() || !m_asked.insert(name).second) {
      return std::nullopt;
    }
    m_followed = name;
    m_follower = &i_listener;
    return found->second.extent;
  }

  void unfollow(ports::GrowthListener& i_listener) override {
    if (m_follower == &i_listener) {
      m_follower = nullptr;
    }
  }

  std::expected<std::unique_ptr<ports::ByteSource>, base::Error> open(
      const ports::FileRef& i_file) override {
    const auto found = m_files.find(i_file.path.string());
    if (found == m_files.end()) {
      return std::unexpected(
          base::Error{base::ERROR_CODE_NOT_FOUND, "no such file"});
    }
    return std::make_unique<MemoryByteSource>(found->second.content);
  }

  // A file's name, as a store of captures says it.
  std::expected<std::string, base::Error> identity(
      const ports::FileRef& i_file) override {
    return i_file.path.string();
  }

 private:
  struct File {
    std::string content;
    ports::FileExtent extent;
  };

  void append(const std::span<const std::byte> i_bytes) {
    File& file = m_files[m_name];
    for (const std::byte byte : i_bytes) {
      file.content.push_back(static_cast<char>(byte));
    }
    file.extent.size = file.content.size();
  }

  void tell() {
    if (m_follower != nullptr && m_followed == m_name) {
      m_follower->grew(m_files[m_name].extent);
    }
  }

  std::map<std::string, File> m_files;
  std::set<std::string> m_asked;
  std::string m_name;  // of the capture written to
  LineAssembler m_assembler;
  std::string m_followed;
  ports::GrowthListener* m_follower = nullptr;
};

}  // namespace iv::logcat
