#include "WindowSystemAccess.h"

#include <algorithm>
#include <cctype>
#include <utility>

#include "PluginTempFiles.h"
#include "iv/base/PathText.h"

namespace iv::apps {
namespace {

// Whether i_text starts with i_start, which is in small letters.
bool startsWith(const std::string_view i_text, const std::string_view i_start) {
  return i_text.size() >= i_start.size() &&
         std::ranges::equal(i_text.substr(0U, i_start.size()), i_start,
                            [](const char i_left, const char i_right) {
                              return std::tolower(static_cast<unsigned char>(
                                         i_left)) == i_right;
                            });
}

}  // namespace

WindowSystemAccess::WindowSystemAccess(plugin::PluginHost& o_host,
                                       Calls i_calls)
    : m_host(o_host), m_calls(std::move(i_calls)) {
  m_host.setSystemAccess(this);
}

WindowSystemAccess::~WindowSystemAccess() { m_host.setSystemAccess(nullptr); }

bool WindowSystemAccess::isWebUrl(const std::string_view i_url) {
  size_t host = 0U;
  for (const std::string_view scheme : {"https://", "http://"}) {
    if (startsWith(i_url, scheme)) {
      host = scheme.size();
      break;
    }
  }
  if (host == 0U || host == i_url.size() || i_url[host] == '/') {
    return false;
  }
  // No space and no control character: a URL has them encoded.
  return std::ranges::none_of(i_url, [](const char i_char) {
    return static_cast<unsigned char>(i_char) <= 0x20U || i_char == 0x7F;
  });
}

std::shared_ptr<plugin::FileJob> WindowSystemAccess::chooseSaveFile(
    const std::string& i_name) {
  auto job = std::make_shared<plugin::FileJob>();
  if (!m_calls.chooseSaveFile) {
    job->error = NO_DIALOG;
  } else if (!PluginTempFiles::isGoodName(i_name)) {
    job->error = plugin::TempFiles::BAD_NAME;
  } else if (*m_choosing) {
    job->error = plugin::TempFiles::BUSY;
  }
  if (!job->error.empty()) {
    job->done = true;
    return job;
  }
  *m_choosing = true;
  m_calls.chooseSaveFile(
      i_name, [job, choosing = m_choosing](
                  const std::optional<std::filesystem::path>& i_path) {
        if (i_path) {
          job->text = base::PathText::utf8(*i_path);
        } else {
          job->error = plugin::TempFiles::CANCELLED;
        }
        job->done = true;
        *choosing = false;
      });
  return job;
}

std::expected<void, std::string> WindowSystemAccess::openUrl(
    const std::string& i_url) {
  if (!isWebUrl(i_url)) {
    return std::unexpected(std::string(BAD_URL));
  }
  return m_calls.openUrl(i_url);
}

}  // namespace iv::apps
