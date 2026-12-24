#pragma once

// A client's port for tests: it keeps what the client gives it, and answers
// when the test says so. With the intents, as a UI would make them.

#include <flatbuffers/flatbuffers.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "iv/logcat/client/AppClient.h"
#include "iv/logcat/client/ClientPort.h"
#include "view_generated.h"

namespace iv::logcat {

namespace viewfb = view::fb;

struct SentMessage {
  FrameKind kind = FRAME_KIND_ENGINE_MESSAGE;
  std::vector<std::byte> bytes;
};

class FakePort : public ClientPort {
 public:
  void state(const std::span<const std::byte> i_state) override {
    const auto* const state = stateOf(i_state);
    const auto type = static_cast<size_t>(state->section_type());
    m_sections.at(type).assign(i_state.begin(), i_state.end());
    ++m_counts.at(type);
    ++states;
    if (onState) {
      onState(state->section_type());
    }
  }
  void toProgram(const FrameKind i_kind,
                 const std::span<const std::byte> i_message) override {
    sent.push_back({i_kind, {i_message.begin(), i_message.end()}});
  }
  void schedulePump() override { pumpAsked = true; }
  void chooseFiles(FilesChosen i_done) override {
    filesWanted = std::move(i_done);
  }
  void chooseSaveFile(const std::string& i_suggestedName,
                      FileNamed i_done) override {
    suggestedName = i_suggestedName;
    nameWanted = std::move(i_done);
  }
  void copyFile(const std::filesystem::path& i_source,
                const std::filesystem::path& i_destination,
                FileCopied i_done) override {
    copySource = i_source;
    copyDestination = i_destination;
    copyWanted = std::move(i_done);
  }
  void setClipboard(const std::string& i_text) override { clipboard = i_text; }

  // The newest of each section, or null if none has come. They point into the
  // port, until the section comes again.
  const viewfb::FilesSection* files() const {
    return section<viewfb::FilesSection>(viewfb::Section::FilesSection);
  }
  const viewfb::FiltersSection* filters() const {
    return section<viewfb::FiltersSection>(viewfb::Section::FiltersSection);
  }
  const viewfb::LogSection* log() const {
    return section<viewfb::LogSection>(viewfb::Section::LogSection);
  }
  const viewfb::SearchSection* search() const {
    return section<viewfb::SearchSection>(viewfb::Section::SearchSection);
  }
  const viewfb::StreamSection* stream() const {
    return section<viewfb::StreamSection>(viewfb::Section::StreamSection);
  }
  const viewfb::BookmarksSection* bookmarks() const {
    return section<viewfb::BookmarksSection>(viewfb::Section::BookmarksSection);
  }
  const viewfb::NoticesSection* notices() const {
    return section<viewfb::NoticesSection>(viewfb::Section::NoticesSection);
  }
  const viewfb::UserColorsSection* userColors() const {
    return section<viewfb::UserColorsSection>(
        viewfb::Section::UserColorsSection);
  }
  // How often a section has been sent.
  uint32_t countOf(const viewfb::Section i_type) const {
    return m_counts.at(static_cast<size_t>(i_type));
  }

  std::vector<SentMessage> sent;
  uint32_t states = 0U;
  bool pumpAsked = false;
  FilesChosen filesWanted;
  FileNamed nameWanted;
  FileCopied copyWanted;
  std::string suggestedName;
  std::filesystem::path copySource;
  std::filesystem::path copyDestination;
  std::string clipboard;
  std::function<void(viewfb::Section)> onState;

 private:
  static const viewfb::State* stateOf(
      const std::span<const std::byte> i_bytes) {
    return flatbuffers::GetRoot<viewfb::State>(i_bytes.data());
  }
  template <class T>
  const T* section(const viewfb::Section i_type) const {
    const auto& bytes = m_sections.at(static_cast<size_t>(i_type));
    return bytes.empty() ? nullptr
                         : static_cast<const T*>(stateOf(bytes)->section());
  }

  static constexpr size_t TYPES =
      static_cast<size_t>(viewfb::Section::MAX) + 1U;
  std::array<std::vector<std::byte>, TYPES> m_sections;
  std::array<uint32_t, TYPES> m_counts{};
};

// The intents, as a UI makes them.
class Intents {
 public:
  // An intent whose body i_make makes with a builder.
  template <class Make>
  static std::vector<std::byte> of(const Make& i_make) {
    flatbuffers::FlatBufferBuilder builder;
    finish(builder, i_make(builder));
    const auto bytes =
        std::as_bytes(std::span(builder.GetBufferPointer(), builder.GetSize()));
    return {bytes.begin(), bytes.end()};
  }

