#include "iv/logcat/app/ForkTicket.h"

#include <array>
#include <charconv>
#include <cstdint>
#include <format>
#include <map>
#include <optional>
#include <string>
#include <system_error>
#include <utility>

#include "iv/base/PathText.h"
#include "iv/logcat/app/time/TimeText.h"

namespace iv::logcat {
namespace {

constexpr std::string_view VERSION = "1";

// The quick fields, by their names in the text.
constexpr std::array<std::string_view, 4> FIELD_NAMES = {"pid", "tid", "tag",
                                                         "message"};

std::optional<TextMatch> Predicate::* fieldOf(const size_t i_index) {
  constexpr std::array<std::optional<TextMatch> Predicate::*, 4> FIELDS = {
      &Predicate::pid, &Predicate::tid, &Predicate::tag, &Predicate::message};
  return FIELDS.at(i_index);
}

bool isPlain(const char i_char) {
  return (i_char >= 'a' && i_char <= 'z') || (i_char >= 'A' && i_char <= 'Z') ||
         (i_char >= '0' && i_char <= '9') || i_char == '-' || i_char == '_' ||
         i_char == '.' || i_char == '~';
}

// Every byte but the plain ones as %XX, so that the text is safe in a URL and
// as one word of a command line.
std::string percentEncoded(const std::string_view i_text) {
  std::string out;
  for (const char character : i_text) {
    if (isPlain(character)) {
      out.push_back(character);
    } else {
      out += std::format("%{:02X}", static_cast<uint8_t>(character));
    }
  }
  return out;
}

std::optional<std::string> percentDecoded(const std::string_view i_text) {
  std::string out;
  for (size_t index = 0U; index < i_text.size(); ++index) {
    if (i_text[index] != '%') {
      out.push_back(i_text[index]);
      continue;
    }
    uint8_t value = 0U;
    const char* const first = i_text.data() + index + 1U;
    if (index + 2U >= i_text.size() ||
        std::from_chars(first, first + 2, value, 16).ptr != first + 2) {
      return std::nullopt;
    }
    out.push_back(static_cast<char>(value));
    index += 2U;
  }
  return out;
}

}  // namespace

std::string ForkTicket::encode() const {
  std::string text =
      std::format("v={}&serial={}&capture={}", VERSION, percentEncoded(serial),
                  percentEncoded(base::PathText::utf8(capture)));
  for (size_t index = 0U; index < FIELD_NAMES.size(); ++index) {
    const std::optional<TextMatch>& field = quick.*fieldOf(index);
    if (field) {
      text += std::format("&{}={}", FIELD_NAMES[index],
                          percentEncoded(field->pattern));
      if (field->ignoreCase) {
        text += std::format("&{}_case=ignore", FIELD_NAMES[index]);
      }
    }
  }
  if (quick.levels != 0U) {
    text += std::format("&levels={}", quick.levels);
  }
  if (time.from) {
    text +=
        std::format("&from={}", percentEncoded(TimeText::write(*time.from)));
  }
  if (time.to) {
    text += std::format("&to={}", percentEncoded(TimeText::write(*time.to)));
  }
  return text;
}

std::optional<ForkTicket> ForkTicket::decode(const std::string_view i_text) {
  std::map<std::string, std::string, std::less<>> values;
  std::string_view rest = i_text;
  while (!rest.empty()) {
    const size_t end = rest.find('&');
    const std::string_view pair = rest.substr(0U, end);
    rest = end == std::string_view::npos ? std::string_view{}
                                         : rest.substr(end + 1U);
    const size_t equals = pair.find('=');
    if (equals == std::string_view::npos) {
      return std::nullopt;
    }
    auto value = percentDecoded(pair.substr(equals + 1U));
    if (!value) {
      return std::nullopt;
    }
    values.insert_or_assign(std::string(pair.substr(0U, equals)),
                            std::move(*value));
  }
  const auto version = values.find("v");
  const auto serial = values.find("serial");
  const auto capture = values.find("capture");
  if (version == values.end() || version->second != VERSION ||
      serial == values.end() || serial->second.empty() ||
      capture == values.end() || capture->second.empty()) {
    return std::nullopt;
  }
  ForkTicket ticket;
  ticket.serial = serial->second;
  ticket.capture = base::PathText::fromUtf8(capture->second);
  for (size_t index = 0U; index < FIELD_NAMES.size(); ++index) {
    const auto field = values.find(FIELD_NAMES[index]);
    if (field == values.end()) {
      continue;
    }
    const auto ignore = values.find(std::format("{}_case", FIELD_NAMES[index]));
    ticket.quick.*fieldOf(index) = TextMatch{
        field->second, ignore != values.end() && ignore->second == "ignore"};
  }
  if (const auto levels = values.find("levels"); levels != values.end()) {
    const std::string& text = levels->second;
    uint8_t mask = 0U;
    if (std::from_chars(text.data(), text.data() + text.size(), mask).ec !=
        std::errc{}) {
      return std::nullopt;
    }
    ticket.quick.levels = mask;
  }
  for (const auto& [name, limit] :
       {std::pair{"from", &ticket.time.from}, {"to", &ticket.time.to}}) {
    if (const auto text = values.find(name); text != values.end()) {
      *limit = TimeText::parse(text->second);
      if (!*limit) {
        return std::nullopt;
      }
    }
  }
  return ticket;
}

}  // namespace iv::logcat
