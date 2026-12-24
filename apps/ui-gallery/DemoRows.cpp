#include "DemoRows.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <string_view>

namespace iv::gallery {
namespace {

constexpr double ROWS_ADDED_PER_SECOND = 500.0;
constexpr double ARRIVAL_SECONDS = 0.3;
constexpr uint32_t MESSAGE_COLUMN = 6U;

constexpr std::array<const char*, 8> TAGS = {
    "ActivityManager", "NetworkAgent", "GpsController", "BatteryStats",
    "wpa_supplicant",  "libc",         "DisplayInit",   "AudioFlinger"};
constexpr const char* LONG_MESSAGE =
    "state: [ contacts=5, raw=5, data=32, account={phone=0, sim=0, google=4}, "
    "restricted=false, country=VN, version=15.8.37, size=0, roaming=false ]";
constexpr std::array<const char*, 8> MESSAGES = {
    "service started",
    "connection failed after timeout, retry",
    "request timeout waiting for modem status",
    "battery level and temperature sampled",
    "unable to set property: error",
    "화면 초기화 완료 (display ready)",
    "listener thread exit and join: done",
    LONG_MESSAGE};

// Spreads the row numbers out, so that neighbours differ.
uint32_t mix(const uint64_t i_row) {
  return static_cast<uint32_t>((i_row * 0x9E3779B97F4A7C15U) >> 32U);
}

// V 8, D 45, I 30, W 10, E 6 and F 1 in a hundred.
char level(const uint64_t i_row) {
  const uint32_t part = mix(i_row) % 100U;
  if (part < 8U) {
    return 'V';
  }
  if (part < 53U) {
    return 'D';
  }
  if (part < 83U) {
    return 'I';
  }
  if (part < 93U) {
    return 'W';
  }
  return part < 99U ? 'E' : 'F';
}

size_t tag(const uint64_t i_row) { return (mix(i_row) / 128U) % TAGS.size(); }

bool covers(const ui::RowRange& i_outer, const ui::RowRange& i_inner) {
  return i_inner.first >= i_outer.first &&
         i_inner.first + i_inner.count <= i_outer.first + i_outer.count;
}

void findAll(const std::string_view i_text, const std::string_view i_word,
             std::vector<ui::TextSpan>& o_spans) {
  for (size_t at = i_text.find(i_word); at != std::string_view::npos;
       at = i_text.find(i_word, at + i_word.size())) {
    o_spans.push_back(
        {static_cast<uint32_t>(at), static_cast<uint32_t>(i_word.size())});
  }
}

}  // namespace

std::optional<ui::RowStyle> DemoRows::style(const uint64_t i_row) const {
  if (m_delay && !covers(m_loaded, {i_row, 1U})) {
    return std::nullopt;
  }
  // Two tags are colored, as filters of the user's would: one in the text,
  // one highlighted.
  ui::RowStyle style;
  if (TAGS.at(tag(i_row)) == TAGS[2]) {
    style.look = ui::UserLook{{ui::USER_HUE_CYAN, ui::USER_SHADE_TRUE}};
    return style;
  }
  if (TAGS.at(tag(i_row)) == TAGS[4]) {
    style.look = ui::UserLook{{ui::USER_HUE_ORANGE, ui::USER_SHADE_LIGHTER},
                              ui::USER_COLOR_STYLE_HIGHLIGHT};
    return style;
  }
  switch (level(i_row)) {
    case 'W':
      style.mark = ui::MARK_COLOR_YELLOW;
      break;
    case 'E':
    case 'F':
      style.mark = ui::MARK_COLOR_RED;
      break;
    case 'I':
      break;
    default:
      style.dim = true;
      break;
  }
  return style;
}

ui::TableCell DemoRows::cell(const ui::CellId& i_cell) const {
  const uint64_t row = i_cell.row;
  const uint32_t random = mix(row);
  const uint32_t pid = 100U + (random % 30000U);
  switch (i_cell.column) {
    case 0U: {
      // A row every 0.4 ms, from 09:00.
      const uint64_t millis = row * 2U / 5U;
      m_text = std::format(
          "12-02 {:02}:{:02}:{:02}.{:03}", (9U + millis / 3'600'000U) % 24U,
          millis / 60'000U % 60U, millis / 1000U % 60U, millis % 1000U);
      break;
    }
    case 1U:
      m_text = std::format("{}", row + 1U);
      break;
    case 2U:
      m_text = std::format("{}", pid);
      break;
    case 3U:
      m_text = std::format("{}", pid + (random % 40U));
      break;
    case 4U:
      m_text = std::string(1U, level(row));
      break;
    case 5U:
      m_text = TAGS.at(tag(row));
      break;
    default:
      m_text = std::format("{} {}", MESSAGES.at(random / 8U % MESSAGES.size()),
                           random % 1000U);
      break;
  }
  m_spans.clear();
  if (m_highlight && i_cell.column == MESSAGE_COLUMN) {
    findAll(m_text, "timeout", m_spans);
    findAll(m_text, "failed", m_spans);
    std::ranges::sort(m_spans, {}, &ui::TextSpan::offset);
  }
  return {m_text, m_spans};
}

void DemoRows::advance(const DemoStep& i_step) {
  if (i_step.grow) {
    m_part += i_step.elapsed * ROWS_ADDED_PER_SECOND;
    const double whole = std::floor(m_part);
    m_total += static_cast<uint64_t>(whole);
    m_part -= whole;
  }
  m_delay = i_step.delay;
  if (!m_delay) {
    m_shown = m_total;
    m_asked.reset();
    m_loaded = {};
    return;
  }

  // As the engine does: one request at a time, and the next is for what is
  // wanted by then.
  if (m_asked && i_step.now >= m_askedAt + ARRIVAL_SECONDS) {
    m_loaded = *m_asked;
    m_asked.reset();
    if (i_step.following) {
      m_shown = std::max(m_shown, m_loaded.first + m_loaded.count);
    }
  }
  if (!i_step.following) {
    m_shown = m_total;
  }
  if (m_asked) {
    return;
  }
  const uint64_t page = i_step.visible.count;
  if (i_step.following && m_total > m_shown) {
    const uint64_t count = std::min(m_total, page * 2U);
    m_asked = ui::RowRange{m_total - count, count};
  } else if (!covers(m_loaded, i_step.visible)) {
    // The rows in view, with a page above and below.
    const uint64_t first =
        i_step.visible.first - std::min(i_step.visible.first, page);
    m_asked = ui::RowRange{first, page * 3U};
  } else {
    return;
  }
  m_askedAt = i_step.now;
}

}  // namespace iv::gallery