  static std::vector<std::byte> openPaths(
      const std::vector<std::string>& i_paths, const bool i_arrange = false) {
    return of([&](auto& o_builder) {
      const auto paths = o_builder.CreateVectorOfStrings(i_paths);
      return viewfb::CreateOpenPaths(o_builder, paths, i_arrange);
    });
  }
  static std::vector<std::byte> resized(const viewfb::PanelId i_panel,
                                        const double i_rows) {
    return of([&](auto& o_builder) {
      const auto track = viewfb::CreateTrack(o_builder, 200.0, 20.0);
      return viewfb::CreateTableResized(o_builder, i_panel, i_rows, track);
    });
  }
  static std::vector<std::byte> scrolled(const viewfb::PanelId i_panel,
                                         const double i_rows) {
    return of([&](auto& o_builder) {
      return viewfb::CreateTableScrolled(o_builder, i_panel, i_rows);
    });
  }
  static std::vector<std::byte> pressed(const viewfb::PanelId i_panel,
                                        const uint64_t i_row,
                                        const bool i_extend = false,
                                        const bool i_toggle = false) {
    return of([&](auto& o_builder) {
      return viewfb::CreateRowPressed(o_builder, i_panel, i_row, i_extend,
                                      i_toggle);
    });
  }
  static std::vector<std::byte> menuAt(const viewfb::PanelId i_panel,
                                       const uint64_t i_row) {
    return of([&](auto& o_builder) {
      return viewfb::CreateRowMenuOpened(o_builder, i_panel, i_row);
    });
  }
  static std::vector<std::byte> copy(
      const viewfb::PanelId i_panel,
      const viewfb::CopyField i_field = viewfb::CopyField::Line,
      const bool i_filter = false) {
    return of([&](auto& o_builder) {
      return viewfb::CreateCopySelection(o_builder, i_panel, i_field, i_filter);
    });
  }
  static std::vector<std::byte> bookmark(const viewfb::PanelId i_panel,
                                         const uint64_t i_row) {
    return of([&](auto& o_builder) {
      return viewfb::CreateBookmarkRow(o_builder, i_panel, i_row);
    });
  }
  static std::vector<std::byte> level(const uint8_t i_level) {
    return of([&](auto& o_builder) {
      return viewfb::CreateLevelToggle(o_builder, i_level);
    });
  }
  static std::vector<std::byte> searchEdit(const std::string& i_pattern) {
    return of([&](auto& o_builder) {
      const auto pattern = o_builder.CreateString(i_pattern);
      return viewfb::CreateSearchEdit(o_builder, pattern, true);
    });
  }
  static std::vector<std::byte> quickMessage(const std::string& i_pattern) {
    return of([&](auto& o_builder) {
      const auto pattern = o_builder.CreateString(i_pattern);
      const auto match = viewfb::CreateMatch(o_builder, pattern, true);
      return viewfb::CreateQuickEdit(o_builder, 0, 0, 0, match);
    });
  }
  static std::vector<std::byte> quickTag(const std::string& i_pattern) {
    return of([&](auto& o_builder) {
      const auto pattern = o_builder.CreateString(i_pattern);
      const auto match = viewfb::CreateMatch(o_builder, pattern, true);
      return viewfb::CreateQuickEdit(o_builder, 0, 0, match, 0);
    });
  }
  static std::vector<std::byte> quickCommit(const uint8_t i_field) {
    return of([&](auto& o_builder) {
      return viewfb::CreateQuickCommit(o_builder, i_field);
    });
  }
  // A filter on the tag, to be added.
  static std::vector<std::byte> addTagFilter(const viewfb::FilterKind i_kind,
                                             const std::string& i_tag) {
    return of([&](auto& o_builder) {
      flatbuffers::Offset<viewfb::Match> tag;
      if (!i_tag.empty()) {
        const auto pattern = o_builder.CreateString(i_tag);
        tag = viewfb::CreateMatch(o_builder, pattern, false);
      }
      const auto when = viewfb::CreatePredicate(o_builder, 0U, 0, 0, tag);
      const auto spec =
          viewfb::CreateFilterSpec(o_builder, 0U, i_kind, true, 0, when);
      return viewfb::CreateFilterAdd(o_builder, spec);
    });
  }
  // A filter on the message, to be added, in a color and a style.
  static std::vector<std::byte> addMessageFilter(
      const viewfb::FilterKind i_kind, const std::string& i_message,
      const viewfb::UserColor& i_color, const viewfb::UserColorStyle i_style) {
    return of([&](auto& o_builder) {
      const auto pattern = o_builder.CreateString(i_message);
      const auto message = viewfb::CreateMatch(o_builder, pattern, false);
      const auto when =
          viewfb::CreatePredicate(o_builder, 0U, 0, 0, 0, message);
      const auto spec = viewfb::CreateFilterSpec(o_builder, 0U, i_kind, true, 0,
                                                 when, &i_color, i_style);
      return viewfb::CreateFilterAdd(o_builder, spec);
    });
  }
  // One of the intents that say nothing more.
  template <class Body>
  static std::vector<std::byte> bare() {
    return of([](auto& o_builder) {
      return typename Body::Builder(o_builder).Finish();
    });
  }

 private:
  template <class Body>
  static void finish(flatbuffers::FlatBufferBuilder& o_builder,
                     const flatbuffers::Offset<Body> i_body) {
    o_builder.Finish(viewfb::CreateIntent(
                         o_builder, viewfb::IntentBodyTraits<Body>::enum_value,
                         i_body.Union()),
                     "IVVW");
  }
};

}  // namespace iv::logcat
