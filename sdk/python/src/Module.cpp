// ivlogcat's native part: the host's files, and engines behind bytes.
//
// The engines run on threads of their own, and call into Python from them:
// on_open and on_wake. Each call takes the GIL, and so does letting go of a
// Python object from those threads. Nothing else takes it: the calls from
// Python let it go while they may wait for an engine thread.

#include <nanobind/nanobind.h>
#include <nanobind/stl/filesystem.h>
#include <nanobind/stl/optional.h>
#include <nanobind/stl/string.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "iv/host/HostEngine.h"
#include "iv/host/RootedCacheStore.h"
#include "iv/host/VirtualFileSystem.h"
#include "iv/platform/DiskCacheStore.h"

namespace nb = nanobind;

namespace iv::python {
namespace {

// A Python callable that any thread may call, or let go of.
class Callback {
 public:
  explicit Callback(nb::callable i_function)
      : m_function(std::move(i_function)) {}
  Callback(const Callback&) = delete;
  Callback& operator=(const Callback&) = delete;
  ~Callback() {
    const nb::gil_scoped_acquire gil;
    m_function.reset();
  }

  // An exception it raises is reported, and goes no further: the engine's
  // threads must not see it.
  template <typename... Args>
  void operator()(Args&&... i_args) const {
    const nb::gil_scoped_acquire gil;
    try {
      m_function(std::forward<Args>(i_args)...);
    } catch (nb::python_error& error) {
      error.discard_as_unraisable(m_function);
    }
  }

 private:
  nb::callable m_function;
};

nb::object toBytes(const std::optional<std::vector<std::byte>>& i_bytes) {
  if (!i_bytes) {
    return nb::none();
  }
  return nb::bytes(reinterpret_cast<const char*>(i_bytes->data()),
                   i_bytes->size());
}

std::span<const std::byte> spanOf(const nb::bytes& i_bytes) {
  return std::as_bytes(std::span(i_bytes.c_str(), i_bytes.size()));
}

// An engine, the caches it keeps, and the means to close it before Python
// lets go of it.
class Engine {
 public:
  Engine(host::VirtualFileSystem& i_files, nb::callable i_onWake,
         const std::optional<std::filesystem::path>& i_cacheFolder,
         const uint32_t i_threads) {
    if (i_cacheFolder) {
      m_rooted =
          std::make_unique<host::RootedCacheStore>(m_disk, *i_cacheFolder);
    }
    const auto wake = std::make_shared<Callback>(std::move(i_onWake));
    const nb::gil_scoped_release noGil;
    m_engine = std::make_unique<host::HostEngine>(
        i_files, m_rooted.get(), logcat::EngineSettings{},
        std::max(i_threads, 1U), [wake] { (*wake)(); });
  }
  Engine(const Engine&) = delete;
  Engine& operator=(const Engine&) = delete;
  ~Engine() { close(); }

  nb::object post(const nb::bytes& i_request) {
    host::HostEngine& engine = open();
    std::optional<std::vector<std::byte>> refused;
    {
      const nb::gil_scoped_release noGil;
      refused = engine.post(spanOf(i_request));
    }
    return toBytes(refused);
  }

  nb::object drain() {
    host::HostEngine& engine = open();
    std::optional<std::vector<std::byte>> batch;
    {
      const nb::gil_scoped_release noGil;
      batch = engine.drain();
    }
    return toBytes(batch);
  }

  // Stops the engine and its threads. An open that waits for a file gives up.
  void close() {
    if (m_engine) {
      std::unique_ptr<host::HostEngine> engine = std::move(m_engine);
      const nb::gil_scoped_release noGil;  // its threads may want the GIL
      engine.reset();
    }
  }

 private:
  host::HostEngine& open() {
    if (!m_engine) {
      throw nb::value_error("the engine is closed");
    }
    return *m_engine;
  }

  platform::DiskCacheStore m_disk;
  std::unique_ptr<host::RootedCacheStore> m_rooted;
  std::unique_ptr<host::HostEngine> m_engine;
};

std::optional<std::chrono::milliseconds> timeoutOf(
    const std::optional<double> i_seconds) {
  if (!i_seconds) {
    return std::nullopt;
  }
  return std::chrono::milliseconds(static_cast<int64_t>(*i_seconds * 1000.0));
}

}  // namespace
}  // namespace iv::python

NB_MODULE(_ivlogcat, o_module) {
  using iv::host::VirtualFileSystem;
  using iv::python::Callback;
  using iv::python::Engine;
  o_module.doc() = "The native part of ivlogcat.";

  nb::class_<VirtualFileSystem>(o_module, "VirtualFileSystem")
      .def(
          "__init__",
          [](VirtualFileSystem* o_files,
             const std::optional<double> i_timeout) {
            new (o_files) VirtualFileSystem(iv::python::timeoutOf(i_timeout));
          },
          nb::arg("timeout") = nb::none())
      .def(
          "add",
          [](VirtualFileSystem& o_files, const std::filesystem::path& i_name,
             std::filesystem::path i_diskPath, std::string i_identity) {
            o_files.add(i_name, iv::host::ServedFile{std::move(i_diskPath),
                                                     std::move(i_identity)});
          },
          nb::arg("name"), nb::arg("disk_path"), nb::arg("identity"))
      .def("complete", &VirtualFileSystem::complete, nb::arg("name"))
      .def(
          "fail",
          [](VirtualFileSystem& o_files, const std::filesystem::path& i_name,
             std::string i_why) {
            return o_files.fail(i_name, iv::base::Error{iv::base::ERROR_CODE_IO,
                                                        std::move(i_why)});
          },
          nb::arg("name"), nb::arg("why"))
      .def("remove", &VirtualFileSystem::remove, nb::arg("name"))
      .def(
          "on_open",
          [](VirtualFileSystem& o_files, nb::callable i_callback) {
            const auto callback =
                std::make_shared<Callback>(std::move(i_callback));
            o_files.onOpen([callback](const std::filesystem::path& i_name) {
              (*callback)(i_name.generic_string());
            });
          },
          nb::arg("callback"))
      .def("identity",
           [](VirtualFileSystem& o_files, const std::filesystem::path& i_name) {
             auto identity = o_files.identity(i_name);
             if (!identity) {
               throw nb::key_error(identity.error().message.c_str());
             }
             return *identity;
           });

  nb::class_<Engine>(o_module, "Engine")
      .def(nb::init<VirtualFileSystem&, nb::callable,
                    const std::optional<std::filesystem::path>&, uint32_t>(),
           nb::arg("files"), nb::arg("on_wake"),
           nb::arg("cache_folder") = nb::none(), nb::arg("threads") = 4U,
           nb::keep_alive<1, 2>())  // the files outlive the engine
      .def("post", &Engine::post, nb::arg("request"))
      .def("drain", &Engine::drain)
      .def("close", &Engine::close);
}
