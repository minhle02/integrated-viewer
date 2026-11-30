#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <memory>
#include <span>
#include <string>
#include <utility>

#include "ManualExecutor.h"
#include "iv/logcat/engine/Engine.h"

namespace iv::logcat {
namespace {

// Returns at most 3 bytes per read, so the engine has to handle short reads.
class FakeByteSource final : public ports::ByteSource {
 public:
  explicit FakeByteSource(std::string i_content)
      : m_content(std::move(i_content)) {}

  uint64_t size() const override { return m_content.size(); }

  std::expected<size_t, base::Error> read(
      const uint64_t i_offset, const std::span<std::byte> o_buffer) override {
    if (i_offset >= m_content.size()) {
      return 0U;
    }
    const size_t offset = static_cast<size_t>(i_offset);
    const size_t count =
        std::min({size_t{3}, o_buffer.size(), m_content.size() - offset});
    const auto bytes = std::as_bytes(std::span(m_content));
    std::ranges::copy(bytes.subspan(offset, count), o_buffer.begin());
    return count;
  }

 private:
  std::string m_content;
};

class FakeFileSystem final : public ports::FileSystem {
 public:
  std::expected<std::unique_ptr<ports::ByteSource>, base::Error> open(
      const std::filesystem::path& i_path) override {
    if (i_path != "fake.log") {
      return std::unexpected(
          base::Error{base::ERROR_CODE_NOT_FOUND, "no such file"});
    }
    return std::make_unique<FakeByteSource>("first\nsecond\nthird");
  }
};

TEST_CASE("Engine summarizes a file through its ports") {
  FakeFileSystem files;
  ManualExecutor executor;
  const Engine engine(Ports{files, executor});

  const auto summary = engine.summarize("fake.log");

  REQUIRE(summary.has_value());
  REQUIRE(summary->byteCount == 18U);
  REQUIRE(summary->lineCount == 3U);
}

TEST_CASE("Engine passes on a port error") {
  FakeFileSystem files;
  ManualExecutor executor;
  const Engine engine(Ports{files, executor});

  const auto summary = engine.summarize("missing.log");

  REQUIRE_FALSE(summary.has_value());
  REQUIRE(summary.error().code == base::ERROR_CODE_NOT_FOUND);
}

}  // namespace
}  // namespace iv::logcat
