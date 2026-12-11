#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <vector>

#include "CaptureTail.h"

namespace iv::logcat {
namespace {

// A source that only records how far it was told to read.
class ToldSource final : public UnitSource {
 public:
  std::expected<std::optional<Unit>, FileError> next(
      std::vector<std::byte>& /*o_buffer*/) override {
    return std::nullopt;
  }
  void extendTo(const uint64_t i_size) override { m_size = i_size; }
  void end() override { m_ended = true; }

  uint64_t size() const { return m_size; }
  bool ended() const { return m_ended; }

 private:
  uint64_t m_size = 0U;
  bool m_ended = false;
};

TEST_CASE("CaptureTail waits while all of the capture is read") {
  ToldSource source;
  CaptureTail tail(ports::FileExtent{0U, false});
  CHECK(tail.step() == CAPTURE_STEP_WAIT);

  tail.grow(ports::FileExtent{100U, false});
  CHECK(tail.step() == CAPTURE_STEP_READ);

  tail.extend(source);
  CHECK(source.size() == 100U);
  CHECK_FALSE(source.ended());
  tail.drained();
  CHECK(tail.step() == CAPTURE_STEP_WAIT);
}

TEST_CASE("CaptureTail reads once more when the capture ends") {
  ToldSource source;
  CaptureTail tail(ports::FileExtent{100U, false});
  tail.extend(source);
  tail.drained();

  tail.grow(ports::FileExtent{100U, true});
  CHECK(tail.step() == CAPTURE_STEP_READ);

  tail.extend(source);
  CHECK(source.ended());
  tail.drained();
  CHECK(tail.step() == CAPTURE_STEP_DONE);
}

TEST_CASE("CaptureTail catches up with what there was when it began") {
  CaptureTail tail(ports::FileExtent{100U, false});
  tail.grow(ports::FileExtent{200U, false});

  CHECK(tail.isCatchingUp(99U));
  CHECK_FALSE(tail.isCatchingUp(100U));

  tail.failed();
  CHECK_FALSE(tail.isCatchingUp(0U));
}

}  // namespace
}  // namespace iv::logcat
