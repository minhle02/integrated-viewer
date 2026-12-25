#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cwchar>
#include <exception>
#include <filesystem>
#include <format>
#include <functional>
#include <memory>
#include <optional>
#include <print>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <variant>
#include <vector>

#include "BundledFonts.h"
#include "DesktopHost.h"
#include "DesktopVolumes.h"
#include "ForkStart.h"
#include "HandOver.h"
#include "LogcatLink.h"
#include "LogcatWindow.h"
#include "MenuBarEffects.h"
#include "Options.h"
#include "Provider.h"
#include "PruneTask.h"
#include "ThemeSettings.h"
#include "WindowTitle.h"
#include "iv/base/Log.h"
#include "iv/base/PathText.h"
#include "iv/kvstorage/Store.h"
#include "iv/logcat/app/AppSettings.h"
#include "iv/logcat/app/AppUpdate.h"
#include "iv/logcat/app/EngineSource.h"
#include "iv/logcat/app/LogcatEffects.h"
#include "iv/logcat/app/StreamSource.h"
#include "iv/logcat/app/stream/StreamUpdate.h"
#include "iv/logcat/ui/FilterDialog.h"
#include "iv/menubar/app/MenuBarSource.h"
#include "iv/menubar/app/MenuBarUpdate.h"
#include "iv/menubar/ui/MenuBarView.h"
#include "iv/mvu/Runtime.h"
#include "iv/platform/CommandLine.h"
#include "iv/platform/ExecutablePath.h"
#include "iv/platform/ProcessStarter.h"
#include "iv/platform/ProgramLoop.h"
#include "iv/ports/FileRefs.h"
#include "iv/ui/Fonts.h"
#include "iv/ui/Theme.h"
#include "iv/ui/UserColor.h"

