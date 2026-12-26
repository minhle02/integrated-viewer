// BrowserWorker with a fake Worker of the page (FakeWorker.js): the test
// speaks for the Worker, and reads what the app did to it.
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "iv/platform/BrowserWorker.h"

// In FakeWorker.js.
extern "C" {
void ivTestAddWorker(int32_t i_refuse);
void ivTestWorkerSays(int32_t i_kind, const char* i_text);
void ivTestWorkerLog(char* o_target, int32_t i_size);
}

namespace iv::platform {
namespace {

constexpr int32_t SAYS_TEXT = 0;
constexpr int32_t SAYS_BYTES = 1;
constexpr int32_t SAYS_ERROR = 2;
constexpr int32_t SAYS_CLOSE = 3;
constexpr int32_t SAYS_FAILURE = 4;

std::string workerLog() {
  std::array<char, 1024> text{};
  ivTestWorkerLog(text.data(), static_cast<int32_t>(text.size()));
  return text.data();
}

// What the Worker gave, on the main thread.
class Sink final : public BrowserWorkerSink {
 public:
  void output(const std::span<const std::byte> i_bytes) override {
    const std::lock_guard lock(m_mutex);
    for (const std::byte byte : i_bytes) {
      m_output.push_back(static_cast<char>(byte));
    }
  }
  void errorLine(const std::string_view i_line) override {
    const std::lock_guard lock(m_mutex);
    m_errors.emplace_back(i_line);
  }
  void ended(const std::optional<int32_t> i_code,
             const std::string_view i_why) override {
    const std::lock_guard lock(m_mutex);
    m_ended = true;
    m_code = i_code;
    m_why = i_why;
  }

  std::string outputText() const {
    const std::lock_guard lock(m_mutex);
    return m_output;
  }
  std::vector<std::string> errors() const {
    const std::lock_guard lock(m_mutex);
    return m_errors;
  }
  bool isEnded() const {
    const std::lock_guard lock(m_mutex);
    return m_ended;
  }
  std::optional<int32_t> code() const {
    const std::lock_guard lock(m_mutex);
    return m_code;
  }
  std::string why() const {
    const std::lock_guard lock(m_mutex);
    return m_why;
  }

 private:
  mutable std::mutex m_mutex;
  std::string m_output;
  std::vector<std::string> m_errors;
  bool m_ended = false;
  std::optional<int32_t> m_code;
  std::string m_why;
};

}  // namespace

TEST_CASE("BrowserWorker: a Worker gets its args and the URLs of the assets") {
  ivTestAddWorker(0);
  Sink sink;
  const std::vector<std::string> args{"one", "two"};
  const std::vector<std::string> assets{"bin/w.js", "data/x.bin"};
  const uint32_t id = BrowserWorker::start(sink, "onmessage = () => {};", args,
                                           "/user-plugins/p0", assets);
  REQUIRE(id != 0U);
  CHECK(workerLog() ==
        "new\nfirst one,two "
        "bin/w.js=https://site/plugin/bin/w.js,"
        "data/x.bin=https://site/plugin/data/x.bin");
  BrowserWorker::terminate(id);
}

TEST_CASE("BrowserWorker: an app's own plugin gives no asset URLs") {
  ivTestAddWorker(0);
  Sink sink;
  const std::vector<std::string> assets{"bin/w.js"};
  const uint32_t id =
      BrowserWorker::start(sink, "x", {}, "/plugins/lab", assets);
  REQUIRE(id != 0U);
  CHECK(workerLog() == "new\nfirst  ");
  BrowserWorker::terminate(id);
}

TEST_CASE("BrowserWorker: bytes go both ways, then the end of the input") {
  ivTestAddWorker(0);
  Sink sink;
  const uint32_t id = BrowserWorker::start(sink, "x", {}, "/plugins/lab", {});
  BrowserWorker::post(id, "ping");
  BrowserWorker::endInput(id);
  ivTestWorkerSays(SAYS_BYTES, "PO");
  ivTestWorkerSays(SAYS_TEXT, "NG");
  CHECK(sink.outputText() == "PONG");
  CHECK(workerLog() == "new\nfirst  \npost ping\nend");
  ivTestWorkerSays(SAYS_CLOSE, "");
  CHECK(sink.isEnded());
  CHECK(sink.code() == 0);
  CHECK(sink.errors().empty());
}

TEST_CASE("BrowserWorker: console.error lines, and an error that ends it") {
  ivTestAddWorker(0);
  Sink sink;
  BrowserWorker::start(sink, "x", {}, "/plugins/lab", {});
  ivTestWorkerSays(SAYS_ERROR, "careful");
  ivTestWorkerSays(SAYS_FAILURE, "Uncaught TypeError: x is null");
  CHECK(sink.isEnded());
  CHECK_FALSE(sink.code().has_value());
  CHECK(sink.why() == "Uncaught TypeError: x is null");
  CHECK(sink.errors() ==
        std::vector<std::string>{"careful", "Uncaught TypeError: x is null"});
  CHECK(workerLog() == "new\nfirst  \nterminate");
}

TEST_CASE("BrowserWorker: after terminate, the sink hears nothing") {
  ivTestAddWorker(0);
  Sink sink;
  const uint32_t id = BrowserWorker::start(sink, "x", {}, "/plugins/lab", {});
  BrowserWorker::terminate(id);
  BrowserWorker::post(id, "late");
  CHECK(workerLog() == "new\nfirst  \nterminate");
  CHECK_FALSE(sink.isEnded());
}

TEST_CASE("BrowserWorker: a Worker that the browser refuses gives 0") {
  ivTestAddWorker(1);
  Sink sink;
  CHECK(BrowserWorker::start(sink, "x", {}, "/plugins/lab", {}) == 0U);
}

}  // namespace iv::platform
