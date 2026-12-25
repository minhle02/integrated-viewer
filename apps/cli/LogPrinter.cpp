#include "LogPrinter.h"

#include <cstdio>
#include <cstdlib>
#include <print>
#include <utility>
#include <variant>

#include "iv/device/AdbTimes.h"
#include "iv/mvu/Overloaded.h"

namespace iv::cli {

LogPrinter::LogPrinter(io::Router& o_router)
    : m_router(o_router),
      m_news([this] { publish(); }),
      m_feature(o_router.add<LogPrintUpdate>(
          m_news, [](io::Reply<LogPrintMsg> i_self) {
            return LogPrintUpdate::initial(std::move(i_self),
                                           device::AdbTimes{}.reply);
          })) {}

int32_t LogPrinter::print(const std::string& i_serial) {
  m_router.post(m_feature, LogPrintStart{i_serial});
  m_ended.acquire();
  if (m_message) {
    std::println(stderr, "iv_cli: {}", *m_message);
  }
  return m_code;
}

void LogPrinter::publish() {
  for (LogPrintUpdate::Event& event : m_news.drain()) {
    if (m_over) {
      continue;
    }
    std::visit(
        mvu::Overloaded{
            [&](const LogPrintData& i_data) {
              const size_t size = i_data.bytes.size();
              if (std::fwrite(i_data.bytes.data(), 1U, size, stdout) != size ||
                  std::fflush(stdout) != 0) {
                // Nobody is reading any more.
                m_code = EXIT_FAILURE;
                m_over = true;
                m_ended.release();
              }
            },
            [&](LogPrintEnd& i_end) {
              if (i_end.error) {
                m_code = EXIT_FAILURE;
                m_message = std::move(i_end.error->message);
              } else {
                m_code = EXIT_SUCCESS;
                m_message = "the log ended";
              }
              m_over = true;
              m_ended.release();
            },
        },
        event);
  }
}

}  // namespace iv::cli
