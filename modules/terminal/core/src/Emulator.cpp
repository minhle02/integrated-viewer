#include "iv/terminal/core/Emulator.h"

#include <algorithm>
#include <string>
#include <utility>

#include "iv/terminal/core/Scrollback.h"
#include "iv/terminal/core/Utf8.h"
#include "vterm.h"

namespace iv::terminal {
namespace {

// The right half of a wide character, as libvterm marks it.
constexpr uint32_t CONTINUATION = static_cast<uint32_t>(-1);

// The colors of a note, as indexes of the 16 colors: the faint one, and red.
constexpr uint8_t NOTE_COLOR = 8U;
constexpr uint8_t NOTE_ERROR_COLOR = 1U;

TermColor fromVterm(const VTermColor& i_color) {
  TermColor out;
  if ((i_color.type & VTERM_COLOR_DEFAULT_MASK) != 0U) {
    return out;
  }
  if (VTERM_COLOR_IS_INDEXED(&i_color)) {
    out.kind = COLOR_KIND_INDEXED;
    out.index = i_color.indexed.idx;
  } else {
    out.kind = COLOR_KIND_RGB;
    out.red = i_color.rgb.red;
    out.green = i_color.rgb.green;
    out.blue = i_color.rgb.blue;
  }
  return out;
}

VTermColor toVterm(const TermColor& i_color, const VTermColor& i_default) {
  VTermColor out = i_default;
  if (i_color.kind == COLOR_KIND_INDEXED) {
    vterm_color_indexed(&out, i_color.index);
  } else if (i_color.kind == COLOR_KIND_RGB) {
    vterm_color_rgb(&out, i_color.red, i_color.green, i_color.blue);
  }
  return out;
}

Cell fromVterm(const VTermScreenCell& i_cell) {
  Cell out;
  if (i_cell.chars[0] == CONTINUATION) {
    out.ch = U'\0';
    out.width = 0U;
  } else {
    out.ch = i_cell.chars[0] == 0U ? U' ' : i_cell.chars[0];
    out.width = i_cell.width == 2 ? 2U : 1U;
  }
  out.style.fg = fromVterm(i_cell.fg);
  out.style.bg = fromVterm(i_cell.bg);
  out.style.bold = i_cell.attrs.bold != 0U;
  out.style.italic = i_cell.attrs.italic != 0U;
  out.style.underline = i_cell.attrs.underline != 0U;
  out.style.reverse = i_cell.attrs.reverse != 0U;
  out.style.strike = i_cell.attrs.strike != 0U;
  return out;
}

VTermModifier toVterm(const Mods& i_mods) {
  uint32_t bits = VTERM_MOD_NONE;
  if (i_mods.shift) {
    bits |= VTERM_MOD_SHIFT;
  }
  if (i_mods.alt) {
    bits |= VTERM_MOD_ALT;
  }
  if (i_mods.ctrl) {
    bits |= VTERM_MOD_CTRL;
  }
  return static_cast<VTermModifier>(bits);
}

VTermKey toVterm(const Key i_key) {
  switch (i_key) {
    case KEY_ENTER:
      return VTERM_KEY_ENTER;
    case KEY_TAB:
      return VTERM_KEY_TAB;
    case KEY_BACKSPACE:
      return VTERM_KEY_BACKSPACE;
    case KEY_ESCAPE:
      return VTERM_KEY_ESCAPE;
    case KEY_UP:
      return VTERM_KEY_UP;
    case KEY_DOWN:
      return VTERM_KEY_DOWN;
    case KEY_LEFT:
      return VTERM_KEY_LEFT;
    case KEY_RIGHT:
      return VTERM_KEY_RIGHT;
    case KEY_INSERT:
      return VTERM_KEY_INS;
    case KEY_DELETE:
      return VTERM_KEY_DEL;
    case KEY_HOME:
      return VTERM_KEY_HOME;
    case KEY_END:
      return VTERM_KEY_END;
    case KEY_PAGE_UP:
      return VTERM_KEY_PAGEUP;
    case KEY_PAGE_DOWN:
      return VTERM_KEY_PAGEDOWN;
    default:
      break;
  }
  if (i_key >= KEY_F1 && i_key <= KEY_F12) {
    return static_cast<VTermKey>(VTERM_KEY_FUNCTION(1 + (i_key - KEY_F1)));
  }
  return VTERM_KEY_NONE;
}

std::string colorCode(const char* const i_lead, const VTermValue& i_value) {
  const VTermColor& color = i_value.color;
  if ((color.type & VTERM_COLOR_DEFAULT_MASK) != 0U) {
    return {};
  }
  if (VTERM_COLOR_IS_INDEXED(&color)) {
    return std::string(";") + i_lead + ";5;" +
           std::to_string(color.indexed.idx);
  }
  return std::string(";") + i_lead + ";2;" + std::to_string(color.rgb.red) +
         ";" + std::to_string(color.rgb.green) + ";" +
         std::to_string(color.rgb.blue);
}

}  // namespace

struct Emulator::Impl {
  Impl(const CellSize& i_size, const size_t i_scrollbackLines)
      : scrollback(i_scrollbackLines) {
    vt = vterm_new(i_size.rows, i_size.cols);
    vterm_set_utf8(vt, 1);
    vterm_output_set_callback(vt, &Impl::onOutput, this);
    screen = vterm_obtain_screen(vt);
    vterm_screen_set_callbacks(screen, &CALLBACKS, this);
    vterm_screen_enable_altscreen(screen, 1);
    vterm_screen_set_damage_merge(screen, VTERM_DAMAGE_SCREEN);
    vterm_screen_reset(screen, 1);
  }

