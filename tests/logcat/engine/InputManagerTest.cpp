#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "FunctionHandler.h"
#include "InputManager.h"
#include "iv/ports/FileRefs.h"

namespace iv::logcat {
namespace {

// Everything waiting in a looper.
std::vector<Request> waitingIn(Looper& o_looper) {
  std::vector<Request> requests;
  FunctionHandler handler(
      [&](const Request& i_request) { requests.push_back(i_request); });
  while (o_looper.loopOnce(handler)) {
  }
  return requests;
}

TEST_CASE("InputManager posts valid requests in order") {
  Looper looper;
  InputManager input(looper);

  CHECK(input
            .post(OpenFiles{ports::FileRefs::of(ports::VOLUME_ID_FILES,
                                                {"a.log", "b.log"})})
            .has_value());
  CHECK(input.post(FetchRows{uint64_t{7}, 10U}).has_value());
  CHECK(input.post(FetchRows{LineId{1U, 2U}, 10U}).has_value());
  CHECK(input.post(CloseSession{}).has_value());
  CHECK(input.post(FetchRows{uint64_t{0}, 10000U}).has_value());

  const std::vector<Request> requests = waitingIn(looper);
  REQUIRE(requests.size() == 5U);
  CHECK(std::holds_alternative<OpenFiles>(requests[0]));
  CHECK(std::get<OpenFiles>(requests[0]).files.size() == 2U);
  CHECK(std::get<uint64_t>(std::get<FetchRows>(requests[1]).start) == 7U);
  const LineId line = std::get<LineId>(std::get<FetchRows>(requests[2]).start);
  CHECK(line.segment == 1U);
  CHECK(line.line == 2U);
  CHECK(std::holds_alternative<CloseSession>(requests[3]));
}

TEST_CASE("InputManager rejects a request that cannot be right") {
  Looper looper;
  InputManager input(looper);

  const auto noFiles = input.post(OpenFiles{});
  const auto noRows = input.post(FetchRows{uint64_t{0}, 0U});
  const auto tooMany = input.post(FetchRows{uint64_t{0}, 10001U});

  REQUIRE_FALSE(noFiles.has_value());
  CHECK(noFiles.error().error.code == base::ERROR_CODE_INVALID_ARGUMENT);
  REQUIRE_FALSE(noRows.has_value());
  CHECK(noRows.error().error.code == base::ERROR_CODE_INVALID_ARGUMENT);
  REQUIRE_FALSE(tooMany.has_value());
  CHECK(tooMany.error().error.code == base::ERROR_CODE_INVALID_ARGUMENT);
  CHECK(waitingIn(looper).empty());
}

}  // namespace
}  // namespace iv::logcat