namespace iv::desktop {
namespace {

using Runtime = mvu::Runtime<logcat::AppUpdate>;

// A little over the 0.5 s that the settings wait after a change.
constexpr uint32_t SETTINGS_WAIT_MS = 510U;

int32_t fail(const base::Error& i_error) {
  IV_LOG_ERROR("{}", i_error.message);
  std::println(stderr, "iv_logcat_desktop: {}", i_error.message);
  return EXIT_FAILURE;
}

// Whether the load, and the search if one was asked for, are over and the rows
// in view have arrived. A stream is never over: it is ready once it has rows.
bool isReady(const logcat::AppState& i_state, const Options& i_options) {
  if (logcat::StreamUpdate::isShown(i_state.stream)) {
    return i_state.log.rows.rowCount > 0U && !i_state.log.rows.pending &&
           std::holds_alternative<logcat::RowsShowing>(
               i_state.log.rows.phase) &&
           !i_state.log.rows.held.empty();
  }
  if (i_state.files.open.empty()) {
    return true;
  }
  if (!std::holds_alternative<logcat::FilesLoaded>(i_state.files.phase) ||
      (i_options.search &&
       !std::holds_alternative<logcat::SearchDone>(i_state.search.phase))) {
    return false;
  }
  return !i_state.log.rows.pending &&
         std::holds_alternative<logcat::RowsShowing>(i_state.log.rows.phase) &&
         !i_state.search.results.pending;
}

// Draws until the state is ready, doing what the options ask on the way, and
// saves a picture. It gives up after 10 seconds.
template <class Draw>
int32_t screenshot(ui::Window& o_window, Runtime& o_runtime,
                   const Options& i_options,
                   const std::filesystem::path& i_picture, const Draw& i_draw) {
  const auto wake = o_window.waker();
  const auto deadline =
      std::chrono::steady_clock::now() + std::chrono::seconds(10);
  // Draws frames until i_done, or the deadline.
  const auto until = [&](const auto& i_done) {
    uint32_t settled = 0U;
    while (settled < 5U && std::chrono::steady_clock::now() < deadline) {
      wake();  // a hidden window gets no input to wake it
      if (!o_window.frame(i_draw)) {
        return false;
      }
      settled = i_done() ? settled + 1U : 0U;
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return settled >= 5U;
  };
  const auto ready = [&] { return isReady(o_runtime.state(), i_options); };

  Options loading = i_options;
  loading.search.reset();
  bool reached = until([&] { return isReady(o_runtime.state(), loading); });
  if (i_options.stream) {
    reached = until([&] {
      return logcat::StreamUpdate::canStart(o_runtime.state().stream);
    });
    o_runtime.dispatch(logcat::ToStream{logcat::StreamStartPressed{}});
    reached =
        reached && until([&] {
          return logcat::StreamUpdate::isShown(o_runtime.state().stream) &&
                 isReady(o_runtime.state(), loading);
        });
  }
  // Before any filter, so that one it hides is greyed out.
  if (i_options.bookmark) {
    const auto& held = o_runtime.state().log.rows.held;
    for (size_t index = 0U; index < std::min<size_t>(held.size(), 2U);
         ++index) {
      o_runtime.dispatch(
          logcat::ToBookmarks{logcat::BookmarkAdded{held[index]}});
    }
  }
  const auto addFilter = [&o_runtime](const logcat::FilterKind i_kind,
                                      const std::string& i_tag) {
    logcat::FilterItem item;
    item.filter.kind = i_kind;
    item.filter.when.tag = logcat::TextMatch{i_tag, false};
    if (i_kind == logcat::FILTER_KIND_COLOR) {
      item.color = ui::UserColor{ui::USER_HUE_CYAN, ui::USER_SHADE_TRUE};
    }
    o_runtime.dispatch(logcat::ToFilters{logcat::FilterAdded{item}});
  };
  if (i_options.colorTag) {
    addFilter(logcat::FILTER_KIND_COLOR, *i_options.colorTag);
  }
  if (i_options.hideTag) {
    addFilter(logcat::FILTER_KIND_NEGATIVE, *i_options.hideTag);
  }
  if (i_options.colorTag || i_options.hideTag) {
    o_runtime.dispatch(logcat::ToFilters{logcat::FiltersApplyPressed{}});
    reached = until([&] { return isReady(o_runtime.state(), loading); });
  }
  if (i_options.quickMessage) {
    o_runtime.dispatch(logcat::ToFilters{logcat::QuickEdited{
        {}, {}, {}, logcat::TextMatch{*i_options.quickMessage, true}}});
    o_runtime.dispatch(logcat::ToFilters{logcat::QuickApplyPressed{}});
    reached = until([&] { return isReady(o_runtime.state(), loading); });
  }
  if (i_options.search) {
    // As the option has always been: a regular expression.
    o_runtime.dispatch(logcat::ToSearch{logcat::SearchRegexSet{true}});
    o_runtime.dispatch(
        logcat::ToSearch{logcat::SearchEdited{{*i_options.search, true}}});
    o_runtime.dispatch(logcat::ToSearch{logcat::SearchPressed{}});
    reached = until(ready);
  }
  if (i_options.select) {
    const logcat::RowListState& rows = o_runtime.state().log.rows;
    o_runtime.dispatch(logcat::ToLog{logcat::RowsReported{
        rows.scroll, rows.visible, ui::TableSelection{1U, 1U}}});
    reached = until(ready);
  }
  if (i_options.pause) {
    o_runtime.dispatch(logcat::ToStream{logcat::StreamPausePressed{}});
    reached = until(ready);
  }
  if (!reached) {
    return fail({base::ERROR_CODE_UNKNOWN, "the window never became ready"});
  }
  const auto saved = o_window.saveFrame(i_draw, i_picture);
  return saved ? EXIT_SUCCESS : fail(saved.error());
}

int32_t run(const Options& i_options) {
  // Declared before the window, which reads from them for as long as it lives.
  const auto fontFiles = apps::BundledFonts::open();
  if (!fontFiles) {
    return fail(fontFiles.error());
  }
  const auto window = Provider<ui::Window>::create(
      !i_options.screenshot,
      apps::WindowTitle::of(i_options.title, "Integrated Viewer"));
  if (!window) {
    return fail(window.error());
  }
  ui::Window& screen = **window;
  const auto fonts = ui::Fonts::load(apps::BundledFonts::data(*fontFiles));
  if (!fonts) {
    return fail(fonts.error());
  }

  const auto disk = Provider<ports::FileSystem>::create();
  // A picture leaves adb and the captures alone, unless it is of a stream.
  const bool streams = !i_options.screenshot || i_options.stream;
  // Before the pool and the engine, which use them as long as they live.
  const auto transport = Provider<adb::Transport>::create();
  const auto launcher = Provider<ports::ServerLauncher>::create(i_options.adb);
  // The loop of the device features. It runs once they are made, and stops
  // before they end.
  std::unique_ptr<platform::ProgramLoop> loop;
  std::unique_ptr<ports::DeviceService> devices;
  std::unique_ptr<ports::TempFileStore> captures;
  // Before the engine, which follows its files.
  std::unique_ptr<logcat::CaptureService> streamer;
  // After the last feature of the loop, so that the loop stops first.
  std::optional<platform::ProgramLoop::Running> running;
  if (streams) {
    auto made = platform::ProgramLoop::make();
    if (!made) {
      return fail(made.error());
    }
    loop = std::move(*made);
    devices = Provider<ports::DeviceService>::create(loop->router(), *transport,
                                                     *launcher);
    captures = Provider<ports::TempFileStore>::create();
    streamer = Provider<logcat::CaptureService>::create(
        loop->router(), *devices, *captures, screen.waker());
    running.emplace(loop->start());
  }
  const auto files =
      Provider<platform::RoutedFileSystem>::create(*disk, captures.get());
  // A picture of the window leaves no cache beside the files it shows.
  const auto caches =
      i_options.screenshot ? nullptr : Provider<ports::CacheStore>::create();
  const auto pool = Provider<platform::ThreadPool>::create();
  if (captures) {
    pool->post(std::make_unique<apps::PruneTask>(*captures));
  }
  auto engine = Provider<logcat::Engine>::create(
      logcat::Ports{*files, *pool, streamer.get(), caches.get()},
      screen.waker());
  // A new window is a new process of this program, with the same adb. A
  // picture opens none.
  platform::ProcessStarter starter;
  DesktopHost::OpenWindow openWindow;
  if (streams) {
    openWindow = [&starter, &i_options](const std::string& i_ticket) {
      const auto program = platform::ExecutablePath::file();
      if (!program) {
        IV_LOG_ERROR("cannot open a window: the program is not known");
        return false;
      }
      std::vector<std::string> words;
      if (i_options.adb) {
        words = {"--adb", base::PathText::utf8(*i_options.adb)};
      }
      // The new window shows the same title.
      if (i_options.title) {
        words.insert(words.end(), {"--title", *i_options.title});
      }
      words.insert(words.end(), {"--fork", i_ticket});
      return starter.start(*program, words).has_value();
    };
  }
  DesktopHost host(screen, std::move(openWindow));
  logcat::Volumes volumes;
  DesktopVolumes::addTo(volumes, *pool, screen.poster(), captures.get(),
                        Provider<ports::TempFileStore>::folder());
  // The settings of the user. A picture neither reads nor changes them.
  std::unique_ptr<ports::KvBackend> settingsBackend;
  std::optional<kvstorage::Store> settings;
  if (!i_options.screenshot) {
    auto backend = Provider<ports::KvBackend>::create("default");
    if (backend) {
      settingsBackend = std::move(*backend);
      settings.emplace(kvstorage::Store::open(*settingsBackend));
    } else {
      IV_LOG_WARNING("the settings are not kept: {}", backend.error().message);
    }
  }
  kvstorage::Store* const settingsStore = settings ? &*settings : nullptr;
  logcat::LogcatEffects effects(*engine, host, volumes, &host, streamer.get(),
                                settingsStore);
  logcat::EngineSource source(*engine);
  std::vector<std::reference_wrapper<mvu::Source<logcat::AppMsg>>> sources{
      source};
  std::optional<logcat::StreamSource> streamSource;
  if (streamer) {
    sources.emplace_back(streamSource.emplace(*streamer));
  }
  Runtime runtime(logcat::AppSettings::read(settingsStore), effects,
                  std::move(sources), screen.waker());

  runtime.dispatch(logcat::AppStarted{volumes.specs()});
  // A fork goes on from the log of the window that opened it. A picture is
  // never a fork.
  const auto ticket = i_options.fork && captures
                          ? apps::ForkStart::read(*i_options.fork)
                          : std::nullopt;
  if (ticket) {
    apps::ForkStart::check(*ticket, *captures, *pool, screen.poster(),
                           runtime.dispatcher());
  }

  // The menu bar, and its link to the log. Without devices, as in a picture
  // of no stream, it has no link and no source.
  apps::LogcatLink logcatLink(runtime);
  const std::array<apps::FeatureLink*, 1U> links{&logcatLink};
  const std::span<apps::FeatureLink* const> linked =
      devices ? std::span<apps::FeatureLink* const>(links)
              : std::span<apps::FeatureLink* const>();
  apps::MenuBarEffects barEffects(linked, devices.get(), settingsStore);
  std::optional<menubar::MenuBarSource> barSource;
  std::vector<std::reference_wrapper<mvu::Source<menubar::MenuBarMsg>>>
      barSources;
  if (devices) {
    barSources.emplace_back(barSource.emplace(*devices, screen.waker()));
  }
  menubar::MenuBarState barStart = apps::ForkStart::bar(ticket);
  // The theme picked before, or the one of the picture. Empty: the system's.
  if (const auto theme = i_options.screenshot
                             ? i_options.theme
                             : apps::ThemeSettings::read(settingsStore)) {
    barStart.theme = std::string(ui::Theme::palette(*theme).name);
  }
  mvu::Runtime<menubar::MenuBarUpdate> bar(
      std::move(barStart), barEffects, std::move(barSources), screen.waker());

  logcat::AppViewMemory memory;
  // The buttons are drawn in every picture, as the window has them.
  memory.offers = {.devices = true, .newWindow = true};
  if (i_options.screenshot && i_options.colorTag) {
    memory.filters.selected = 1U;  // so that its buttons show
  }
  if (i_options.filterDialog) {
    logcat::FilterDialog::openNew(memory.filterDialog);
  }
  if (!i_options.files.empty()) {
    runtime.dispatch(logcat::ToFiles{logcat::FilesChosen{
        ports::FileRefs::of(ports::VOLUME_ID_FILES, i_options.files)}});
    if (!i_options.order) {
      runtime.dispatch(logcat::ToFiles{logcat::FilesOpenPressed{}});
    }
  }

  logcat::AppViewResult after;
  const auto draw = [&] {
    runtime.step();
    bar.step();
    apps::HandOver::run(bar.state(), linked, bar.dispatcher());
    const ui::ThemeId theme = menubar::MenuBarView::themeOf(
        bar.state().theme, screen.systemPrefersDark());
    ui::Theme::apply(theme);
    after = apps::LogcatWindow::draw(
        {.bar = bar.state(),
         .logcat = runtime.state(),
         .devices = true,
         .title = i_options.title ? std::string_view(*i_options.title)
                                  : std::string_view{}},
        {theme, *fonts}, memory, bar.dispatcher(), runtime.dispatcher());
  };

  int32_t code = EXIT_SUCCESS;
  if (i_options.screenshot) {
    code = screenshot(screen, runtime, i_options, *i_options.screenshot, draw);
  } else {
    const auto wake = screen.waker();
    while (screen.frame(draw)) {
      // When the next frame is due though nothing happens, if one is.
      std::optional<uint32_t> redrawIn;
      if (settings) {
        settings->tick(std::chrono::steady_clock::now());
        if (settings->hasPending()) {
          // A frame after the 0.5 s has the tick that writes it.
          redrawIn = SETTINGS_WAIT_MS;
        }
      }
      if (after.animating) {
        wake();
      }
      if (after.redrawAfter) {
        const auto wanted =
            static_cast<uint32_t>(*after.redrawAfter * 1000.0) + 1U;
        redrawIn = std::min(redrawIn.value_or(wanted), wanted);
      }
      if (redrawIn) {
        screen.redrawWithin(*redrawIn);
      }
    }
  }
  if (settings) {
    settings->flush();
  }
  engine.reset();  // the runtime, effects and source are done with it by now
  pool->shutdown();
  return code;
}

}  // namespace
}  // namespace iv::desktop

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

std::filesystem::path crashLogPath() {
  wchar_t exePath[MAX_PATH]{};
  ::GetModuleFileNameW(nullptr, exePath, MAX_PATH);
  return std::filesystem::path(exePath).parent_path() /
         "iv_logcat_desktop_crash.log";
}

void writeAndShow(const std::wstring& i_text) {
  if (FILE* const file = _wfopen(crashLogPath().c_str(), L"w");
      file != nullptr) {
    std::fputws(i_text.c_str(), file);
    std::fclose(file);
  }
  ::MessageBoxW(nullptr, i_text.c_str(), L"iv_logcat_desktop crashed",
                MB_OK | MB_ICONERROR);
}

// A crash (an access violation, for instance) is not a C++ exception: the
// try/catch in main() below never sees it, so it would otherwise leave no
// trace at all. This writes what Windows knows about it next to the exe
// before the process dies, so a report of "it crashed" can become an exact
// line in the source once the address is looked up against the matching .pdb.
LONG WINAPI onUnhandledException(EXCEPTION_POINTERS* const i_info) {
  const auto address =
      reinterpret_cast<uintptr_t>(i_info->ExceptionRecord->ExceptionAddress);
  HMODULE module = nullptr;
  ::GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                           GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(address), &module);
  wchar_t modulePath[MAX_PATH]{};
  if (module != nullptr) {
    ::GetModuleFileNameW(module, modulePath, MAX_PATH);
  }
  const auto base = reinterpret_cast<uintptr_t>(module);