  ~Impl() { vterm_free(vt); }
  Impl(const Impl&) = delete;
  Impl& operator=(const Impl&) = delete;

  static void onOutput(const char* const i_bytes, const size_t i_size,
                       void* const i_user) {
    static_cast<Impl*>(i_user)->out.append(i_bytes, i_size);
  }

  static int onDamage(VTermRect /*i_rect*/, void* const i_user) {
    ++static_cast<Impl*>(i_user)->version;
    return 1;
  }

  static int onMoveCursor(VTermPos i_pos, VTermPos /*i_old*/,
                          const int i_visible, void* const i_user) {
    Impl& self = *static_cast<Impl*>(i_user);
    self.cursorPos = i_pos;
    self.cursorShown = i_visible != 0;
    ++self.version;
    return 1;
  }

  static int onProp(const VTermProp i_prop, VTermValue* const i_value,
                    void* const i_user) {
    Impl& self = *static_cast<Impl*>(i_user);
    if (i_prop == VTERM_PROP_CURSORVISIBLE) {
      self.cursorShown = i_value->boolean != 0;
    } else if (i_prop == VTERM_PROP_CURSORBLINK) {
      self.cursorBlinks = i_value->boolean != 0;
    } else if (i_prop == VTERM_PROP_ALTSCREEN) {
      self.alt = i_value->boolean != 0;
    }
    ++self.version;
    return 1;
  }

  static int onPush(const int i_cols, const VTermScreenCell* const i_cells,
                    void* const i_user) {
    Impl& self = *static_cast<Impl*>(i_user);
    self.pushed.clear();
    for (int col = 0; col < i_cols; ++col) {
      self.pushed.push_back(fromVterm(i_cells[col]));
    }
    self.scrollback.push(self.pushed);
    return 1;
  }

