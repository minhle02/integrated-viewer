#include "iv/kvstorage/Names.h"

#include <cstddef>

namespace iv::kvstorage {
namespace {

constexpr std::string_view VERSION_KEY = "version";
constexpr std::string_view BAD_SUFFIX = ".bad";

bool isLower(const char i_char) { return i_char >= 'a' && i_char <= 'z'; }
bool isUpper(const char i_char) { return i_char >= 'A' && i_char <= 'Z'; }
bool isDigit(const char i_char) { return i_char >= '0' && i_char <= '9'; }

}  // namespace

bool Names::isSection(const std::string_view i_name) {
  if (i_name.empty() || i_name.ends_with(BAD_SUFFIX)) {
    return false;
  }
  bool partIsEmpty = true;
  for (const char letter : i_name) {
    if (letter == '.') {
      if (partIsEmpty) {
        return false;
      }
      partIsEmpty = true;
      continue;
    }
    if (!isLower(letter) && !isDigit(letter) && letter != '-') {
      return false;
    }
    partIsEmpty = false;
  }
  return !partIsEmpty;
}

bool Names::isKey(const std::string_view i_name) {
  if (i_name.empty()) {
    return false;
  }
  for (const char letter : i_name) {
    if (!isLower(letter) && !isUpper(letter) && !isDigit(letter) &&
        letter != '_' && letter != '-') {
      return false;
    }
  }
  return true;
}

std::string_view Names::versionKey() { return VERSION_KEY; }

std::string_view Names::badSuffix() { return BAD_SUFFIX; }

}  // namespace iv::kvstorage
