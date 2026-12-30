#include "WindowFieldSuggester.h"

#include <string>
#include <utility>

namespace iv::apps {
namespace {

plugin::LogFieldText textOf(const logcat::FieldText& i_field) {
  return {static_cast<plugin::QuickSlot>(i_field.field),
          std::string(i_field.text), i_field.cursor};
}

}  // namespace

WindowFieldSuggester::WindowFieldSuggester(plugin::PluginHost& o_host,
                                           std::function<void()> i_wake)
    : m_host(o_host), m_wake(std::move(i_wake)) {}

void WindowFieldSuggester::see(
    const std::optional<logcat::FieldText>& i_field) {
  m_host.seeLogField(i_field.transform(textOf));
  if (i_field) {
    m_wake();
  }
}

const logcat::FieldRows& WindowFieldSuggester::rows() {
  const plugin::LogFieldRows& found = m_host.logFieldRows();
  m_rows.groups.clear();
  for (const plugin::LogFieldGroup& group : found.groups) {
    logcat::FieldGroup& to = m_rows.groups.emplace_back();
    to.heading = group.heading;
    to.rows.reserve(group.rows.size());
    for (const plugin::LogFieldRow& row : group.rows) {
      to.rows.push_back({.text = row.text,
                         .detail = row.detail,
                         .marks = row.marks,
                         .guess = row.guess,
                         .indent = row.indent});
    }
  }
  m_rows.note = found.note;
  return m_rows;
}

bool WindowFieldSuggester::isHeld() const { return m_host.holdsLogField(); }

void WindowFieldSuggester::pick(const size_t i_row,
                                const logcat::FieldText& i_now) {
  m_host.seeLogField(textOf(i_now));
  m_host.pickLogField(i_row);
  m_wake();
}

std::optional<logcat::FieldEdit> WindowFieldSuggester::takeEdit(
    const logcat::FieldText& i_now) {
  // A text that is not the one that was picked for has no edit.
  m_host.seeLogField(textOf(i_now));
  return m_host.takeLogFieldEdit().transform([](plugin::LogFieldEdit i_edit) {
    return logcat::FieldEdit{std::move(i_edit.text), i_edit.cursor};
  });
}

}  // namespace iv::apps