  static int onPop(const int i_cols, VTermScreenCell* const o_cells,
                   void* const i_user) {
    Impl& self = *static_cast<Impl*>(i_user);
    if (!self.scrollback.pop(static_cast<uint16_t>(i_cols), self.pushed)) {
      return 0;
    }
    VTermColor defaultFg;
    VTermColor defaultBg;
    vterm_state_get_default_colors(vterm_obtain_state(self.vt), &defaultFg,
                                   &defaultBg);
    for (int col = 0; col < i_cols; ++col) {
      const Cell& cell = self.pushed[static_cast<size_t>(col)];
      VTermScreenCell& out = o_cells[col];
      out = VTermScreenCell{};
      out.chars[0] =
          cell.width == 0U ? CONTINUATION : static_cast<uint32_t>(cell.ch);
      out.width = cell.width == 2U ? 2 : 1;
      out.attrs.bold = cell.style.bold ? 1U : 0U;
      out.attrs.italic = cell.style.italic ? 1U : 0U;
      out.attrs.underline = cell.style.underline ? VTERM_UNDERLINE_SINGLE : 0U;
      out.attrs.reverse = cell.style.reverse ? 1U : 0U;
      out.attrs.strike = cell.style.strike ? 1U : 0U;
      out.fg = toVterm(cell.style.fg, defaultFg);
      out.bg = toVterm(cell.style.bg, defaultBg);
    }
    return 1;
  }

  static int onClear(void* const i_user) {
    Impl& self = *static_cast<Impl*>(i_user);
    self.scrollback.clear();
    ++self.version;
    return 1;
  }

  // The codes that give the pen its present style, so that a note can leave
  // the text of the shell as it was.
  std::string penCode() const {
    const auto pen = [this](const VTermAttr i_attr, VTermValue& o_value) {
      vterm_state_get_penattr(vterm_obtain_state(vt), i_attr, &o_value);
    };
    VTermValue value;
    std::string code = "\x1b[0";
    pen(VTERM_ATTR_BOLD, value);
    code += value.boolean != 0 ? ";1" : "";
    pen(VTERM_ATTR_ITALIC, value);
    code += value.boolean != 0 ? ";3" : "";
    pen(VTERM_ATTR_UNDERLINE, value);
    code += value.number != 0 ? ";4" : "";
    pen(VTERM_ATTR_REVERSE, value);
    code += value.boolean != 0 ? ";7" : "";
    pen(VTERM_ATTR_STRIKE, value);
    code += value.boolean != 0 ? ";9" : "";
    pen(VTERM_ATTR_FOREGROUND, value);
    code += colorCode("38", value);
    pen(VTERM_ATTR_BACKGROUND, value);
    code += colorCode("48", value);
    return code + "m";
  }

  void write(const std::string& i_text) {
    vterm_input_write(vt, i_text.data(), i_text.size());
    vterm_screen_flush_damage(screen);
  }

  static constexpr VTermScreenCallbacks CALLBACKS = {
      .damage = &Impl::onDamage,
      .moverect = nullptr,
      .movecursor = &Impl::onMoveCursor,
      .settermprop = &Impl::onProp,
      .bell = nullptr,
      .resize = nullptr,
      .sb_pushline = &Impl::onPush,
      .sb_popline = &Impl::onPop,
      .sb_clear = &Impl::onClear,
  };