  const std::wstring text = std::format(
      L"exception code=0x{:08X}\nfaulting address=0x{:016X}\nmodule={}\n"
      L"module base=0x{:016X}\noffset into module=0x{:X}\n",
      static_cast<uint32_t>(i_info->ExceptionRecord->ExceptionCode), address,
      module != nullptr ? modulePath : L"(unknown)", base,
      module != nullptr ? address - base : address);
  writeAndShow(text);
  return EXCEPTION_EXECUTE_HANDLER;
}

// std::terminate() (an exception that escaped a noexcept function, or one of
// the places in this codebase that calls it directly because a failure truly
// cannot be reported any other way) is not reported by the handler above: the
// UCRT's abort(), which the default terminate handler calls, kills the
// process through __fastfail, which deliberately bypasses
// SetUnhandledExceptionFilter and every other exception handler. This is
// installed instead, ahead of that default handler, to get a message out
// first. [[noreturn]] is not written on it: std::terminate_handler must still
// be a plain function pointer compatible with void(), and it must never
// return either way, by calling abort() itself at the end.
void onTerminate() {
  std::wstring why = L"(no exception was active)";
  if (std::current_exception()) {
    try {
      std::rethrow_exception(std::current_exception());
    } catch (const std::exception& error) {
      int32_t length =
          ::MultiByteToWideChar(CP_UTF8, 0, error.what(), -1, nullptr, 0);
      std::wstring wide(static_cast<size_t>(length > 0 ? length - 1 : 0),
                        L'\0');
      if (length > 0) {
        ::MultiByteToWideChar(CP_UTF8, 0, error.what(), -1, wide.data(),
                              length);
      }
      why = L"std::exception::what(): " + wide;
    } catch (...) {
      why = L"an exception not derived from std::exception";
    }
  }
  writeAndShow(L"std::terminate() was called.\n" + why + L"\n");
  std::abort();
}
#endif

