#pragma once

#include <huxerui/huxerui.h>
#include <huxerui/codeeditor.h>

#include "text_file.h"
#include "recovery.h"
#include "navigation.h"
#include "tab_book.h"
#include "desktop.h"
#include "preferences.h"
#ifdef PLUMORA_WINDOWS_UPDATER
#include "windows_update.h"
#endif
#include <plumora_ui_resources.h>

#include <chrono>
#include <cmath>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <utility>

namespace plumora::ui {

using namespace huxerui;
namespace ce = huxerui::codeeditor;
namespace msg = plumora_ui::strings;
using plumora::Language;
using plumora::Appearance;
using plumora::Preferences;
using Cmd = plumora::Command;

struct DocumentState {
  std::optional<FileReference> target;
  std::string name;
  plumora::Encoding encoding = plumora::Encoding::Utf8;
  std::optional<File> local; // Windows/Linux files reopened without a picker.

  std::optional<File> Path() const { return target ? target->AsFile() : local; }
};

Task<std::optional<std::string>> ReadDocument(DocumentState info);

struct Tab {
  std::size_t id;
  ce::EditorController editor;
  State<plumora::TextStats> stats;
  State<LineEnding> preferred_ending{LineEnding::Platform};
  ce::Document document;
  ce::DocumentSnapshot baseline;
  std::chrono::steady_clock::time_point edited{};
  bool auto_paused = false;
  std::shared_ptr<ce::UndoManager> undo_history = ce::EditorOptions::CreateUndoHistory();
  std::optional<ce::TextRange> saved_range;
  std::optional<ce::ScrollMetrics> saved_scroll;
  State<std::size_t> selection{0};
  State<float> scale{1.0F};
  State<std::optional<float>> held_x{std::nullopt};
  State<float> floating_inset{0.0F};
  State<bool> can_undo{false}, can_redo{false};
  std::optional<ViewHandle> focus;
  State<DocumentState> file;
  State<bool> dirty{false};
  State<ce::TextPosition> caret{ce::TextPosition{}};
  State<std::size_t> revision{0};
  std::string recent_key;

  Tab(std::size_t id, const Preferences& preferences)
      : Tab(id, plumora::TextFile{{}, preferences.default_encoding}) {
    preferred_ending = preferences.default_ending;
  }

  Tab(std::size_t id, plumora::TextFile content, std::optional<FileReference> target = {})
      : id(id), stats(plumora::TextStats(content.text)), document(std::move(content.text)),
        baseline(document.CreateSnapshot()), file(DocumentState{target, target ? target->Name() : "", content.encoding}) {
    const auto detected = stats->LineEndings(document.GetLineCount() - 1);
    if (detected != LineEnding::None && detected != LineEnding::Mixed) preferred_ending = detected;
  }

  void Changed(const ce::TextChangedEvent& event);

  LineEnding Ending() const {
    return CurrentEnding(stats->LineEndings(document.GetLineCount() - 1), preferred_ending.Get());
  }

  void SetEnding(LineEnding ending);

  void SetZoom(int percent) const;

  void CaptureView();

  void Focus() const;
};

using Book = plumora::TabBook<Tab>;

struct Strings {
  std::shared_ptr<Resources> resources;
  Locale locale;

  template<class... Args>
  std::string operator()(StringResource key, const Args&... args) const {
    return resources->GetString(StringVariant::Format(key, args...), {.locale = locale});
  }

  std::string Name(const Tab& tab) const;
};

// Desktop pickers return paths on Windows/Linux. Apple bookmarks and Android
// document grants must be restored through the provider, never from display names.
struct History {
  State<plumora::RecentFiles> list{plumora::RecentFiles{}};
  std::map<std::string, FileReference> temporary;
  File index;

  explicit History(const File& data) : index(data.Child("recent.txt")) {
    auto saved = index.ReadString();
    if (saved.Succeeded()) list = plumora::RecentFiles::Decode(saved.Value());
  }

  void Save(plumora::RecentFiles next);

  Task<void> Forget(plumora::RecentFile entry);

  Task<void> Remember(Book::Ptr tab);
};

enum class Panel { None, Find, Replace, Line };

struct LiveDrag;

struct TabHost {
  WindowHandle window;
  State<Book> book;
};

// Capture only immutable editor snapshots on the UI thread. A lifecycle flush
// can overtake scheduled work, so never commit an older generation afterwards.
struct SessionImage {
  struct Entry {
    plumora::RecoveryTab meta;
    std::size_t revision;
    ce::DocumentSnapshot text, original;
    bool operator==(const Entry& other) const {
      return meta == other.meta && revision == other.revision;
    }
  };
  std::size_t active = 0;
  std::vector<Entry> pages;
  bool operator==(const SessionImage&) const = default;

  std::string Encode() const;
};

struct RecoveryFile {
  File file;
  std::mutex mutex;
  std::size_t committed = 0;

  explicit RecoveryFile(const File& data) : file(data.Child("session.v1")) {
    const auto retry = data.Child("session-retry.v1");
    if (retry.Exists()) file = retry;
  }

  bool Write(const SessionImage& image, std::size_t generation);
};

struct Session {
#ifdef PLUMORA_WINDOWS_UPDATER
  State<plumora::UpdateStatus> update{plumora::UpdateStatus{}};
  std::optional<WindowHandle> update_owner;
  bool startup_check_done = false;
#endif
#ifdef PLUMORA_MOBILE
  using Drafts = std::vector<SessionImage::Entry>;
  State<Drafts> drafts{Drafts{}};
#else
  std::size_t deferred_launches = 0;
#endif
  std::shared_ptr<LiveDrag> drag;
  std::shared_ptr<History> history;
  State<Preferences> preferences{Preferences{}};
  State<Book> book{Book{}};
  std::vector<WindowHandle> windows;
  State<std::size_t> window_count{1};
  std::vector<FileReference> files;
  State<std::size_t> pending{0};

  std::vector<TabHost> hosts;
  std::shared_ptr<RecoveryFile> recovery;
  std::optional<SessionImage> last;
  std::size_t generation = 0;
  bool restoring = false, failed = false;
  std::optional<WindowHandle> closing;

  SessionImage Capture() const;

  bool Flush();

  Task<void> Checkpoint(ToastHandle toast);

  void Receive(const ApplicationActivation& activation);
};

} // namespace plumora::ui
