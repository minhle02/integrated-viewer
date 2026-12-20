#include "iv/platform/BrowserKvBackend.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <utility>

#include "iv/base/Log.h"

extern "C" {

// In BrowserKv.js. They run on the main thread, and from another thread they
// are called there. Strings are UTF-8 with a 0 at the end. A result of -1 is
// "not there", and -2 is "the browser refused".

// Writes the names of the entries that start with i_prefix, without the prefix,
// each followed by a line break, if they fit. Gives their length in bytes, with
// no 0.
int32_t ivWebKvList(const char* i_prefix, char* o_buffer, int32_t i_capacity);
// Writes the value of an entry, if it fits. Gives its length in bytes.
int32_t ivWebKvGet(const char* i_key, char* o_buffer, int32_t i_capacity);
// Gives 0, or -2 and the reason in o_error, which has i_errorCapacity bytes.
int32_t ivWebKvSet(const char* i_key, const char* i_text, int32_t i_length,
                   char* o_error, int32_t i_errorCapacity);
// Moves a value to another entry. Gives 0, -1 or -2.
int32_t ivWebKvMove(const char* i_from, const char* i_to);

}  // extern "C"

namespace iv::platform {
namespace {

constexpr size_t FIRST_TRY_BYTES = 4096U;
constexpr size_t ERROR_BYTES = 128U;
// A value that grows between two calls is asked for again.
constexpr size_t MOST_TRIES = 4U;
constexpr std::string_view BAD_SUFFIX = ".bad";

base::Error refused(const std::string_view i_what,
                    const std::string_view i_key) {
  return base::Error{base::ERROR_CODE_IO,
                     std::format("localStorage refused {} {}", i_what, i_key)};
}

// Calls i_ask with a buffer, and again with a larger one if the answer did not
// fit. The answer is the length, or less than 0.
template <class Ask>
int32_t askWithBuffer(std::string& o_text, const Ask& i_ask) {
  o_text.assign(FIRST_TRY_BYTES, '\0');
  for (size_t tries = 0U; tries < MOST_TRIES; ++tries) {
    const int32_t length =
        i_ask(o_text.data(), static_cast<int32_t>(o_text.size()));
    if (length < 0) {
      return length;
    }
    const auto size = static_cast<size_t>(length);
    if (size < o_text.size()) {
      o_text.resize(size);
      return length;
    }
    o_text.assign(size + 1U, '\0');
  }
  return -2;
}

}  // namespace

BrowserKvBackend::BrowserKvBackend(std::string i_prefix)
    : m_prefix(std::move(i_prefix)) {}

std::vector<std::string> BrowserKvBackend::list() {
  std::string text;
  const int32_t length = askWithBuffer(
      text, [this](char* const o_buffer, const int32_t i_capacity) {
        return ivWebKvList(m_prefix.c_str(), o_buffer, i_capacity);
      });
  std::vector<std::string> names;
  if (length < 0) {
    IV_LOG_WARNING("cannot list the settings: localStorage refused");
    return names;
  }
  size_t begin = 0U;
  while (begin < text.size()) {
    size_t end = text.find('\n', begin);
    if (end == std::string::npos) {
      end = text.size();
    }
    const std::string name = text.substr(begin, end - begin);
    if (!name.empty() && !name.ends_with(BAD_SUFFIX)) {
      names.push_back(name);
    }
    begin = end + 1U;
  }
  return names;
}

std::expected<std::optional<std::string>, base::Error> BrowserKvBackend::load(
    const std::string_view i_section) {
  const std::string key = m_prefix + std::string(i_section);
  std::string text;
  const int32_t length = askWithBuffer(
      text, [&key](char* const o_buffer, const int32_t i_capacity) {
        return ivWebKvGet(key.c_str(), o_buffer, i_capacity);
      });
  if (length == -1) {
    return std::nullopt;
  }
  if (length < 0) {
    return std::unexpected(refused("to read", key));
  }
  return text;
}

std::expected<void, base::Error> BrowserKvBackend::save(
    const ports::KvSection& i_section) {
  const std::string key = m_prefix + std::string(i_section.name);
  std::array<char, ERROR_BYTES> reason{};
  const int32_t result =
      ivWebKvSet(key.c_str(), i_section.text.data(),
                 static_cast<int32_t>(i_section.text.size()), reason.data(),
                 static_cast<int32_t>(reason.size()));
  if (result != 0) {
    return std::unexpected(base::Error{
        base::ERROR_CODE_IO, std::format("localStorage refused to write {}: {}",
                                         key, reason.data())});
  }
  return {};
}

void BrowserKvBackend::setAside(const std::string_view i_section) {
  const std::string key = m_prefix + std::string(i_section);
  if (ivWebKvMove(key.c_str(), (key + std::string(BAD_SUFFIX)).c_str()) == -2) {
    IV_LOG_WARNING("cannot set aside the settings {}", key);
  }
}

}  // namespace iv::platform