// `int` appears only because the language requires it for main().
int main(const int argc, const char* const argv[]) {
#if defined(_WIN32)
  ::SetUnhandledExceptionFilter(&onUnhandledException);
  std::set_terminate(&onTerminate);
#endif
  // Nothing may escape main(). fputs is used because it cannot throw.
  try {
    const std::vector<std::string> arguments =
        iv::platform::CommandLine::arguments({argv, argv + argc});
    std::vector<const char*> words;
    for (const std::string& argument : arguments) {
      words.push_back(argument.c_str());
    }
    const auto options = iv::desktop::OptionsParser::parse(words);
    if (options) {
      return iv::desktop::run(*options);
    }
    std::fputs(
        "usage: iv_logcat_desktop [--adb PATH] [--fork TICKET] [--title TEXT]\n"
        "                         [FILE...]\n"
        "       iv_logcat_desktop --screenshot OUT.png [dark|light|THEME]\n"
        "       [select] [bookmark] [filter] [order] [stream] [pause]\n"
        "       [--quick TEXT] [--search TEXT] [--color-tag TEXT]\n"
        "       [--hide-tag TEXT] [FILE...]\n",
        stderr);
  } catch (const std::exception& error) {
    // Logging might itself throw (formatting, allocation); nothing may escape
    // main(), so that is swallowed and fputs, which cannot throw, is kept as
    // the guaranteed path.
    try {
      IV_LOG_FATAL("{}", error.what());
    } catch (...) {
    }
    std::fputs("iv_logcat_desktop: ", stderr);
    std::fputs(error.what(), stderr);
    std::fputs("\n", stderr);
  } catch (...) {
    try {
      IV_LOG_FATAL("unknown error");
    } catch (...) {
    }
    std::fputs("iv_logcat_desktop: unknown error\n", stderr);
  }
  return EXIT_FAILURE;
}
