#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <memory>
#include <print>
#include <string>
#include <thread>
#include <variant>

#include "BundledFonts.h"
#include "DesktopHost.h"
#include "Options.h"
#include "Provider.h"
#include "PruneTask.h"
#include "iv/logcat/app/AppUpdate.h"
#include "iv/logcat/app/EngineSource.h"
#include "iv/logcat/app/LogcatEffects.h"
#include "iv/logcat/app/stream/StreamUpdate.h"
#include "iv/logcat/engine/LooperThread.h"
#include "iv/logcat/ui/AppView.h"
#include "iv/logcat/ui/FilterDialog.h"
#include "iv/mvu/Runtime.h"
#include "iv/ui/Fonts.h"
#include "iv/ui/Theme.h"

namespace iv::desktop {
namespace {

using Runtime = mvu::Runtime<logcat::AppUpdate>;

int32_t fail(const base::Error& i_error) {
  std::println(stderr, "iv_desktop: {}", i_error.message);
  return EXIT_FAILURE;
}

ui::ThemeMode modeOf(const logcat::ThemeChoice i_choice,
                     const ui::Window& i_window) {
  if (i_choice == logcat::THEME_CHOICE_DARK) {
    return ui::THEME_MODE_DARK;
  }
  if (i_choice == logcat::THEME_CHOICE_LIGHT) {
    return ui::THEME_MODE_LIGHT;
  }
  return i_window.systemPrefersDark() ? ui::THEME_MODE_DARK
                                      : ui::THEME_MODE_LIGHT;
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
      item.color = static_cast<uint8_t>(ui::MARK_COLOR_TEAL);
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
  const auto window = Provider<ui::Window>::create(!i_options.screenshot);
  if (!window) {
    return fail(window.error());
  }
  ui::Window& screen = **window;
  const auto fonts = ui::Fonts::load(apps::BundledFonts::data(*fontFiles));
  if (!fonts) {
    return fail(fonts.error());
  }

  const auto files = Provider<ports::FileSystem>::create();
  // A picture leaves adb and the captures alone, unless it is of a stream.
  const bool streams = !i_options.screenshot || i_options.stream;
  // Before the pool and the session, which use them as long as they live.
  const auto transport = Provider<adb::Transport>::create();
  const auto launcher = Provider<ports::ServerLauncher>::create(i_options.adb);
  std::unique_ptr<ports::DeviceService> devices;
  std::unique_ptr<ports::TempFileStore> captures;
  if (streams) {
    devices = Provider<ports::DeviceService>::create(*transport, *launcher);
    captures = Provider<ports::TempFileStore>::create();
  }
  const auto pool = Provider<platform::ThreadPool>::create();
  if (captures) {
    pool->post(std::make_unique<apps::PruneTask>(*captures));
  }
  const auto looper = std::make_shared<logcat::Looper>();
  const auto session = Provider<logcat::Session>::create(
      logcat::Ports{*files, *pool, devices.get(), captures.get()}, looper,
      screen.waker());
  const auto input = Provider<logcat::InputManager>::create(*looper);
  logcat::LooperThread thread(*looper, *session);
  DesktopHost host(screen);
  logcat::LogcatEffects effects(*input, host);
  logcat::EngineSource source(*session);
  Runtime runtime({}, effects, {source}, screen.waker());

  logcat::AppViewMemory memory;
  memory.top.theme = i_options.theme;
  // The buttons are drawn in every picture, as the window has them.
  memory.offersDevices = true;
  if (i_options.screenshot && i_options.colorTag) {
    memory.filters.selected = 1U;  // so that its buttons show
  }
  if (i_options.filterDialog) {
    logcat::FilterDialog::openNew(memory.filterDialog);
  }
  if (i_options.search) {
    memory.top.tab = logcat::TOP_TAB_SEARCH;
  }
  if (!i_options.files.empty()) {
    runtime.dispatch(logcat::ToFiles{logcat::FilesChosen{i_options.files}});
    if (!i_options.order) {
      runtime.dispatch(logcat::ToFiles{logcat::FilesOpenPressed{}});
    }
  }

  logcat::AppViewResult after;
  const auto draw = [&] {
    runtime.step();
    const ui::ThemeMode mode = modeOf(memory.top.theme, screen);
    ui::Theme::apply(mode);
    after = logcat::AppView::draw(runtime.state(), {mode, *fonts}, memory,
                                  runtime.dispatcher());
  };

  thread.start();
  int32_t code = EXIT_SUCCESS;
  if (i_options.screenshot) {
    code = screenshot(screen, runtime, i_options, *i_options.screenshot, draw);
  } else {
    const auto wake = screen.waker();
    while (screen.frame(draw)) {
      if (after.animating) {
        wake();
      }
      if (after.redrawAfter) {
        screen.redrawWithin(static_cast<uint32_t>(*after.redrawAfter * 1000.0) +
                            1U);
      }
    }
  }
  thread.shutdown();
  pool->shutdown();
  return code;
}

}  // namespace
}  // namespace iv::desktop

// `int` appears only because the language requires it for main().
int main(const int argc, const char* const argv[]) {
  // Nothing may escape main(). fputs is used because it cannot throw.
  try {
    const auto options =
        iv::desktop::OptionsParser::parse({argv + 1, argv + argc});
    if (options) {
      return iv::desktop::run(*options);
    }
    std::fputs(
        "usage: iv_desktop [--adb PATH] [FILE...]\n"
        "       iv_desktop --screenshot OUT.png [dark|light] [select] "
        "[bookmark] "
        "[filter] [order] [stream] [pause] [--quick TEXT] [--search TEXT]\n"
        "       [--color-tag TEXT] [--hide-tag TEXT] [FILE...]\n",
        stderr);
  } catch (const std::exception& error) {
    std::fputs("iv_desktop: ", stderr);
    std::fputs(error.what(), stderr);
    std::fputs("\n", stderr);
  } catch (...) {
    std::fputs("iv_desktop: unknown error\n", stderr);
  }
  return EXIT_FAILURE;
}
