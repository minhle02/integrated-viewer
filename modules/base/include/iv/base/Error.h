#pragma once

#include <cstdint>
#include <string>

namespace iv::base {

enum ErrorCode : uint8_t {
  ERROR_CODE_UNKNOWN = 0,
  ERROR_CODE_NOT_FOUND,
  ERROR_CODE_IO,
  ERROR_CODE_INVALID_ARGUMENT,
  ERROR_CODE_MAX,
};

struct Error {
  ErrorCode code = ERROR_CODE_UNKNOWN;
  std::string message;
};

}  // namespace iv::base