  VTerm* vt = nullptr;
  VTermScreen* screen = nullptr;
  Scrollback scrollback;
  std::string out;  // what libvterm wants to send to the shell
  std::vector<Cell> pushed;
  VTermPos cursorPos{0, 0};
  bool cursorShown = true;
  bool cursorBlinks = true;
  bool alt = false;
  uint64_t version = 1U;
};

Emulator::Emulator(const uint16_t i_cols, const uint16_t i_rows,
                   const size_t i_scrollbackLines)
    : m_impl(std::make_unique<Impl>(CellSize{i_cols, i_rows},
                                    i_scrollbackLines)) {}

Emulator::~Emulator() = default;

void Emulator::feed(const std::span<const std::byte> i_bytes) {
  vterm_input_write(m_impl->vt, reinterpret_cast<const char*>(i_bytes.data()),
                    i_bytes.size());
  vterm_screen_flush_damage(m_impl->screen);
}

void Emulator::note(const std::string& i_text, const bool i_error) {
  std::string line = "\r\n\x1b[0;38;5;";
  line += std::to_string(i_error ? NOTE_ERROR_COLOR : NOTE_COLOR);
  line += 'm';
  for (const char letter : i_text) {
    if (letter == '\n') {
      line += "\r\n";
    } else if (letter != '\r') {
      line.push_back(letter);
    }
  }
  // The pen is read before the note changes it, and put back after.
  line += m_impl->penCode() + "\r\n";
  m_impl->write(line);
}

void Emulator::reset() {
  vterm_screen_reset(m_impl->screen, 1);
  m_impl->scrollback.clear();
  m_impl->out.clear();
  m_impl->cursorPos = VTermPos{0, 0};
  m_impl->cursorShown = true;
  m_impl->alt = false;
  ++m_impl->version;
}

void Emulator::clearScrollback() {
  m_impl->scrollback.clear();
  ++m_impl->version;
}

void Emulator::resize(const uint16_t i_cols, const uint16_t i_rows) {
  vterm_set_size(m_impl->vt, i_rows, i_cols);
  vterm_screen_flush_damage(m_impl->screen);
  ++m_impl->version;
}

std::string Emulator::key(const Key i_key, const Mods i_mods) {
  const size_t start = m_impl->out.size();
  vterm_keyboard_key(m_impl->vt, toVterm(i_key), toVterm(i_mods));
  std::string bytes = m_impl->out.substr(start);
  m_impl->out.resize(start);
  return bytes;
}

std::string Emulator::text(const std::string& i_utf8, const Mods i_mods) {
  const size_t start = m_impl->out.size();
  size_t at = 0U;
  while (at < i_utf8.size()) {
    vterm_keyboard_unichar(m_impl->vt, Utf8::next(i_utf8, at), toVterm(i_mods));
  }
  std::string bytes = m_impl->out.substr(start);
  m_impl->out.resize(start);
  return bytes;
}

std::string Emulator::paste(const std::string& i_utf8) {
  const size_t start = m_impl->out.size();
  vterm_keyboard_start_paste(m_impl->vt);
  // A line break of the text is the Enter key, as in any terminal.
  for (size_t at = 0U; at < i_utf8.size(); ++at) {
    if (i_utf8[at] == '\r' && at + 1U < i_utf8.size() &&
        i_utf8[at + 1U] == '\n') {
      continue;
    }
    m_impl->out.push_back(i_utf8[at] == '\n' ? '\r' : i_utf8[at]);
  }
  vterm_keyboard_end_paste(m_impl->vt);
  std::string bytes = m_impl->out.substr(start);
  m_impl->out.resize(start);
  return bytes;
}

std::string Emulator::takeAnswers() { return std::exchange(m_impl->out, {}); }

CellSize Emulator::size() const {
  int rows = 0;
  int cols = 0;
  vterm_get_size(m_impl->vt, &rows, &cols);
  return {static_cast<uint16_t>(cols), static_cast<uint16_t>(rows)};
}

Cursor Emulator::cursor() const {
  Cursor cursor;
  cursor.row = static_cast<uint16_t>(m_impl->cursorPos.row);
  cursor.col = static_cast<uint16_t>(m_impl->cursorPos.col);
  cursor.visible = m_impl->cursorShown;
  cursor.blinks = m_impl->cursorBlinks;
  return cursor;
}

void Emulator::row(const int32_t i_row, std::vector<Cell>& o_cells) const {
  const CellSize cells = size();
  if (i_row < 0) {
    const auto back = static_cast<size_t>(-static_cast<int64_t>(i_row));
    const size_t count = m_impl->scrollback.size();
    if (back > count) {
      o_cells.assign(cells.cols, Cell{});
      return;
    }
    Scrollback::decode(m_impl->scrollback.line(count - back), cells.cols,
                       o_cells);
    return;
  }
  o_cells.resize(cells.cols);
  for (uint16_t col = 0U; col < cells.cols; ++col) {
    VTermScreenCell cell;
    vterm_screen_get_cell(m_impl->screen, VTermPos{i_row, col}, &cell);
    o_cells[col] = fromVterm(cell);
  }
}

size_t Emulator::scrollbackSize() const { return m_impl->scrollback.size(); }

size_t Emulator::scrollbackBytes() const {
  return m_impl->scrollback.memoryBytes();
}

uint64_t Emulator::version() const { return m_impl->version; }

bool Emulator::altScreen() const { return m_impl->alt; }

}  // namespace iv::terminal
