#include <huxerui/huxerui.h>
#include <huxerui/codeeditor.h>
#include <ink/ink.h>

#include "text_file.h"
#include "recovery.h"
#include "navigation.h"
#include "markdown.h"
#include "markdown_view.h"
#include "tab_book.h"
#include "desktop.h"
#include "brand.h"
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

using namespace huxerui;
namespace ce = huxerui::codeeditor;
namespace md = plumora::markdown;
namespace msg = plumora_ui::strings;
using plumora::Language;
using plumora::Appearance;
using plumora::Preferences;
using Cmd = plumora::Command;

namespace {

constexpr float tool_radius = 8.0F;
constexpr float tab_radius = 10.0F;

const WindowOptions window_options{
    .title = "Plumora",
#ifndef PLUMORA_MOBILE
    .initial_size = {1040, 680},
    .minimum_size = Size{600, 360},
    .chrome_mode = WindowChromeMode::Custom,
    .title_bar_height = 44.0F,
#endif
};

struct DocumentState {
  std::optional<FileReference> target;
  std::string name;
  bool has_bom = false;
  std::optional<File> local; // Windows/Linux files reopened without a picker.

  std::optional<File> Path() const { return target ? target->AsFile() : local; }
};

Task<std::optional<std::string>> ReadDocument(DocumentState info) {
  auto read = info.target ? info.target->ReadBytesAsync() : info.local->ReadBytesAsync();
  auto data = co_await std::move(read);
  if (!data.Succeeded()) co_return std::nullopt;
  const auto& bytes = data.Value();
  if (bytes.empty()) co_return std::string{};
  co_return std::string(reinterpret_cast<const char*>(bytes.data()), bytes.size());
}

struct Tab {
  std::size_t id;
  ce::EditorController editor;
  State<plumora::TextStats> stats;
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

  explicit Tab(std::size_t id, plumora::TextFile content = {}, std::optional<FileReference> target = {})
      : id(id), stats(plumora::TextStats(content.text)), document(std::move(content.text)),
        baseline(document.CreateSnapshot()), file(DocumentState{target, target ? target->Name() : "", content.has_bom}) {}

  void Changed(const ce::TextChangedEvent& event) {
    edited = std::chrono::steady_clock::now();
    revision = revision.Get() + 1;
    dirty = true;
    auto next = stats.Get();
    bool valid = !event.changes.empty();
    for (const auto& edit : event.changes)
      valid = valid && next.Replace(edit.old_text, edit.new_text);
    if (!valid || next.bytes != document.GetByteLength())
      next = plumora::TextStats(document.GetText());
    stats = next;
    can_undo = editor.CanUndo();
    can_redo = editor.CanRedo();
  }

  void Zoom(int delta) const {
    const int percent = static_cast<int>(std::lround(scale.Get() * 100));
    scale = delta ? std::clamp(percent + delta, 75, 500) / 100.0F : 1.0F;
  }

  void CaptureView() {
    saved_range = editor.GetSelection();
    saved_scroll = editor.GetScrollMetrics();
    if (auto position = editor.GetCursorPosition()) caret = *position;
  }

  void Focus() const {
    if (focus) focus->RequestFocus();
  }
};

using Book = plumora::TabBook<Tab>;

struct Strings {
  std::shared_ptr<Resources> resources;
  Locale locale;

  template<class... Args>
  std::string operator()(StringResource key, const Args&... args) const {
    return resources->GetString(StringVariant::Format(key, args...), {.locale = locale});
  }

  std::string Name(const Tab& tab) const {
    return tab.file->name.empty() ? (*this)(msg::untitled, tab.id) : tab.file->name;
  }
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

  void Save(plumora::RecentFiles next) {
    list = next;
    const auto staging = index.Parent()->Child("recent.tmp");
    if (!staging.WriteString(next.Encode()) || !staging.MoveTo(index, true)) {
      staging.Delete();
      if (next.entries.empty()) index.Delete();
    }
  }

  Task<void> Forget(plumora::RecentFile entry) {
    temporary.erase(entry.key);
#if defined(__APPLE__) || defined(PLUMORA_MOBILE)
    (void)co_await FileReference::ForgetAsync("recent-" + entry.key);
#endif
    co_return;
  }

  Task<void> Remember(Book::Ptr tab) {
    const auto info = tab->file.Get();
    const auto path = info.Path();
    if ((!path && !info.target) || info.name.empty()) co_return;
    auto next = list.Get();
    auto key = tab->recent_key;
    if (path) {
      for (const auto& e : next.entries)
        if (e.location == path->Path()) key = e.key;
    }
    if (key.empty()) {
      const auto now = std::chrono::system_clock::now().time_since_epoch().count();
      key = std::to_string(now);
    }
    plumora::RecentFile entry{key, path ? path->Path() : info.name};
#if defined(__APPLE__) || defined(PLUMORA_MOBILE)
    if (!info.target) co_return;
    auto result = co_await info.target->RememberAsync("recent-" + key);
    entry.persistent = result.Succeeded();
    if (!entry.persistent) temporary.insert_or_assign(key, *info.target);
    else temporary.erase(key);
#else
    if (!path) co_return;
#endif
    tab->recent_key = key;
    auto evicted = next.Touch(entry);
    Save(std::move(next));
    if (evicted) co_await Forget(*evicted);
  }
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
    bool bom;
    bool operator==(const Entry& other) const {
      return meta == other.meta && revision == other.revision && bom == other.bom;
    }
  };
  std::size_t active = 0;
  std::vector<Entry> pages;
  bool operator==(const SessionImage&) const = default;

  std::string Encode() const {
    plumora::Recovery state;
    state.active = active;
    for (const auto& page : pages) {
      auto tab = page.meta;
      tab.bytes = plumora::TextFile{page.text.GetText(), page.bom}.Encode();
      if (tab.dirty && !tab.name.empty() && page.original.IsValid())
        tab.original = plumora::TextFile{page.original.GetText(), page.bom}.Encode();
      state.tabs.push_back(std::move(tab));
    }
    return state.Encode();
  }
};

struct RecoveryFile {
  File file;
  std::mutex mutex;
  std::size_t committed = 0;

  explicit RecoveryFile(const File& data) : file(data.Child("session.v1")) {
    const auto retry = data.Child("session-retry.v1");
    if (retry.Exists()) file = retry;
  }

  bool Write(const SessionImage& image, std::size_t generation) {
    std::lock_guard guard(mutex);
    if (generation <= committed) return true;
    committed = generation;
    if (image.pages.empty()) return file.Delete();
    auto staged = file.Parent()->Child("session.tmp");
    if (staged.WriteString(image.Encode()) && staged.MoveTo(file, true)) return true;
    staged.Delete();
    return false;
  }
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

  SessionImage Capture() const {
    SessionImage image;
    for (const auto& host : hosts) {
      if (closing == host.window) continue;
      for (const auto& tab : host.book->pages) {
        if (!tab->dirty && preferences->startup != plumora::Startup::Restore) continue;
        if (!windows.empty() && host.window == windows.back() && tab == host.book->Current())
          image.active = image.pages.size();
        const auto pos = tab->caret.Get();
        const auto& info = tab->file.Get();
        std::string path;
#if !defined(__APPLE__) && !defined(PLUMORA_MOBILE)
        if (auto local = info.Path()) path = local->Path();
#endif
        image.pages.push_back({{tab->id, pos.line, pos.column,
            static_cast<std::size_t>(std::clamp(std::lround(tab->scale.Get() * 100), 75L, 500L)),
            tab->dirty.Get(), info.name, path, tab->recent_key}, tab->revision.Get(),
            tab->document.CreateSnapshot(), tab->baseline, info.has_bom});
      }
    }
#ifdef PLUMORA_MOBILE
    // Never discard unvisited drafts migrated from a multi-tab version.
    image.pages.insert(image.pages.end(), drafts->begin(), drafts->end());
#endif
    return image;
  }

  bool Flush() {
    if (restoring || drag) return false;
    auto image = Capture();
    if (last == image) return true;
    if (!recovery->Write(image, ++generation)) return false;
    last = std::move(image);
    failed = false;
    return true;
  }

  Task<void> Checkpoint(ToastHandle toast) {
    if (restoring || drag || closing) co_return;
    auto image = Capture();
    // A cursor-only change can wait for a lifecycle flush, especially on large files.
    if (last && last->active == image.active &&
        std::ranges::equal(last->pages, image.pages, [](const auto& a, const auto& b) {
          return a.meta.id == b.meta.id && a.meta.dirty == b.meta.dirty && a.meta.key == b.meta.key &&
                 a.meta.name == b.meta.name && a.meta.path == b.meta.path && a.meta.zoom == b.meta.zoom &&
                 a.revision == b.revision && a.bom == b.bom;
        })) co_return;
    last.reset();
    const auto ticket = ++generation;
    auto saved = co_await RunWorker([](std::shared_ptr<RecoveryFile> store, SessionImage snapshot,
                                      std::size_t version) { return store->Write(snapshot, version); },
                                    recovery, image, ticket);
    if (ticket != generation) co_return;
    if (saved) last = std::move(image);
    else if (!failed) toast.Show(msg::recovery_failed);
    failed = !saved;
  }

  void Receive(const ApplicationActivation& activation) {
    if (const auto* batch = std::get_if<FileActivation>(&activation)) {
      files.insert(files.end(), batch->files.begin(), batch->files.end());
      pending = files.size();
    }
  }
};

std::string CommandLabel(const Strings& tr, Cmd command) {
#ifdef PLUMORA_MOBILE
  if (command == Cmd::New) return tr(msg::start_new);
  if (command == Cmd::NewAlt) return tr(msg::new_doc_alt);
  if (command == Cmd::Close) return tr(msg::close_doc);
#endif
  if (command >= Cmd::Tab1 && command < Cmd::Tab9)
    return tr(msg::numbered_tab, static_cast<int>(command) - static_cast<int>(Cmd::Tab1) + 1);
  static const StringResource labels[] = {
    msg::new_tab, msg::new_alt, msg::open_file, msg::save, msg::save_as,
    msg::close_tab, msg::undo, msg::redo, msg::cut, msg::copy,
    msg::paste, msg::select_all, msg::find, msg::find_replace, msg::go_to_line,
    msg::zoom_in, msg::zoom_alt, msg::zoom_out, msg::zoom_reset, msg::focus_mode,
    msg::fullscreen, msg::settings, msg::shortcuts, msg::next_tab, msg::previous_tab,
    msg::numbered_tab, msg::numbered_tab, msg::numbered_tab, msg::numbered_tab, msg::numbered_tab,
    msg::numbered_tab, msg::numbered_tab, msg::numbered_tab, msg::last_page,
  };
  static_assert(std::size(labels) == plumora::ShortcutMap::count);
  return tr(labels[static_cast<std::size_t>(command)]);
}

#ifdef PLUMORA_MOBILE
[[huxerui::composable]]
View SavePrompt(DialogContext context, std::string name, std::function<void()> save,
                std::function<void()> discard, std::function<void()> cancel) {
  const auto& c = UseTheme().colors;
  const auto choose = [context](auto fn) {
    return [context, fn] { if (context.Dismiss()) fn(); };
  };
  return ScrollView(Column {
    Text(msg::save_changes).Style({Font::System(19), c.on_surface}),
    Text(name).Style({Font::System(15), c.on_surface_variant}).LineLimit(1)
        .Overflow(TextOverflow::MiddleEllipsis),
    Button(msg::save).OnClick(choose(save)),
    Button(msg::discard).OnClick(choose(discard)).With(ink::Outlined{}),
    Button(msg::keep_editing).OnClick(choose(cancel)).With(ink::Outlined{}),
  }.With(CrossAlign(CrossAxisAlignment::Stretch), Spacing(10), Padding(18)))
      .With(Frame{.width = std::min(340.0F, UseWindow().ClientSize().width - 32.0F),
                  .max_height = std::max(100.0F, UseWindow().ClientSize().height - 48.0F)},
            Background(c.surface_container), CornerRadius(16));
}
#endif

struct Workspace {
  State<Book> book;
  State<Book::Ptr> lifted;
  State<bool> busy;
  State<bool> confirming;
  State<Panel> panel;
  State<std::size_t> panel_request;
  State<bool> panel_bottom;
  State<bool> focus_mode;
  WindowHandle window;
  ApplicationHandle app;
  std::shared_ptr<History> history;
  State<bool> allow_close;
  State<bool> settings;
  State<bool> shortcuts_page;
  State<Cmd> recording;
  TaskScope tasks;
  std::shared_ptr<FilePicker> picker;
  File temp;
  DialogHandle dialog;
  ToastHandle toast;
  Strings tr;
  std::shared_ptr<Session> session;

  Book::Ptr Active() const { return book->Current(); }

  bool Searching() const { return panel.Get() == Panel::Find || panel.Get() == Panel::Replace; }

  void DismissPanel() const {
    if (Searching() && Active()) Active()->editor.ClearSearch();
    panel = Panel::None;
    panel_bottom = false;
  }

  void SetSettings(bool visible, bool customize = false) const {
    if (confirming) return;
    recording = Cmd::Count;
    shortcuts_page = customize;
    settings = visible;
    if (visible) DismissPanel();
    else if (auto tab = Active()) tab->Focus();
  }

  void Run(Cmd action) const {
    if (confirming || recording.Get() != Cmd::Count) return;
    const auto tab = Active();
    switch (action) {
      case Cmd::New:
      case Cmd::NewAlt: New(); break;
      case Cmd::Open: Open(); break;
      case Cmd::Save:
      case Cmd::SaveAs: Save(action == Cmd::SaveAs); break;
      case Cmd::Close:
        if (settings) SetSettings(false);
        else Close(tab);
        break;
      case Cmd::Find: Show(Panel::Find); break;
      case Cmd::Replace: Show(Panel::Replace); break;
      case Cmd::Jump: Show(Panel::Line); break;
      case Cmd::Focus: FocusMode(); break;
      case Cmd::Settings: SetSettings(!settings); break;
      case Cmd::Shortcuts: SetSettings(true, true); break;
      case Cmd::Next:
      case Cmd::Previous: Cycle(action == Cmd::Previous); break;
      case Cmd::ZoomIn:
      case Cmd::ZoomPlus: Zoom(10); break;
      case Cmd::ZoomOut: Zoom(-10); break;
      case Cmd::ZoomReset: Zoom(0); break;
      case Cmd::Fullscreen:
#ifndef PLUMORA_MOBILE
        window.SetFullscreen(!window.IsFullscreen());
#endif
        break;
      case Cmd::Undo: case Cmd::Redo: case Cmd::Cut: case Cmd::Copy: case Cmd::Paste: case Cmd::All:
        if (!tab || settings) return;
        if (action == Cmd::Undo) tab->editor.Undo();
        if (action == Cmd::Redo) tab->editor.Redo();
        if (action == Cmd::Cut) tab->editor.CutToClipboard();
        if (action == Cmd::Copy) tab->editor.CopyToClipboard();
        if (action == Cmd::Paste) tab->editor.PasteFromClipboard();
        if (action == Cmd::All) tab->editor.SelectAll();
        tab->Focus();
        break;
      default:
        if (tab && action >= Cmd::Tab1 && action <= Cmd::Tab9)
          Select(action == Cmd::Tab9 ? book->pages.size() - 1 :
                 static_cast<std::size_t>(action) - static_cast<std::size_t>(Cmd::Tab1));
    }
  }

  void About() const {
    dialog.Show(msg::about, "Plumora  ·  " + tr(msg::version, PLUMORA_VERSION) +
        "\n© 2026 FarnaHerry  ·  MIT\nHuxerUI  ·  Ink  ·  Lib-CodeEditor", msg::got_it);
  }

  void Show(Panel type) const {
    if (confirming || !Active()) return;
    settings = false;
    if (type == Panel::Line) DismissPanel();
    else if (!Searching()) panel_bottom = window.ClientSize().width < 500;
    panel = type;
    panel_request = panel_request.Get() + 1;
  }

  void FocusMode() const {
    if (confirming || !Active()) return;
    settings = false;
    DismissPanel();
    focus_mode = !focus_mode;
    Active()->Focus();
  }

  void Select(std::size_t index) const {
    if (confirming || index >= book->pages.size()) return;
    settings = false;
    DismissPanel();
    book.Update([index](Book& tabs) { tabs.Select(index); });
    Active()->Focus();
  }

  void Cycle(bool backwards) const {
    if (confirming) return;
    settings = false;
    DismissPanel();
    book.Update([backwards](Book& tabs) { tabs.Cycle(backwards); });
  }

#ifdef PLUMORA_MOBILE
  void BeforeReplace(std::function<void()> proceed) const {
    if (busy || confirming || session->restoring) return;
    const auto tab = Active();
    if (!tab || !tab->dirty) return proceed();
    confirming = true;
    auto cancel = [w = *this] {
      w.confirming = false;
      if (auto active = w.Active()) active->Focus();
    };
    auto save = [w = *this, proceed] {
      w.confirming = false;
      w.Save(false, {}, proceed);
    };
    auto discard = [w = *this, proceed] {
      w.confirming = false;
      // Leave the draft intact until the picker and the read both succeed.
      proceed();
    };
    auto id = std::make_shared<LayerId>();
    *id = dialog.Show([name = tr.Name(*tab), save, discard, cancel](DialogContext ctx) {
          return SavePrompt(ctx, name, save, discard, cancel);
        },
        DialogOptions{.dismiss_on_outside_press = false, .on_dismiss_request = [dialog = dialog, id, cancel] {
          if (dialog.Dismiss(*id)) cancel();
        }});
  }

  void RecoverDraft(std::size_t id) const {
    if (Active() || busy || confirming) return;
    auto drafts = session->drafts.Get();
    const auto found = std::ranges::find_if(drafts, [id](const auto& d) { return d.meta.id == id; });
    if (found == drafts.end()) return;
    auto tab = std::make_shared<Tab>(id, plumora::TextFile{found->text.GetText(), found->bom});
    tab->file = DocumentState{{}, found->meta.name, found->bom};
    tab->dirty = true;
    tab->scale = found->meta.zoom / 100.0F;
    const auto line = std::min(found->meta.line, tab->document.GetLineCount() - 1);
    tab->caret = ce::TextPosition{line, std::min(found->meta.column, tab->document.GetLineColumns(line))};
    drafts.erase(found);
    session->drafts = std::move(drafts);
    book = Book{{std::move(tab)}, 0};
    if (!session->Flush()) toast.Show(msg::recovery_failed);
  }
#endif

  void New() const {
    if (confirming || session->restoring) return;
#ifdef PLUMORA_MOBILE
    BeforeReplace([w = *this] {
      w.settings = false;
      w.DismissPanel();
      w.book.Update([](Book& tabs) { tabs.Replace(); });
      if (!w.session->Flush()) w.toast.Show(msg::recovery_failed);
    });
#else
    settings = false;
    DismissPanel();
    book.Update([](Book& tabs) { tabs.Add(); });
#endif
  }

  void Zoom(int delta) const {
    if (auto tab = Active()) tab->Zoom(delta);
  }

  void Confirm(StringVariant message, std::function<void()> proceed) const {
    if (confirming || busy) return;
    confirming = true;
    dialog.Show(msg::discard_title, std::move(message), msg::discard, msg::keep_editing,
        [flag = confirming, proceed] { flag = false; proceed(); },
        [flag = confirming] { flag = false; },
        DialogOptions{.dismiss_on_outside_press = false, .dismiss_on_cancel = false});
  }

  void Exit() const {
    // A host can decline the request. Keep the document and its dirty flag intact.
    allow_close = true;
#ifdef __ANDROID__
    // The Android host finishes its activities during application shutdown.
    app.Quit();
#else
    window.Close();
#endif
    allow_close = false;
  }

  void Close(Book::Ptr tab) const {
    if (confirming || busy) return;
    if (!tab) return;
    auto close = [w = *this, tab] {
      if (w.Active() == tab) w.DismissPanel();
      w.book.Update([tab](Book& tabs) { tabs.Close(tab); });
      if (!w.session->Flush()) w.toast.Show(msg::recovery_failed);
      if (!w.Active()) w.focus_mode = false;
      else if (w.panel.Get() == Panel::None) w.Active()->Focus();
    };
#ifdef PLUMORA_MOBILE
    BeforeReplace(close);
#else
    if (tab->dirty) Confirm(tr(msg::unsaved_tab, tr.Name(*tab)), close);
    else close();
#endif
  }

  Task<bool> Load(DocumentState info, std::string key, std::size_t revision) const {
    const auto path = info.Path();
    const auto& pages = book->pages;
    auto existing = std::find_if(pages.begin(), pages.end(), [&](const auto& page) {
      return (!key.empty() && page->recent_key == key) || (path && path == page->file->Path());
    });
    if (existing != pages.end()) {
      Select(static_cast<std::size_t>(existing - pages.begin()));
      co_await history->Remember(Active());
      co_return true;
    }
    auto data = co_await ReadDocument(info);
    if (!data) {
      if (key.empty()) toast.Show(msg::read_failed);
      co_return false;
    }
    auto decoded = plumora::Decode(*data);
    if (!decoded) {
      toast.Show(msg::invalid_text);
      co_return true;
    }
#ifdef PLUMORA_MOBILE
    // Input may still arrive during a provider read. The earlier decision
    // only applied to the revision that was visible when opening began.
    if (auto current = Active(); current && current->revision.Get() != revision) {
      toast.Show(msg::changed_during_open);
      co_return true;
    }
#endif
    settings = false;
    DismissPanel();
    book.Update([&](Book& tabs) {
#ifdef PLUMORA_MOBILE
      tabs.Replace(std::move(*decoded), info.target);
#else
      auto first = tabs.Current();
      if (tabs.pages.size() == 1 && first->id == 1 && first->file->name.empty() && !first->dirty && !first->revision)
        tabs.pages.clear();
      tabs.Add(std::move(*decoded), info.target);
#endif
      auto tab = tabs.Current();
      if (info.local) {
        info.has_bom = tab->file->has_bom;
        tab->file = info;
      }
      tab->recent_key = key;
    });
    co_await history->Remember(Active());
#ifdef PLUMORA_MOBILE
    if (!session->Flush()) toast.Show(msg::recovery_failed);
#endif
    co_return true;
  }

  void Open(std::vector<FileReference> requested = {}) const {
#ifdef PLUMORA_MOBILE
    BeforeReplace([w = *this, requested = std::move(requested)] { w.BeginOpen(requested); });
#else
    BeginOpen(std::move(requested));
#endif
  }

  void BeginOpen(std::vector<FileReference> requested) const {
    if (busy || confirming) return;
    busy = true;
    tasks.Launch([w = *this, requested = std::move(requested)]() -> Task<void> {
      const auto revision = w.Active() ? w.Active()->revision.Get() : 0;
      auto files = requested;
#ifdef PLUMORA_MOBILE
      if (files.empty()) {
        if (auto file = co_await w.picker->OpenFileAsync()) files.push_back(*file);
      } else if (files.size() > 1) {
        w.toast.Show(msg::one_file);
        files.erase(files.begin() + 1, files.end());
      }
#else
      if (files.empty()) files = co_await w.picker->OpenFilesAsync();
#endif
      for (const auto& source : files) {
        DocumentState info{source, source.Name()};
        co_await w.Load(std::move(info), {}, revision);
      }
      w.busy = false;
      if (auto active = w.Active()) active->Focus();
    });
  }

  void Recent(plumora::RecentFile entry) const {
#ifdef PLUMORA_MOBILE
    if (auto tab = Active(); tab && tab->recent_key == entry.key) return tab->Focus();
    BeforeReplace([w = *this, entry] { w.BeginRecent(entry); });
#else
    BeginRecent(std::move(entry));
#endif
  }

  void BeginRecent(plumora::RecentFile entry) const {
    if (busy || confirming) return;
    busy = true;
    tasks.Launch([w = *this, entry]() -> Task<void> {
      const auto revision = w.Active() ? w.Active()->revision.Get() : 0;
      DocumentState info;
      const auto& pages = w.book->pages;
      auto open = std::find_if(pages.begin(), pages.end(),
          [&](const auto& tab) { return tab->recent_key == entry.key; });
      if (open != pages.end()) {
        info = (*open)->file.Get();
      } else {
#if defined(__APPLE__) || defined(PLUMORA_MOBILE)
        if (entry.persistent) {
          auto restored = co_await FileReference::RestoreAsync("recent-" + entry.key);
          if (restored.Succeeded()) info.target = restored.Value();
        } else if (auto it = w.history->temporary.find(entry.key); it != w.history->temporary.end()) {
          info.target = it->second;
        }
        if (info.target) info.name = info.target->Name();
#else
        try {
          File path(entry.location);
          if (path.Path() == entry.location) {
            info.local = path;
            info.name = path.Name();
          }
        } catch (const std::invalid_argument&) {
          // Invalid paths in an old or damaged history are removed like missing files.
        }
#endif
      }
      bool loaded = false;
      if (info.local || info.target) loaded = co_await w.Load(std::move(info), entry.key, revision);
      if (!loaded) {
        auto next = w.history->list.Get();
        next.Remove(entry.key);
        w.history->Save(std::move(next));
        co_await w.history->Forget(entry);
        w.toast.Show(msg::recent_missing);
      }
      w.busy = false;
      if (auto active = w.Active()) active->Focus();
    });
  }

  void ClearRecent() const {
    if (busy || confirming) return;
    busy = true;
    tasks.Launch([w = *this]() -> Task<void> {
      const auto old = w.history->list.Get();
      w.history->Save({});
      for (const auto& entry : old.entries) co_await w.history->Forget(entry);
      w.busy = false;
    });
  }

  Task<void> Restore() const {
    auto& backup = session->recovery->file;
    auto raw = co_await backup.ReadStringAsync();
    std::optional<plumora::Recovery> state;
    if (raw.Succeeded())
      state = co_await RunWorker([](std::string text) { return plumora::Recovery::Parse(text); },
                                 std::move(raw.Value()));
    Book restored;
    bool copy = false;
    if (state) {
#ifdef PLUMORA_MOBILE
      Session::Drafts drafts;
      for (auto& item : state->TakeInactiveDrafts()) {
        Book::next_id = std::max(Book::next_id, item.id + 1);
        auto decoded = plumora::Decode(item.bytes);
        item.bytes = {};
        auto text = ce::Document(std::move(decoded->text)).CreateSnapshot();
        drafts.push_back({std::move(item), 0, text, {}, decoded->has_bom});
      }
      session->drafts = std::move(drafts);
#endif
      for (const auto& item : state->tabs) {
        DocumentState info{{}, item.name};
#if defined(__APPLE__) || defined(PLUMORA_MOBILE)
        if (!item.key.empty()) {
          auto grant = co_await FileReference::RestoreAsync("recent-" + item.key);
          if (grant.Succeeded()) info.target = grant.Value();
        }
#else
        if (!item.path.empty()) {
          try {
            File path(item.path);
            if (path.Path() == item.path) info.local = path;
          } catch (const std::invalid_argument&) {}
        }
#endif
        std::optional<std::string> disk;
        if (info.target || info.local) {
          auto result = co_await ReadDocument(info);
          if (result && plumora::Decode(*result)) disk = std::move(result);
        }
        const auto source = plumora::Resolve(item, disk);
        if (source == plumora::RestoreSource::Copy) {
          copy = true;
          info.target.reset();
          info.local.reset();
        }
        const bool from_disk = source == plumora::RestoreSource::Disk;
        auto content = plumora::Decode(from_disk ? *disk : item.bytes);
        info.has_bom = content->has_bom;
        auto tab = std::make_shared<Tab>(item.id, std::move(*content));
        Book::next_id = std::max(Book::next_id, item.id + 1);
        tab->file = info;
        if (info.local || info.target) tab->recent_key = item.key;
        tab->dirty = !from_disk && (item.dirty || source == plumora::RestoreSource::Copy);
        if (tab->dirty && disk && source == plumora::RestoreSource::Draft)
          tab->baseline = ce::Document(plumora::Decode(*disk)->text).CreateSnapshot();
        tab->scale = item.zoom / 100.0F;
        const auto line = std::min(item.line, tab->document.GetLineCount() - 1);
        tab->caret = ce::TextPosition{line, std::min(item.column, tab->document.GetLineColumns(line))};
        restored.pages.push_back(std::move(tab));
      }
      restored.Select(state->active);
      if (copy) toast.Show(msg::recovery_copy);
    } else {
      // Keep even an unreadable session available for manual recovery.
      const auto id = std::chrono::system_clock::now().time_since_epoch().count();
      if (!backup.MoveTo(backup.Parent()->Child("session-" + std::to_string(id) + ".bak")))
        session->recovery->file = backup.Parent()->Child("session-retry.v1");
      toast.Show(msg::recovery_invalid);
      if (session->files.empty() && session->preferences->startup == plumora::Startup::Blank) restored.Add();
    }
    book = std::move(restored);
    session->restoring = false;
    busy = false;
  }

  void AutoSave(bool background = false) const {
    if (busy || confirming || session->drag || !session->preferences->auto_save) return;
    for (const auto& tab : book->pages) {
      const auto& info = tab->file.Get();
      if (!tab->dirty || tab->auto_paused || (!info.local && (!info.target || !info.target->CanWrite()))) continue;
      if (!background && std::chrono::steady_clock::now() - tab->edited < std::chrono::seconds(2)) continue;
      Save(false, tab);
      break;
    }
  }

  void Save(bool save_as, Book::Ptr automatic = {}, std::function<void()> after_save = {}) const {
    if (busy || confirming) return;
    auto tab = automatic ? automatic : Active();
    if (!tab) return;
    busy = true;
    tasks.Launch([w = *this, save_as, tab, automatic, after_save, snapshot = tab->document.CreateSnapshot(),
                  version = tab->revision.Get()]() -> Task<void> {
      auto info = tab->file.Get();
      if (automatic) {
        if (info.local && !info.local->OpenRandomAccess(FileAccessMode::ReadWrite).Succeeded()) {
          tab->auto_paused = true;
          w.toast.Show(msg::not_saved);
          w.busy = false;
          co_return;
        }
        const auto disk = co_await ReadDocument(info);
        if (!disk || *disk != plumora::TextFile{tab->baseline.GetText(), info.has_bom}.Encode()) {
          tab->auto_paused = true;
          w.toast.Show(msg::auto_conflict);
          w.busy = false;
          co_return;
        }
        if (version != tab->revision || !w.session->preferences->auto_save) {
          w.busy = false;
          co_return;
        }
      }
      auto output = plumora::TextFile{snapshot.GetText(), info.has_bom}.Encode();
      const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
      const auto staged = w.temp.Child("plumora-" + std::to_string(stamp) + ".txt");
      bool saved = false;
      if (co_await staged.WriteStringAsync(std::move(output))) {
        if (!save_as && info.local) {
          // Stage a sibling for atomic replacement even if temporary storage is on another volume.
          const auto sibling = info.local->Parent()->Child(staged.Name() + ".tmp");
          if (co_await staged.CopyToAsync(sibling)) {
            saved = co_await sibling.MoveToAsync(*info.local, true);
            if (!saved) co_await sibling.DeleteAsync();
          }
        } else if (!save_as && info.target && info.target->CanWrite()) {
          saved = co_await info.target->ReplaceWithAsync(staged);
        } else if (!automatic) {
          SaveFileOptions options;
          options.suggested_name = info.name.empty() ? w.tr(msg::default_file) : info.name;
          auto result = co_await w.picker->SaveFileAsync(staged, options);
          saved = result.saved;
          if (saved) {
            tab->recent_key.clear();
            info.local.reset();
            info.target = result.destination;
            info.name = info.target ? info.target->Name() : options.suggested_name;
            tab->file = std::move(info);
            if (tab->file->target) co_await w.history->Remember(tab);
          }
        }
      }
      co_await staged.DeleteAsync();
      w.busy = false;
      if (saved) {
        tab->baseline = snapshot;
        tab->auto_paused = false;
        if (version == tab->revision) tab->dirty = false;
      } else if (automatic) tab->auto_paused = true;
      if (!automatic || !saved) w.toast.Show(saved ? msg::saved : msg::not_saved);
      if (after_save && saved && !tab->dirty && w.Active() == tab) {
        after_save();
        co_return;
      }
      if (!automatic && w.Active() == tab) tab->Focus();
    });
  }
};

View Tool(ImageVariant image, StringVariant label, std::function<void()> action) {
  return IconButton(image, label).OnClick(std::move(action))
      .With(Background(Color::Transparent()), Tooltip(label));
}

[[huxerui::composable]]
View SearchPanel(Workspace w) {
  auto query = UseState(TextEditingValue{});
  auto replacement = UseState(TextEditingValue{});
  auto field = UseViewHandle();
  const bool expanded = w.panel.Get() == Panel::Replace;
  Lifecycle([field] { field.RequestFocus(); }, w.panel_request.Get());
  // CodeEditor invalidates its matches on every edit, including replace and undo.
  Lifecycle([w, query] {
    if (!query->composition && !query->text.empty())
      w.Active()->editor.Search({.pattern = query->text});
  }, w.Active()->revision.Get());
  const auto navigate = [w, query](bool previous) {
    if (query->composition) return;
    auto tab = w.Active();
    if (query->text.empty() || !(previous ? tab->editor.FindPreviousSearchMatch()
                                         : tab->editor.FindNextSearchMatch()))
      w.toast.Show(msg::no_matches);
  };
  const auto replace = [w, query, replacement](bool all) {
    if (query->text.empty() || query->composition || replacement->composition) return;
    auto tab = w.Active();
    const auto result = tab->editor.GetSearchState();
    if (!result || !result->match_count || result->pattern != query->text) {
      w.toast.Show(msg::no_matches);
      return;
    }
    if (!all) {
      if (!tab->editor.ReplaceCurrentSearchMatch(replacement->text)) w.toast.Show(msg::no_matches);
    } else if (tab->editor.ReplaceAllSearchMatches(replacement->text)) {
      w.toast.Show(result->match_count == 1 ? w.tr(msg::replaced_one) :
                   w.tr(msg::replaced_many, result->match_count));
    }
  };
  const auto center = CrossAlign(CrossAxisAlignment::Center);
  const auto toggle = [w, expanded, field] {
    w.panel = expanded ? Panel::Find : Panel::Replace;
    field.RequestFocus();
  };
  auto input = TextField(query).Placeholder(msg::find)
      .InputConfiguration({.action = TextInputAction::Search, .autocorrect = false})
      .OnChanged([w, query](const TextEditingValue& value) {
        const bool changed = query->text != value.text || query->composition.has_value();
        query = value;
        if (!changed || value.composition) return;
        if (value.text.empty()) w.Active()->editor.ClearSearch();
        else w.Active()->editor.Search({.pattern = value.text});
      }).OnSubmitted([navigate] { navigate(false); }).With(field, Grow());
  std::vector<View> rows;
  rows.push_back(Row {
    Tool(expanded ? ink::icons::down : ink::icons::right,
         msg::toggle_replace, toggle),
    std::move(input),
    Tool(ink::icons::up, msg::previous, [navigate] { navigate(true); }).With(PreventFocusChange{}),
    Tool(ink::icons::down, msg::find_next, [navigate] { navigate(false); }).With(PreventFocusChange{}),
    Tool(ink::icons::close, msg::close, [w] { w.DismissPanel(); }),
  }.With(center));
  if (expanded) {
    rows.push_back(Row {
      Tool(plumora_ui::images::panel_flip, msg::flip_panel, [w] { w.panel_bottom = !w.panel_bottom; }),
      TextField(replacement).Placeholder(msg::replace_with)
          .OnChanged([replacement](const TextEditingValue& value) { replacement = value; })
          .OnSubmitted([replace] { replace(false); }).With(Grow()),
      Tool(plumora_ui::images::replace_one, msg::replace_one, [replace] { replace(false); }).With(PreventFocusChange{}),
      Tool(plumora_ui::images::replace_every, msg::replace_all, [replace] { replace(true); }).With(PreventFocusChange{}),
      Row{}.With(Frame{.width = 40.0F}),
    }.With(center));
  }
  return Column(std::move(rows)).With(Spacing(6), CrossAlign(CrossAxisAlignment::Stretch));
}

[[huxerui::composable]]
View LinePanel(Workspace w) {
  auto input = UseState(TextEditingValue{});
  auto field = UseViewHandle();
  Lifecycle([field] { field.RequestFocus(); }, w.panel_request.Get());
  const auto jump = [w, input, field] {
    if (input->composition) return;
    auto tab = w.Active();
    const auto count = tab->document.GetLineCount();
    const auto line = plumora::LineIndex(input->text, count);
    if (!line) {
      field.RequestFocus();
      w.toast.Show(w.tr(msg::line_error, count));
      return;
    }
    tab->editor.GotoPosition({*line, 0});
    w.DismissPanel();
  };
  return Row {
    TextField(input).Placeholder(w.tr(msg::line_hint, w.Active()->document.GetLineCount()))
        .InputConfiguration({.type = TextInputType::Number, .action = TextInputAction::Go})
        .OnChanged([input](const TextEditingValue& value) { input = value; })
        .OnSubmitted(jump).With(field, Grow()),
    Button(msg::jump).OnClick(jump),
    Tool(ink::icons::close, msg::close, [w] { w.DismissPanel(); }),
  }.With(Spacing(6), CrossAlign(CrossAxisAlignment::Center));
}

[[huxerui::composable]]
View FloatingPanel(Workspace w) {
  const auto& c = UseTheme().colors;
  const bool jump = w.panel.Get() == Panel::Line;
  auto edge = c.outline;
  edge.alpha *= 0.40F;
  auto shade = Color::Black();
  shade.alpha = 0.22F;
  const auto margin = UseWindow().ClientSize().width < 500 ? 6.0F : 14.0F;
  auto card = Column {
    jump ? LinePanel(w) : SearchPanel(w),
  }.With(CrossAlign(CrossAxisAlignment::Stretch), Padding(8), Background(c.surface_container),
      CornerRadius(10), Border(edge), Shadow{shade, {0, 4}, 14});
  return Stack{std::move(card).With(Frame{.width = jump ? 380.0F : 460.0F})}
      .With(Align(HorizontalAlignment::End, w.panel_bottom ? VerticalAlignment::End : VerticalAlignment::Start),
            Padding(margin));
}

FontFamily EditorFont(const std::string& name) {
  if (name.empty()) return FontFamily::System();
  if (name == ":mono") return FontFamily::Monospace();
  return FontFamily::Named(name);
}

[[huxerui::composable]]
View EditorPage(Book::Ptr tab, bool selected, bool searching, bool wrap, bool wysiwyg,
                float font_size, std::string family) {
  const auto& theme = UseTheme();
  const auto& c = theme.colors;
  auto focus = UseViewHandle();
  // The document survives host recreation. A controller can bind to only one mounted view.
  auto controller = ce::UseCodeEditor();
  Lifecycle([tab, controller, focus] {
    tab->editor = controller;
    tab->focus = focus;
    const auto range = std::exchange(tab->saved_range, {});
    if (range && !range->isCollapsed()) controller.SetSelection(*range);
    else {
      if (tab->caret.Get() != ce::TextPosition{}) controller.GotoPosition(tab->caret.Get());
      tab->selection = 0;
    }
    if (auto scroll = std::exchange(tab->saved_scroll, {}))
      controller.SetScroll(scroll->scroll_x, scroll->scroll_y);
    tab->can_undo = controller.CanUndo();
    tab->can_redo = controller.CanRedo();
    return [tab, controller] {
      // Another window may already have mounted this document.
      if (tab->editor == controller) tab->focus.reset();
    };
  });
  const Strings tr{UseService<Resources>(), UseEnvironment<Locale>()};
  Lifecycle([tab, tr] {
    tab->editor.SetContextMenuItemProvider([tr](const ce::ContextMenuRequest& request) {
      std::vector<ce::ContextMenuSection> sections;
      if (!request.link_target.empty())
        sections.push_back({{{"open_link", tr(msg::open_link)}, {"copy_link", tr(msg::copy_link)}}});
      if (request.has_selection)
        sections.push_back({{{"cut", tr(msg::cut)}, {"copy", tr(msg::copy)}}});
      sections.push_back({{{"paste", tr(msg::paste)}, {"select_all", tr(msg::select_all)}}});
      return sections;
    });
    tab->editor.SetSelectionMenuItemProvider([tr](const ce::TextRange&) {
      return std::vector<ce::SelectionMenuItem>{
          {"cut", tr(msg::cut)}, {"copy", tr(msg::copy)},
          {"paste", tr(msg::paste)}, {"select_all", tr(msg::select_all)}};
    });
  }, tr.locale, selected);
  Lifecycle([focus, selected, searching] {
    if (selected && !searching) focus.RequestFocus();
  }, selected, searching);
  ce::EditorOptions options;
  options.focus_handle = focus;
  options.document = tab->document;
  options.undo_history = tab->undo_history;
  auto& settings = options.settings;
  settings.editor_text_size = font_size;
  settings.scale = tab->scale.Get();
  settings.font_family = EditorFont(family);
  settings.wrap_mode = wrap ? ce::WrapMode::WORD_BREAK : ce::WrapMode::NONE;
  settings.gutter_visible = false;
  settings.show_split_line = false;
  settings.auto_indent_mode = ce::AutoIndentMode::NONE;
  settings.backspace_unindent = false;
  settings.insert_spaces = false;
  settings.line_spacing_mult = 1.55F;
  settings.current_line_render_mode = ce::CurrentLineRenderMode::NONE;
  options.theme = ce::EditorTheme::FromThemeSpec(theme);
  options.theme->background_color = c.background;
  // This CodeEditor revision still paints the gutter numbers when its width is zero.
  options.theme->line_number_color = Color::Transparent();
  options.theme->current_line_number_color = Color::Transparent();
  options.theme->text_color = c.on_surface;
  options.theme->cursor_color = c.secondary;
  options.theme->search_current_border_color = c.secondary;
  const auto markdown = UseState(std::make_shared<md::LiveMarkdown>());
  if (wysiwyg) {
    md::RegisterStyles(*options.theme, c.on_surface, c.on_surface_variant, c.secondary, c.surface_container_high);
    options.decoration_providers.push_back(markdown.Get());
  }
  return ce::CodeEditor(controller, std::move(options))
      .On<ce::EditorEvents::TextChanged>([tab](const ce::TextChangedEvent& event) {
        tab->Changed(event);
      })
      .On<ce::EditorEvents::ScaleChanged>([tab](const ce::ScaleChangedEvent& event) {
        tab->scale = event.scale;
      })
      .On<ce::EditorEvents::SelectionChanged>([tab](const ce::SelectionChangedEvent& event) {
        if (!event.selection) {
          tab->selection = 0;
          return;
        }
        const auto range = event.selection->normalized();
        const auto breaks = range.end.line - range.start.line;
        const bool all = range.start == ce::TextPosition{} && range.end.line + 1 == tab->document.GetLineCount()
            && range.end.column == tab->document.GetLineColumns(range.end.line);
        tab->selection = breaks + (all ? tab->stats->characters :
            plumora::TextStats(tab->document.CreateSnapshot().GetRangeText(range)).characters);
      })
      .On<ce::EditorEvents::CursorChanged>([tab](const ce::CursorChangedEvent& event) {
        tab->caret = event.cursor_position;
      })
      .With(Padding(EdgeInsets::Symmetric(0, 16)));
}

struct Options {
  State<Preferences> values;
  File directory;
  ToastHandle toast;

  template<class T>
  void Set(T Preferences::* field, T value) const {
    auto next = values.Get();
    if (next.*field == value) return;
    next.*field = value;
    values = next;
    const auto temp = directory.Child("preferences.tmp");
    if (!temp.WriteString(next.Encode()) || !temp.MoveTo(directory.Child("preferences.ini"), true)) {
      temp.Delete();
      toast.Show(msg::pref_error);
    }
  }
};

#ifndef PLUMORA_MOBILE
View WindowContent(State<Book> book);

// Keep the original drag source mounted until the platform ends its pointer
// sequence. The document itself has exactly one owner, even before mouse-up.
struct LiveDrag {
  TabHost owner;
  Book::Ptr page;
  Book::Ptr originally_active;
  std::size_t original_index;
  std::optional<TabHost> floating;
  Book::Ptr previous;
  bool failed = false;
  std::size_t motion = 0;
  bool single = false;
  bool maximized = false;
  std::optional<Point> original_position;
  Point grab{};
  float grab_in_tab = 0;
  float original_inset = 0;

  Point Position(Point origin, Point pointer) const {
    return {origin.x + pointer.x - grab.x, origin.y + pointer.y - grab.y};
  }

  bool Move(const TabHost& target, std::size_t slot) {
    if (!target.window.IsOpen() || !owner.window.IsOpen()) return false;
    auto from = owner.book.Get();
    if (owner.window == target.window) {
      if (!from.MoveTo(page, from, slot)) return false;
      owner.book = std::move(from);
      return true;
    }
    auto to = target.book.Get();
    const auto selected = to.Current();
    if (!from.MoveTo(page, to, slot)) return false;
    from.SelectPage(previous);
    previous = selected;
    page->CaptureView();
    owner.book = std::move(from);
    if (floating && owner.window == floating->window) owner.window.Hide();
    target.book = std::move(to);
    owner = target;
    return true;
  }
};

struct TabDrag {
  Workspace source;
  Book::Ptr page;
  float inset;

  std::shared_ptr<LiveDrag> Live() const {
    auto drag = source.session->drag;
    return drag && drag->page == page ? drag : nullptr;
  }

  bool Ready() const {
    return source.window.IsOpen() && !source.busy && !source.confirming &&
           (Live() || std::ranges::find(source.book->pages, page) != source.book->pages.end());
  }

  void Over(const Workspace& target, std::size_t slot, float pointer) const {
    if (!Ready() || !target.window.IsOpen() || target.busy || target.confirming ||
        target.focus_mode || target.settings) return;
    auto drag = Live();
    if (!drag) return;
    ++drag->motion;
    if (drag->floating && target.window == drag->floating->window) return;
    page->floating_inset = 0.0F;
    page->held_x = pointer - drag->grab_in_tab;
    const bool same = drag->owner.window == target.window;
    if (same && target.Active() == page &&
        (slot == target.book->active || slot == target.book->active + 1)) return;
    target.DismissPanel();
    if (!same && source.Active() == page) source.DismissPanel();
    if (drag->Move({target.window, target.book}, slot) && !same && source.book->pages.empty())
      source.window.Hide();
  }

  void Start(const DragEvent& event) const {
    if (!Ready() || source.session->drag) return;
    auto& tabs = source.book->pages;
    const auto index = static_cast<std::size_t>(std::ranges::find(tabs, page) - tabs.begin());
    auto drag = std::make_shared<LiveDrag>(LiveDrag{
        {source.window, source.book}, page, source.Active(), index, {}, source.Active()});
    source.session->drag = drag;
    source.lifted = page;
    drag->single = tabs.size() == 1;
    // Keep the original grab point in window coordinates even after reordering.
    drag->grab = {event.window_position.x - event.translation.x,
                  event.window_position.y - event.translation.y};
    drag->grab_in_tab = event.origin.x;
    drag->original_inset = std::max(0.0F, inset);
    drag->original_position = source.window.Position();
    drag->maximized = source.window.IsMaximized();
#if defined(_WIN32) || defined(__APPLE__)
    if (drag->single && drag->maximized) source.window.Restore();
    // Native drag transports stop sending target events over the desktop.
    // The detached window passes pointer input through to underlying strips.
    source.tasks.Launch([self = *this, drag]() -> Task<void> {
      bool first = true;
      while (self.Live() == drag) {
        co_await Delay(std::chrono::milliseconds(16));
        if (self.Live() != drag) break;
        // A single-tab window is itself the transport source. Wait until the
        // native drag owns pointer capture before exposing the windows below.
        if (first && drag->single) self.source.window.SetPointerPassThrough(true);
        first = false;
        Point local;
        const auto window = drag->owner.window;
        if (!plumora::DragPointer(window, local)) continue;
        const auto pos = window.Position();
        if (!pos) continue;
        const auto size = window.ClientSize();
        if ((drag->single && window == self.source.window) ||
            (drag->floating && window == drag->floating->window)) {
          const auto next = drag->Position(*pos, local);
          if (*pos != next) window.SetPosition(next);
        } else if (local.x < 0 || local.y < 0 || local.x >= size.width || local.y >= size.height) {
          self.Detach(local);
        }
      }
    });
#endif
  }

  void Detach(Point point) const {
    auto drag = Live();
    if (!drag || drag->failed || !source.app.SupportsMultipleWindows() ||
        drag->owner.book->pages.size() < 2) return;
    auto options = window_options;
    const auto size = source.window.ClientSize();
    options.initial_size = size;
    if (auto pos = drag->owner.window.Position())
      options.initial_position = drag->Position(*pos, point);
    if (drag->single) {
      if (drag->owner.window == source.window || !drag->Move({source.window, source.book}, 0)) return;
      page->held_x = 0.0F;
      if (options.initial_position) source.window.SetPosition(*options.initial_position);
      source.window.Show();
      return;
    }
    if (!drag->floating) {
      State<Book> book{Book{}};
      try {
        auto opened = source.app.OpenWindow([book] { return WindowContent(book); }, options);
        opened.SetPointerPassThrough(true);
        drag->floating = TabHost{opened, book};
      } catch (const std::runtime_error&) {
        drag->failed = true;
        source.toast.Show(msg::detach_failed);
        return;
      }
    }
    if (source.Active() == page) source.DismissPanel();
    if (!drag->Move(*drag->floating, 0)) return;
    page->held_x = 0.0F;
    page->floating_inset = drag->original_inset;
    if (options.initial_position) drag->owner.window.SetPosition(*options.initial_position);
    drag->owner.window.Show();
  }

  void Outside(const Workspace& host, Point point) const {
    auto drag = Live();
    if (!drag || drag->owner.window != host.window) return;
#if defined(_WIN32) || defined(__APPLE__)
    // Horizontal movement into the native caption buttons is not a split.
    // Native pointer tracking handles movement beyond actual window edges.
    if (point.y < 72) return;
#endif
    const auto motion = ++drag->motion;
    source.tasks.Post([self = *this, drag, motion, point] {
      if (self.Live() == drag && drag->motion == motion) self.Detach(point);
    });
  }

  void Finish(bool canceled) const {
    auto drag = Live();
    if (!drag) return;
    source.session->drag.reset();
    if (drag->single) source.window.SetPointerPassThrough(false);
    if (canceled && source.window.IsOpen()) {
      const auto slot = source.book->RestoreSlot(page, drag->original_index);
      drag->Move({source.window, source.book}, slot);
      source.book.Update([drag](Book& tabs) { tabs.SelectPage(drag->originally_active); });
      if (drag->single && drag->original_position) source.window.SetPosition(*drag->original_position);
      if (drag->single && drag->maximized) source.window.Maximize();
      source.window.Show();
    }
    page->held_x = std::nullopt;
    page->floating_inset = 0.0F;
    source.lifted = Book::Ptr{};
    source.tasks.Post([source = source, drag] {
      if (drag->floating) {
        if (drag->floating->book->pages.empty()) drag->floating->window.Close();
        else drag->floating->window.SetPointerPassThrough(false);
      }
      // Releasing settles the tab, never the window. Respect partial off-screen placement.
      if (drag->owner.window.IsOpen()) {
        drag->owner.window.Activate();
        if (auto tab = drag->owner.book->Current()) tab->Focus();
      }
      if (source.book->pages.empty() && source.window != drag->owner.window) source.Exit();
    });
  }
};

constexpr auto drag_scope = DragDropScope::Application;
using TabDrop = DropEvents<TabDrag>;

View DraggableLabel(View label, TabDrag drag) {
  if (drag.source.busy || drag.source.confirming) return label;
  auto scope = drag_scope;
#if defined(__linux__)
  // With no merge target, keep Wayland's implicit pointer grab. A system
  // drag can be canceled by the compositor when it crosses the last surface.
  if (plumora::IsWayland() && drag.source.session->window_count.Get() == 1)
    scope = DragDropScope::Window;
#endif
  DragGesture gesture;
  gesture.minimum_distance = 6.0F;
  return std::move(label).With(DragSource(drag, gesture).Scope(scope))
      .On<DragSourceEvents::Started>([drag](const DragEvent& event) { drag.Start(event); })
#if defined(__linux__)
      .On<DragSourceEvents::Changed>([drag](const DragEvent& event) {
        const auto p = event.window_position;
        const auto size = drag.source.window.ClientSize();
        if (p.x < 0 || p.y < 0 || p.x >= size.width || p.y >= size.height)
          drag.Outside(drag.source, p);
      })
#endif
      .On<DragSourceEvents::Canceled>([drag](const DragEvent&) { drag.Finish(true); })
      .On<DragSourceEvents::Ended>([drag, scope](const DragDropResult& end) {
        bool outside = end.released_outside_application;
#ifdef __linux__
        // GTK delivers NO_TARGET as a normal end without an outside flag.
        // Explicit cancellation takes the separate Canceled path above.
        const auto p = end.drag.window_position;
        const auto size = drag.source.window.ClientSize();
        if (!end.dropped && (scope == DragDropScope::Application ||
            p.x < 0 || p.y < 0 || p.x >= size.width || p.y >= size.height)) outside = true;
#endif
        if (outside) drag.Detach(end.drag.window_position);
        drag.Finish(false);
      });
}

[[huxerui::composable]]
View TabStrip(Workspace w) {
  const auto& theme = UseTheme();
  const auto& c = theme.colors;
  auto hovered = UseState<std::size_t>(0);
  std::vector<float> centers;
  auto scroll = UseScrollController();
  auto& measure = UseTextMeasurer();
  const auto center = CrossAlign(CrossAxisAlignment::Center);
  const auto& tabs = w.book.Get();
  const auto font = Font::System(14);
  std::vector<View> items;
  float offset = 0, left = 0, right = 0;
  std::optional<View> moving;
  float moving_x = 0, moving_width = 0;
  const auto slide = [reduced = theme.motion.reduced_motion](float x, bool immediate) {
    return Offset(immediate || reduced ? AnimateTo(Point{x, 0}, SnapSpec{})
                                      : AnimateTo(Point{x, 0}, TweenSpec{0.16, Easing::EaseOut}));
  };
  const auto lifted = w.lifted.Get();
  // The drag transport is bound to the original keyed label. Keep it at
  // zero width, outside the insertion geometry, until Ended or Canceled.
  const bool keep_source = lifted && std::ranges::find(tabs.pages, lifted) == tabs.pages.end();
  for (std::size_t i = 0; i < tabs.pages.size() + keep_source; ++i) {
    const bool hidden = i == tabs.pages.size();
    const auto tab = hidden ? lifted : tabs.pages[i];
    const bool selected = !hidden && i == tabs.active;
    const bool hot = hovered.Get() == tab->id;
    const auto name = w.tr.Name(*tab);
    const bool show_close = hot;
    const auto& label = name;
    const float label_width = measure.MeasureText(label, TextStyle{.font = font}).size.width;
    const auto width = std::clamp(label_width + 74, 128.0F, 222.0F);
    const float base = offset;
    const auto held = tab->held_x.Get();
    if (selected) {
      left = offset;
      right = left + width;
    }
    if (!hidden) {
      centers.push_back(offset + width / 2);
      offset += width;
    }
    // Keep the drag source and close hit area stable while the text fades.
    const auto surface = hot ? c.surface_container_high : selected ? c.background : Color::Transparent();
    const bool fade = show_close && label_width > width - 52;
    auto clear = surface;
    clear.alpha = 0;
    auto middle = surface;
    middle.alpha *= 0.45F;
    auto title = Stack {
      Text(label).Style({font, selected ? c.on_surface : c.on_surface_variant})
          .VerticalAlign(TextVerticalAlign::Center)
          .LineLimit(1).Overflow(fade ? TextOverflow::Clip : TextOverflow::MiddleEllipsis)
          .With(Frame{.width = width - 40, .height = 40.0F}, Padding(EdgeInsets{.left = 12})),
      fade ? View(Row{}.With(Frame{.width = 32.0F, .height = 40.0F},
          Background(LinearGradient{.stops = {{0, clear}, {0.52F, middle}, {1, surface}}}))) : View{},
    }.With(Align(HorizontalAlignment::End, VerticalAlignment::Center), Grow(),
           Frame{.height = 40.0F}, ClipChildren(), Indication{});
    // With no possible merge target, let the compositor move the actual
    // window, including native snap, restore and multi-display behavior.
    const bool native_move = tabs.pages.size() == 1 && w.session->window_count.Get() == 1 && !lifted;
    auto item = Row {
      native_move ? View(std::move(title).With(WindowDragRegion{})) :
          DraggableLabel(std::move(title).OnClick([w, i] { w.Select(i); }),
                         {w, tab, base - scroll.Offset()}),
      show_close ? Tool(ink::icons::close, w.tr(msg::close_named, name),
                        [w, tab] { w.Close(tab); })
                 : View(Text(tab->dirty ? "●" : "").Style({Font::System(12), c.secondary})
                      .Align(TextAlign::Center).VerticalAlign(TextVerticalAlign::Center)
                      .With(Frame{.width = 40.0F, .height = 40.0F}, Indication{}).OnClick([w, i] { w.Select(i); })),
    }.With(center, Frame{.width = hidden ? 0.0F : width, .height = 42.0F}, Opacity(hidden ? 0.0F : 1.0F),
           CornerRadius(tab_radius),
           Background(surface),
           Border::Bottom(c.secondary, selected ? 2.0F : 0.0F),
           PointerCursor(held ? PointerCursorKind::Grabbing : PointerCursorKind::Grab))
      .On<ViewEvents::Hover>([hovered, id = tab->id](const HoverEvent& event) {
        if (event.type == HoverEventType::Enter) hovered = id;
        if (event.type == HoverEventType::Leave && hovered.Get() == id) hovered = 0;
      }).Key(tab->id);
    if (held && !hidden) {
      moving = std::move(item);
      moving_x = *held;
      moving_width = width;
    } else {
      items.push_back(std::move(item).With(slide(base, hidden)));
    }
  }
  if (moving) {
    const float x = plumora::HeldTabLeft(moving_x, moving_width, offset);
    items.push_back(std::move(*moving).With(slide(x, true)));
  }
  Lifecycle([scroll, left, right] {
    const float width = scroll.ViewportExtent();
    if (width <= 0) return;
    if (left < scroll.Offset()) scroll.ScrollTo(left);
    else if (right > scroll.Offset() + width) scroll.ScrollTo(std::min(left, right - width));
  }, left, right, scroll.ViewportExtent(), scroll.ContentExtent());
  auto bar_color = c.surface_container;
  bar_color.alpha *= 0.58F;
  if (w.focus_mode && !w.settings) {
    auto tab = w.Active();
    auto title = Text((tab->dirty ? "● " : "") + w.tr.Name(*tab))
        .Style({font, c.on_surface_variant}).LineLimit(1).Overflow(TextOverflow::MiddleEllipsis)
        .With(Grow());
    auto leave = Tool(plumora_ui::images::focus_exit, msg::leave_focus, [w] { w.FocusMode(); });
    return WindowTitleBar{std::move(title), std::move(leave)}
        .With(Padding(EdgeInsets::Symmetric(18, 0)));
  }
  // Animate absolute positions within a keyed stack so siblings slide into the
  // vacated gap while the pointer drives the held tab without tweening.
  const auto shift = tabs.pages.size() == 1 ? tabs.pages.front()->floating_inset.Get() : 0.0F;
  // Reserve the button outside the scrolling, animated tab content.
  auto strip = Row {
    ScrollView(Stack(std::move(items)).With(
      Align(HorizontalAlignment::Start, VerticalAlignment::Center),
      Frame{.width = offset, .height = 44.0F})).ScrollAxis(Axis::Horizontal)
      .Controller(scroll).With(Grow(), Frame{.height = 44.0F}),
    Tool(ink::icons::add, msg::new_tab, [w] { w.New(); }).With(Frame{.width = 40.0F, .height = 40.0F}),
  }.With(center, Frame{.width = offset + 40.0F, .height = 44.0F}, slide(shift, shift > 0));
  auto slot = [scroll, centers = std::move(centers)](const DropEvent& event) {
    return plumora::TabSlot(centers, event.position.x, scroll.Offset());
  };
  auto mark = [w, slot, scroll](const TabDrag& drag, const DropEvent& event) {
    if (scroll.ContentExtent() > scroll.ViewportExtent()) {
      if (event.position.x < 24) scroll.ScrollBy(-12);
      else if (event.position.x > scroll.ViewportExtent() - 24) scroll.ScrollBy(12);
    }
    drag.Over(w, slot(event), event.position.x + scroll.Offset());
  };
  auto target = Row {
    w.settings ? View{} : View(std::move(strip)),
    // A DropTarget claims pointer hits on its entire row. A child drag region
    // wins the native hit test while letting tab drops reach the parent.
    Row{}.With(Grow(), Frame{.height = 44.0F}, WindowDragRegion{}),
  }
      .With(DropTarget::Accepts<TabDrag>([w](const TabDrag& drag) {
        return drag.Ready() && !w.settings && !w.confirming && !w.busy;
      }).Scope(drag_scope))
      .On<TabDrop::Entered>(mark).On<TabDrop::Moved>(mark)
      .On<TabDrop::Exited>([w](const TabDrag& drag, const DropEvent& event) {
        drag.Outside(w, event.window_position);
      })
      .On<TabDrop::Dropped>([slot, w, scroll](const TabDrag& drag, const DropEvent& event) {
        drag.Over(w, slot(event), event.position.x + scroll.Offset());
      });
  // Native controls reserve their own insets, including the left-hand macOS controls.
  return WindowTitleBar {
    plumora::Brand(theme),
    std::move(target).With(Grow()),
    Row{}.With(Frame{.width = 64.0F, .height = 44.0F}, WindowDragRegion{}),
  }.With(Spacing(10), Padding(EdgeInsets::Symmetric(12, 0)), Background(bar_color));
}

#endif

[[huxerui::composable]]
View FontSetting(Workspace w, Options options) {
  const auto family = options.values->font_family;
  const auto system = w.tr(msg::font_system);
  const auto mono = w.tr(msg::mono_font);
  const auto display = family.empty() ? system : family == ":mono" ? mono : family;
  const auto query = UseState(TextEditingValue{display});
  static const auto installed = plumora::FontFamilies();
  std::vector<std::string> matches;
  const auto fold = [](unsigned char c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; };
  const auto include = [&](const std::string& name) {
    if (query->text == display || query->text.empty() ||
        std::search(name.begin(), name.end(), query->text.begin(), query->text.end(),
                    [&](char a, char b) { return fold(a) == fold(b); }) != name.end())
      matches.push_back(name);
  };
  include(system);
  include(mono);
  for (const auto& name : installed) include(name);
  const auto choose = [options, query, system, mono](const std::string& name) {
    query = TextEditingValue{name};
    options.Set(&Preferences::font_family, name == system ? std::string{} : name == mono ? ":mono" : name);
  };
  return ComboBox(query, matches).Placeholder(msg::font_family)
      .OnChanged([query](const TextEditingValue& value) { query = value; })
      .OnSelected([choose](std::size_t, const TextEditingValue& value) { choose(value.text); })
      .OnSubmitted([choose, first = matches.empty() ? display : matches.front()] { choose(first); })
      .OnExpandedChanged([query, options, system, mono](bool expanded) {
        if (!expanded) {
          const auto& current = options.values->font_family;
          query = TextEditingValue{current.empty() ? system : current == ":mono" ? mono : current};
        }
      }).With(Frame{.width = std::clamp(w.window.ClientSize().width - 144.0F, 130.0F, 260.0F)});
}

bool RecordShortcut(const Workspace& w, const Options& options, const KeyEvent& event) {
  const auto action = w.recording.Get();
  if (action == Cmd::Count) return false;
  if (event.type != KeyEventType::Down || event.repeat ||
      (event.key >= Key::ShiftLeft && event.key <= Key::MetaRight)) return true;
  if (event.key == Key::Escape) {
    w.recording = Cmd::Count;
    return true;
  }
  const plumora::Chord chord{event.key, event.modifiers};
  auto map = options.values->shortcuts;
  const auto conflict = map.Find(chord, action);
  if (conflict != Cmd::Count) {
    w.toast.Show(w.tr(msg::key_conflict, chord.Label(), CommandLabel(w.tr, conflict)));
  } else if (!map.Assign(action, chord)) {
    w.toast.Show(msg::key_invalid);
  } else {
    options.Set(&Preferences::shortcuts, map);
    w.recording = Cmd::Count;
  }
  return true;
}

[[huxerui::composable]]
View ShortcutsPage(Workspace w, Options options) {
  const auto& c = UseTheme().colors;
  const auto width = UseWindow().ClientSize().width;
  const auto inset = std::max(12.0F, (width - 600.0F) / 2);
  const auto center = CrossAlign(CrossAxisAlignment::Center);
  const auto capture = UseViewHandle();
  const auto current = w.recording.Get();
  Lifecycle([capture, current] {
    if (current != Cmd::Count) capture.RequestFocus();
  }, current);
  const auto back = [w] { w.SetSettings(true); };
  const auto reset = [w, options] {
    w.recording = Cmd::Count;
    options.Set(&Preferences::shortcuts, plumora::ShortcutMap{});
    w.toast.Show(msg::keys_reset);
  };
  std::vector<View> rows;
  const auto& map = options.values->shortcuts;
  for (std::size_t i = 0; i < map.count; ++i) {
    const auto cmd = static_cast<Cmd>(i);
#ifdef PLUMORA_MOBILE
    if (cmd == Cmd::Fullscreen || cmd >= Cmd::Next) continue;
#endif
    const auto label = CommandLabel(w.tr, cmd);
    const bool editing = current == cmd;
    const auto key = editing ? w.tr(msg::key_prompt) : map[cmd].Label();
    rows.push_back(Row {
      Text(label).Style({Font::System(15), c.on_surface}).With(Grow()),
      Text(key).Style({Font::System(14), editing ? c.secondary : c.on_surface})
          .Align(TextAlign::Center).With(Background(c.surface_container), CornerRadius(tool_radius),
              Padding(EdgeInsets::Symmetric(12, 8)), Frame{.min_width = 100.0F}),
    }.With(center, Spacing(8), Frame{.min_height = 48.0F}, CornerRadius(tool_radius), Focusable{},
           Padding(EdgeInsets::Symmetric(8, 3)), PointerCursor(PointerCursorKind::Hand),
           Semantics{.role = SemanticRole::Button, .label = label, .value = key},
           Indication{.hover = IndicationLayer{.fill = c.surface_container_low,
                                               .placement = IndicationPlacement::BehindContent}})
      .OnClick([w, cmd, editing] { w.recording = editing ? Cmd::Count : cmd; }));
  }
  const auto stretch = CrossAlign(CrossAxisAlignment::Stretch);
  return Column {
    Row {
      Tool(ink::icons::back, msg::back_to_editor, back),
      Text(msg::shortcuts).Style({Font::System(width < 460 ? 17 : 22), c.primary}).With(Grow()),
      Button(msg::reset_keys).OnClick(reset).With(ink::Outlined{}),
    }.With(center, Spacing(6)),
    Text(msg::keys_hint).Style({Font::System(14), c.on_surface_variant}),
    Divider(),
    ScrollView(Column(std::move(rows)).With(stretch, Spacing(3))).With(Grow()),
  }.With(stretch, Spacing(10), Padding(EdgeInsets::Symmetric(inset, 14)), capture, Focusable{})
      .On<ViewEvents::BackRequested>([w, back] {
        if (w.recording.Get() != Cmd::Count) w.recording = Cmd::Count;
        else back();
      });
}

#ifdef PLUMORA_WINDOWS_UPDATER
using plumora::UpdateStatus;
using UpdatePhase = UpdateStatus::Phase;

void CheckUpdates(Workspace w, std::shared_ptr<desktopupdater::DesktopUpdater> updater, bool automatic) {
  auto state = w.session->update;
  if (state->Running() || !updater->Capabilities().can_install ||
      (automatic && !w.session->preferences->check_updates_on_startup)) return;
  w.session->update_owner = w.window;
  state = UpdateStatus{UpdatePhase::Checking};
  w.tasks.Launch([w, updater, state, automatic]() -> Task<void> {
    auto result = co_await updater->CheckForUpdateAsync();
    if (w.session->update_owner != w.window) co_return;
    w.session->update_owner.reset();
    if (automatic && !w.session->preferences->check_updates_on_startup) {
      state = UpdateStatus{};
      co_return;
    }
    state = result.Succeeded() ? UpdateStatus::Checked(result.Value(), automatic) : UpdateStatus{};
    if (!automatic && state->phase == UpdatePhase::Idle) w.toast.Show(msg::update_failed);
  });
}

bool ReadyForSetup(const Workspace& w) {
  return w.window.IsOpen() && (w.settings || w.session->update->notify) && !w.busy && !w.confirming &&
         !w.session->drag && !w.session->restoring && w.session->files.empty() &&
         w.session->hosts.size() == 1 &&
         std::ranges::none_of(w.book->pages, [](const auto& page) { return page->dirty.Get(); });
}

[[huxerui::composable]]
View WindowsUpdate(Workspace w, bool banner = false) {
  const auto updater = UseService<desktopupdater::DesktopUpdater>();
  if (!updater->Capabilities().can_install) return {};
  const auto state = w.session->update;
  const bool available = state->release.has_value();
  const auto action = [w, updater, state] {
    if (state->Running()) return;
    if (!state->release) {
      CheckUpdates(w, updater, false);
      return;
    }
    if (!ReadyForSetup(w)) {
      w.toast.Show(msg::update_blocked);
      return;
    }
    w.session->update_owner = w.window;
    state.Update([](auto& update) { update.phase = UpdatePhase::Downloading; });
    w.tasks.Launch([w, updater, state]() -> Task<void> {
      auto staged = co_await updater->DownloadAndVerifyAsync(*state->release);
      if (staged.Succeeded()) {
        desktopupdater::InstallOptions options;
        options.relaunch_after_install = false;
        options.quit_application = false;
        options.before_quit = [w]() -> Task<bool> {
          co_return ReadyForSetup(w) && w.session->Flush();
        };
        auto result = co_await updater->InstallAndRestartAsync(staged.Value(), std::move(options));
        if (result.Succeeded()) {
          // Use the normal close handler, including any edits during handoff.
          w.session->update_owner.reset();
          const bool close = ReadyForSetup(w);
          state = UpdateStatus{};
          if (close) w.window.Close();
          co_return;
        }
      }
      w.toast.Show(ReadyForSetup(w) ? msg::update_failed : msg::update_blocked);
      w.session->update_owner.reset();
      state = UpdateStatus{};
    });
  };
  std::string status;
  if (state->Running()) status = w.tr(available ? msg::update_downloading : msg::update_checking);
  else if (available) status = w.tr(msg::update_available, state->release->version.ToString());
  else if (state->phase == UpdatePhase::Current) status = w.tr(msg::update_current);
  const auto& c = UseTheme().colors;
  auto button = Button(available ? msg::update_install : msg::update_check).OnClick(action)
      .With(ink::Outlined{}, Enabled(!state->Running()));
  if (banner) {
    return Row {
      Text(status).Style({Font::System(14), c.on_surface}).With(Grow()),
      std::move(button),
      Button(msg::update_later).OnClick([state] {
        state.Update([](auto& update) { update.notify = false; });
      }).With(ink::Outlined{}, Enabled(!state->Running())),
    }.With(Spacing(12), CrossAlign(CrossAxisAlignment::Center), Padding(EdgeInsets::Symmetric(16, 6)),
           Background(c.surface_container_high));
  }
  return Row {
    std::move(button),
    Text(status).Style({Font::System(14), c.on_surface_variant}).With(Grow()),
  }.With(Spacing(12), CrossAlign(CrossAxisAlignment::Center));
}
#endif

[[huxerui::composable]]
View SettingsPage(Workspace w, Options options, std::function<void()> help) {
#ifdef PLUMORA_MOBILE
  const auto restore_label = msg::restore_doc;
  const auto recovery_label = msg::mobile_recovery;
#else
  const auto restore_label = msg::start_restore;
  const auto recovery_label = msg::recovery_help;
#endif
  const auto& c = UseTheme().colors;
  const auto inset = std::max(16.0F, (UseWindow().ClientSize().width - 600.0F) / 2);
  const auto selected = options.values.Get();
  const auto mode = selected.theme == Appearance::System ? msg::system_mode :
                    selected.theme == Appearance::Light ? msg::light_mode : msg::dark_mode;
  const auto center = CrossAlign(CrossAxisAlignment::Center);
  const auto section = [&c](StringResource label) {
    return Text(label).Style({Font::System(15), c.secondary}).With(Padding(EdgeInsets::Symmetric(0, 6)));
  };
  const auto row = [&c, center](StringVariant label, View control) {
    return Row {
      Text(label).Style({Font::System(16), c.on_surface}).With(Grow()),
      std::move(control),
    }.With(center, Frame{.min_height = 52.0F});
  };
  using Item = SegmentedButtonItem;
  std::vector<Item> modes{
      Item::IconOnly(plumora_ui::images::system_theme, msg::system_mode),
      Item::IconOnly(ink::icons::sun, msg::light_mode),
      Item::IconOnly(ink::icons::moon, msg::dark_mode)};
  std::vector<StringVariant> languages{msg::system_mode, "简体中文", "English"};
  const auto back = [w] { w.SetSettings(false); };
  const auto github = [w] {
    w.tasks.Launch([w]() -> Task<void> {
      if (!co_await w.app.OpenUriAsync(Uri("https://github.com/FarnaHerry/Plumora")))
        w.toast.Show(msg::open_link_error);
    });
  };
  return ScrollView(Column {
    Row {
      Tool(ink::icons::back, msg::back_to_editor, back),
      Text(msg::settings).Style({Font::System(24), c.primary}).With(Grow()),
      Button(msg::shortcuts).OnClick(help).With(ink::Outlined{}, Tooltip(selected.shortcuts[Cmd::Shortcuts].Label())),
    }.With(center, Spacing(8)),
    Divider(), section(msg::general),
    row(msg::language, Select(std::move(languages), static_cast<std::size_t>(selected.language),
          [](const StringVariant& label) { return Text(label).LineLimit(1); })
        .OnChanged([options](std::size_t index) {
          options.Set(&Preferences::language, static_cast<Language>(index));
        }).With(Frame{.width = 150.0F}, Tooltip(msg::language))),
    row(w.tr(msg::theme_label, w.tr(mode)),
        SegmentedButton(std::move(modes), static_cast<std::size_t>(selected.theme))
        .OnChanged([options](std::size_t index) {
          options.Set(&Preferences::theme, static_cast<Appearance>(index));
        }).With(Tooltip(w.tr(msg::theme_label, w.tr(mode))))),
    row(msg::startup, Select(std::vector<StringVariant>{msg::start_home, msg::start_blank, restore_label},
            static_cast<std::size_t>(selected.startup), [](const StringVariant& label) { return Text(label).LineLimit(1); })
        .OnChanged([options](std::size_t index) {
          options.Set(&Preferences::startup, static_cast<plumora::Startup>(index));
        }).With(Frame{.width = 206.0F}, Tooltip(msg::startup))),
    ink::BrushSwitch(msg::auto_save, selected.auto_save).OnChanged([options](bool value) {
      options.Set(&Preferences::auto_save, value);
    }),
    Text(recovery_label).Style({Font::System(13), c.on_surface_variant})
        .With(Padding(EdgeInsets::Symmetric(0, 6))),
    Divider(), section(msg::editing),
    ink::BrushSwitch(msg::wysiwyg, selected.wysiwyg).OnChanged([options](bool value) {
      options.Set(&Preferences::wysiwyg, value);
    }),
    row(msg::font_family, FontSetting(w, options)),
    Text(msg::font_sample).LineLimit(1).Overflow(TextOverflow::MiddleEllipsis)
        .Style({Font::FromFamily(EditorFont(selected.font_family), static_cast<float>(selected.font_size)), c.on_surface})
        .With(Padding(12), Background(c.surface_container_low), CornerRadius(8)),
    row(msg::font_size, SpinBox(selected.font_size).Range(Preferences::min_size, Preferences::max_size)
        .Step(1).Decimals(0).Suffix(" px")
        .OnChanged([options](double size) { options.Set(&Preferences::font_size, static_cast<int>(size)); })
        .With(Frame{.width = 150.0F})),
    ink::BrushSwitch(msg::status_bar, selected.status_bar).OnChanged([options](bool value) {
      options.Set(&Preferences::status_bar, value);
    }),
    ink::BrushSwitch(msg::wrap, selected.wrap).OnChanged([options](bool value) {
      options.Set(&Preferences::wrap, value);
    }),
    Divider(), section(msg::about),
    Row {
      plumora::Brand(UseTheme()),
      Column {
        Text("Plumora  ·  " + w.tr(msg::version, PLUMORA_VERSION)).Style({Font::System(16), c.primary}),
        Text("© 2026 FarnaHerry  ·  MIT").Style({Font::System(13), c.on_surface_variant}),
      }.With(Grow(), Spacing(4)),
      Button("GitHub").OnClick(github).With(ink::Outlined{}, Tooltip(msg::project_link)),
    }.With(center, Spacing(12)),
#ifdef PLUMORA_WINDOWS_UPDATER
    ink::BrushSwitch(msg::update_on_startup, selected.check_updates_on_startup).OnChanged([options, w](bool value) {
      options.Set(&Preferences::check_updates_on_startup, value);
      if (!value) w.session->update.Update([](auto& update) { update.notify = false; });
    }),
    WindowsUpdate(w),
#endif
  }.With(CrossAlign(CrossAxisAlignment::Stretch), Spacing(10), Padding(EdgeInsets::Symmetric(inset, 20))))
      .On<ViewEvents::BackRequested>(back);
}

View Rule(Color color, float height) {
  color.alpha *= 0.32F;
  return Row{}.With(Frame{.width = 1.0F, .height = height}, Background(color));
}


// HuxerUI 0.9.7 aligns trailing checks across the menu. Only actual toggles
// should expose a checked state to native menus and accessibility tools.
MenuItem CheckColumnItem(StringVariant label, std::function<void()> action,
                         std::optional<bool> checked = std::nullopt) {
  auto item = MenuItem(std::move(label), std::move(action));
  if (checked.has_value()) return std::move(item).Checked(*checked);
  return item;
}

void ApplyMarkdown(const Workspace& w, md::Style style) {
  if (w.settings || w.confirming) return;
  const auto tab = w.Active();
  if (!tab) return;
  const auto cursor = tab->editor.GetCursorPosition();
  if (!cursor) return;
  const auto range = tab->editor.GetSelection().value_or(ce::TextRange{*cursor, *cursor});
  auto plan = md::Plan(tab->document, range, style);
  w.DismissPanel();
  if (!plan.edits.empty() && tab->editor.ApplyTextEdits(std::move(plan.edits))) {
    if (plan.selection.isCollapsed()) tab->editor.SetCursorPosition(plan.selection.start);
    else tab->editor.SetSelection(plan.selection);
  }
  tab->Focus();
}

struct MarkdownAction {
  md::Style style;
  ImageVariant icon;
  StringResource label;
};

const MarkdownAction markdown_actions[] = {
  {md::Style::Bold, plumora_ui::images::md_bold, msg::md_bold},
  {md::Style::Italic, plumora_ui::images::md_italic, msg::md_italic},
  {md::Style::Strike, plumora_ui::images::md_strike, msg::md_strike},
  {md::Style::Bullets, plumora_ui::images::md_bullets, msg::md_bullets},
  {md::Style::Numbers, plumora_ui::images::md_numbers, msg::md_numbers},
  {md::Style::Quote, plumora_ui::images::md_quote, msg::md_quote},
};

[[huxerui::composable]]
View MarkdownTools(Workspace w, bool compact) {
  const auto menu = UseMenu();
  const auto anchor = UseViewHandle();
  const auto tab = w.Active();
  // A change to the marker need not move the caret.
  (void)tab->revision.Get();
  const auto style = md::ReadPrefix(tab->document, tab->caret.Get().line).style;
  const auto show = [w, menu, anchor, style, compact] {
    std::vector<MenuEntry> entries;
    const auto add = [&](StringVariant label, md::Style value, std::optional<bool> checked) {
      entries.emplace_back(CheckColumnItem(std::move(label), [w, value] { ApplyMarkdown(w, value); }, checked));
    };
    add(msg::md_body, md::Style::Body, style == md::Style::Body);
    for (int i = 1; i <= 6; ++i) {
      const auto level = static_cast<md::Style>(i);
      add(w.tr(msg::md_heading, i), level, style == level);
    }
    if (compact) {
      entries.emplace_back(MenuSection{});
      for (const auto& action : markdown_actions) {
        add(action.label, action.style, md::IsListOrQuote(action.style)
            ? std::optional{action.style == style} : std::nullopt);
      }
    }
    menu.Show(anchor, std::move(entries));
  };
  std::vector<View> items;
#ifdef PLUMORA_MOBILE
  items.push_back(Tool(plumora_ui::images::md_format, msg::md_format, show)
      .With(anchor, PreventFocusChange{}));
#else
  const auto& c = UseTheme().colors;
  const bool heading = style >= md::Style::H1 && style <= md::Style::H6;
  auto label = heading ? "H" + std::to_string(static_cast<int>(style)) : w.tr(msg::md_body);
  View current = Text(label).Style({Font::System(14), c.on_surface}).Align(TextAlign::Center)
      .With(Frame{.width = 40.0F});
  for (const auto& action : markdown_actions) {
    if (style != action.style) continue;
    label = w.tr(action.label);
    current = Image(action.icon).Fit(ImageFit::Contain).Tint(c.on_surface)
        .With(Frame{.width = 40.0F, .height = 20.0F});
    break;
  }
  items.push_back(Row {
    std::move(current),
    Image(ink::icons::down).Fit(ImageFit::Contain).Tint(c.on_surface)
        .With(Frame{.width = 16.0F, .height = 16.0F}),
  }.With(anchor, CrossAlign(CrossAxisAlignment::Center), Frame{.height = 36.0F},
         Padding(EdgeInsets::Symmetric(5, 0)), CornerRadius(tool_radius), Tooltip(msg::md_format),
         PointerCursor(PointerCursorKind::Hand), Focusable{}, PreventFocusChange{},
         Semantics{.role = SemanticRole::Button, .label = msg::md_format, .value = label},
         Indication{.hover = IndicationLayer{.fill = c.surface_container_high,
                                             .placement = IndicationPlacement::BehindContent}})
      .OnClick(show));
#endif
  if (!compact) {
    for (const auto& action : markdown_actions) {
      items.push_back(Tool(action.icon, action.label, [w, value = action.style] { ApplyMarkdown(w, value); })
          .With(PreventFocusChange{}));
    }
  }
  return Row(std::move(items)).With(CrossAlign(CrossAxisAlignment::Center), Enabled(!w.settings && !w.confirming));
}

[[huxerui::composable]]
View Toolbar(Workspace w, Options options) {
  const auto& c = UseTheme().colors;
  const auto window = UseWindow();
  const auto tab = w.Active();
  const auto& map = options.values->shortcuts;
  const auto run = [w](Cmd action) { return [w, action] { w.Run(action); }; };
  const auto open = run(Cmd::Open);
  const auto save = run(Cmd::Save);
  const auto settings = run(Cmd::Settings);
  const auto undo = run(Cmd::Undo);
  const auto redo = run(Cmd::Redo);
  const bool selected = tab && tab->selection.Get() != 0;
  const auto item = [&](Cmd cmd, bool enabled = true, bool check_column = false,
                        std::optional<bool> checked = std::nullopt) {
    auto label = CommandLabel(w.tr, cmd);
    auto entry = check_column ? CheckColumnItem(label, run(cmd), checked) : MenuItem(label, run(cmd));
    const bool editing = cmd >= Cmd::Undo && cmd <= Cmd::All;
    entry = std::move(entry).Enabled(enabled && !(editing && w.settings));
    if (w.recording.Get() != Cmd::Count || (editing && (w.panel.Get() != Panel::None || w.settings)))
      return entry;
    const auto chord = map[cmd];
    return std::move(entry).Shortcut(chord.key, chord.modifiers);
  };
  std::vector<MenuEntry> recent;
  const auto& entries = w.history->list->entries;
  for (const auto& entry : entries) {
    auto name = entry.Name();
    if (std::ranges::count_if(entries, [&](const auto& e) { return e.Name() == name; }) > 1)
      name = entry.location;
    recent.emplace_back(MenuItem(name, [w, entry] { w.Recent(entry); }));
  }
  if (!recent.empty()) recent.emplace_back(MenuSection{});
  recent.emplace_back(MenuItem(msg::clear_recent, [w] { w.ClearRecent(); }).Enabled(!entries.empty()));
  auto file = MenuItem(msg::file, {
    item(Cmd::New), item(Cmd::Open, !w.busy),
    MenuItem(msg::recent_files, std::move(recent)).Enabled(!w.busy && !entries.empty()),
    MenuSection{},
    item(Cmd::Save, tab && !w.busy), item(Cmd::SaveAs, tab && !w.busy),
    MenuSection{},
    item(Cmd::Close, tab || w.settings),
#if !defined(PLUMORA_MOBILE) && !defined(__APPLE__)
    MenuItem(msg::quit, [window] { window.Close(); }),
#endif
  });
  auto editing = MenuItem(msg::edit_menu, {
    item(Cmd::Undo, tab && tab->can_undo), item(Cmd::Redo, tab && tab->can_redo),
    MenuSection{},
    item(Cmd::Cut, selected), item(Cmd::Copy, selected), item(Cmd::Paste), item(Cmd::All),
    MenuSection{},
    item(Cmd::Find), item(Cmd::Replace), item(Cmd::Jump),
  }).Enabled(tab != nullptr);
  auto view = MenuItem(msg::view_menu, {
    item(Cmd::ZoomIn, tab != nullptr, true), item(Cmd::ZoomOut, tab != nullptr, true),
    item(Cmd::ZoomReset, tab != nullptr, true),
    MenuSection{},
    CheckColumnItem(msg::wrap, [options] { options.Set(&Preferences::wrap, !options.values->wrap); },
                    options.values->wrap),
    CheckColumnItem(msg::wysiwyg, [options, w] {
      options.Set(&Preferences::wysiwyg, !options.values->wysiwyg);
      if (auto tab = w.Active(); tab && !w.settings && w.panel.Get() == Panel::None) tab->Focus();
    }, options.values->wysiwyg),
    item(Cmd::Focus, tab != nullptr, true, w.focus_mode.Get()),
    CheckColumnItem(msg::status_bar, [options] { options.Set(&Preferences::status_bar, !options.values->status_bar); },
                    options.values->status_bar),
#ifndef PLUMORA_MOBILE
    item(Cmd::Fullscreen, true, true, window.IsFullscreen()),
#endif
    MenuSection{},
    item(Cmd::Shortcuts, true, true), item(Cmd::Settings, true, true),
    CheckColumnItem(msg::about, [w] { w.About(); }),
  });

  auto buttons = UseEnvironment<IconButtonStyle>();
  buttons.normal.corner_radii = CornerRadii{buttons.state_layer_size * 0.5F};
  buttons.disabled.background = Color::Transparent();
#ifdef PLUMORA_MOBILE
  buttons.minimum_interactive_size = 44;
#endif
  auto menu_style = UseEnvironment<MenuStyle>();
  menu_style.separator_mode = MenuSeparatorMode::BetweenSections;
  std::vector<View> items;
  const auto width = window.ClientSize().width;
#ifdef PLUMORA_MOBILE
  const auto menu = UseMenu();
  const auto anchor = UseViewHandle();
  if (tab) {
    const bool focus = w.focus_mode.Get();
    items.push_back(Tool(focus ? plumora_ui::images::focus_exit : ink::icons::back,
        focus ? msg::leave_focus : msg::start_home, run(focus ? Cmd::Focus : Cmd::Close))
        .With(Enabled(!w.busy)));
    const auto name = (tab->dirty ? "● " : "") + w.tr.Name(*tab);
    items.push_back(Text(name).Style({Font::System(16), c.on_surface})
        .LineLimit(1).Overflow(TextOverflow::MiddleEllipsis).With(Grow()));
  } else {
    items.push_back(Spacer().With(Grow()));
    items.push_back(Tool(ink::icons::settings, msg::settings, settings));
  }
#else
  items.push_back(MenuBar({std::move(file), std::move(editing), std::move(view)}));
#ifndef __APPLE__
  if (tab) items.push_back(Row{Rule(c.outline, 18)}.With(Padding(EdgeInsets::Symmetric(6, 0))));
#endif
#endif
  const auto action = [&](ImageVariant icon, StringResource label, std::function<void()> click, bool enabled) {
    items.push_back(Tool(icon, label, std::move(click)).With(Enabled(enabled)));
  };
#ifdef PLUMORA_MOBILE
  if (tab && !w.focus_mode) {
    if (width >= 460) {
      action(ink::icons::undo, msg::undo, undo, tab->can_undo);
      action(ink::icons::redo, msg::redo, redo, tab->can_redo);
    }
    if (width >= 560) action(ink::icons::folder, msg::open_file, open, !w.busy);
    action(ink::icons::save, msg::save, save, !w.busy);
    if (width >= 300) action(ink::icons::search, w.Searching() ? msg::hide : msg::find_replace, [w] {
      if (w.Searching()) w.DismissPanel();
      else w.Show(Panel::Replace);
    }, true);
    if (width >= 260) items.push_back(MarkdownTools(w, width < 820));
    items.push_back(Tool(ink::icons::more, msg::more_tools, [menu, anchor, file, editing, view] {
      menu.Show(anchor, {file, editing, view});
    }).With(anchor));
  }
  menu_style.maximum_height = std::max(120.0F, window.ClientSize().height - 64.0F);
  return Theme(ThemeDefinition{}.Set(std::move(menu_style)).Set(std::move(buttons)),
      Row(std::move(items)).With(CrossAlign(CrossAxisAlignment::Center), Frame{.height = 48.0F},
          Padding(EdgeInsets::Symmetric(6, 0)), Background(c.background)));
#else
  if (tab) {
    if (width >= 360) {
      action(ink::icons::undo, msg::undo, undo, tab->can_undo);
      action(ink::icons::redo, msg::redo, redo, tab->can_redo);
    }
    items.push_back(Row{Rule(c.outline, 18)}.With(Padding(EdgeInsets::Symmetric(6, 0))));
    if (width >= 280) {
      action(ink::icons::folder, msg::open_file, open, !w.busy);
      action(ink::icons::save, msg::save, save, !w.busy);
    }
    action(ink::icons::search, w.Searching() ? msg::hide : msg::find_replace, [w] {
      if (w.Searching()) w.DismissPanel();
      else w.Show(Panel::Replace);
    }, true);
    items.push_back(Row{Rule(c.outline, 18)}.With(Padding(EdgeInsets::Symmetric(6, 0))));
    const bool compact = width < 840;
    auto formatting = menu_style;
    formatting.maximum_height = std::max(120.0F, window.ClientSize().height - 104.0F);
    items.push_back(Theme(ThemeDefinition{}.Set(std::move(formatting)), MarkdownTools(w, compact)));
  }
  items.push_back(Spacer().With(Grow()));
  action(ink::icons::settings, msg::settings, settings, true);
  auto tools = Theme(ThemeDefinition{}.Set(std::move(menu_style)).Set(std::move(buttons)),
      Row(std::move(items)).With(CrossAlign(CrossAxisAlignment::Center),
          Padding(EdgeInsets::Symmetric(window.ClientSize().width < 400 ? 4 : 12, 0))));
  return IndexedPages({std::move(tools), Row{}}, w.focus_mode ? 1 : 0);
#endif
}

[[huxerui::composable]]
View StatusBar(Workspace w, Options options) {
  const auto& c = UseTheme().colors;
  const auto width = UseWindow().ClientSize().width;
  const auto tab = w.Active();
  const auto& stats = tab->stats.Get();
  const auto breaks = tab->document.GetLineCount() - 1;
  const auto count = stats.characters + breaks;
  const auto selected = tab->selection.Get();
  std::vector<View> items;
  const auto label = [&](std::string text, Color color) {
    return Text(std::move(text)).Style({Font::System(13), color})
        .LineLimit(1).Overflow(TextOverflow::Ellipsis);
  };
  const auto info = [&](std::string text) {
    items.push_back(Rule(c.outline, 13));
    items.push_back(label(std::move(text), c.on_surface_variant));
  };
  items.push_back(label(w.tr(msg::position, tab->caret->line + 1, tab->caret->column + 1), c.on_surface_variant)
      .With(Tooltip(msg::go_to_line), PointerCursor(PointerCursorKind::Hand))
      .OnClick([w] { w.Show(Panel::Line); }));
  items.push_back(Rule(c.outline, 13));
  items.push_back(label(selected ? w.tr(msg::selection_count, selected, count)
      : count == 1 ? w.tr(msg::one_character) : w.tr(msg::characters, count), c.on_surface_variant).With(Grow()));
  if (w.busy || (tab->dirty && width >= 360))
    items.push_back(label(w.tr(w.busy ? msg::busy : msg::unsaved), c.secondary));
  if (width >= 740) {
    items.push_back(Rule(c.outline, 13));
    items.push_back(label(w.tr(options.values->wysiwyg ? msg::md_live : msg::md_source), c.on_surface_variant)
        .With(Tooltip(msg::md_toggle), PointerCursor(PointerCursorKind::Hand), PreventFocusChange{})
        .OnClick([options] { options.Set(&Preferences::wysiwyg, !options.values->wysiwyg); }));
  }
  if (width >= 420) info(std::to_string(std::lround(tab->scale.Get() * 100)) + "%");
  if (width >= 520) {
    using E = plumora::TextStats::Endings;
    switch (stats.LineEndings(breaks)) {
      case E::CRLF: info("CRLF"); break;
      case E::CR: info("CR"); break;
      case E::LF: info("LF"); break;
      case E::Mixed: info(w.tr(msg::mixed)); break;
      case E::None: break;
    }
  }
  if (width >= 310) info(tab->file->has_bom ? "UTF-8 BOM" : "UTF-8");
  return Row(std::move(items)).With(Frame{.height = 28.0F}, CrossAlign(CrossAxisAlignment::Center),
      Spacing(width < 600 ? 7 : 14), Padding(EdgeInsets::Symmetric(width < 600 ? 8 : 18, 0)),
      Border::Top(c.surface_container_high), Background(c.surface_container_low));
}

[[huxerui::composable]]
View StartPage(Workspace w) {
  const auto& c = UseTheme().colors;
  const auto size = UseWindow().ClientSize();
  const bool narrow = size.width < 540;
  const float inset = std::max(narrow ? 16.0F : 32.0F, (size.width - 648.0F) / 2);
  const auto center = CrossAlign(CrossAxisAlignment::Center);
  const auto stretch = CrossAlign(CrossAxisAlignment::Stretch);
  const auto icon = [&](ImageVariant asset, Color color, float side) {
    return Image(asset).Fit(ImageFit::Contain).Tint(color).With(Frame{.width = side, .height = side});
  };
  const auto button = [&](View content, StringVariant label, std::function<void()> click) {
    return std::move(content).With(CornerRadius(10), Enabled(!w.busy), Focusable{},
        PointerCursor(PointerCursorKind::Hand), Semantics{.role = SemanticRole::Button, .label = label},
        Indication{.hover = IndicationLayer{.fill = c.surface_container_high,
                                           .placement = IndicationPlacement::BehindContent},
                   .press = IndicationLayer{.fill = c.surface_container_highest,
                                           .placement = IndicationPlacement::BehindContent}})
        .OnClick(std::move(click));
  };
  const auto action = [&](ImageVariant asset, StringResource label, std::string shortcut, auto click) {
    return button(Row {
      icon(asset, c.secondary, 22),
      Text(label).Style({Font::System(16), c.on_surface}).With(Grow()),
      Text(shortcut).Style({Font::System(13), c.on_surface_variant}),
    }.With(center, Spacing(12), Frame{.height = narrow ? 54.0F : 66.0F},
           Padding(EdgeInsets::Symmetric(16, 0)), Background(c.surface_container)), label, click);
  };
#ifdef PLUMORA_MOBILE
  const std::string fresh, open;
#else
  const auto& keys = w.session->preferences->shortcuts;
  const auto fresh = keys[Cmd::New].Label(), open = keys[Cmd::Open].Label();
#endif
  auto create = action(ink::icons::add, msg::start_new, fresh, [w] { w.New(); });
  auto browse = action(ink::icons::folder, msg::start_open, open, [w] { w.Open(); });
  const auto& recent = w.history->list->entries;
  std::vector<View> files;
#ifdef PLUMORA_MOBILE
  std::vector<View> drafts;
  if (!w.session->drafts->empty()) {
    drafts.push_back(Text(msg::older_drafts).Style({Font::System(17), c.primary}));
    for (const auto& draft : w.session->drafts.Get()) {
      const auto name = draft.meta.name.empty() ? w.tr(msg::untitled, draft.meta.id) : draft.meta.name;
      drafts.push_back(button(Row {
        icon(ink::icons::document, c.secondary, 21),
        Text(name).LineLimit(1).Overflow(TextOverflow::MiddleEllipsis).With(Grow()),
      }.With(center, Spacing(12), Frame{.min_height = 48.0F}, Padding(EdgeInsets::Symmetric(12, 6))),
          name, [w, id = draft.meta.id] { w.RecoverDraft(id); }));
    }
  }
#endif
  if (recent.empty()) {
    files.push_back(Text(msg::start_empty).Style({Font::System(14), c.on_surface_variant})
        .With(Padding(EdgeInsets::Symmetric(0, 12))));
  }
  for (const auto& entry : recent) {
    const auto name = entry.Name();
    files.push_back(button(Row {
      icon(ink::icons::document, c.on_surface_variant, 21),
      Column {
        Text(name).Style({Font::System(15), c.on_surface}).LineLimit(1).Overflow(TextOverflow::MiddleEllipsis),
        name == entry.location ? View{} : Text(entry.location).Style({Font::System(13), c.on_surface_variant})
            .LineLimit(1).Overflow(TextOverflow::MiddleEllipsis),
      }.With(stretch, Spacing(3), Grow()),
    }.With(center, Spacing(12), Frame{.min_height = 56.0F}, Padding(EdgeInsets::Symmetric(12, 6))),
        entry.location, [w, entry] { w.Recent(entry); }).With(Tooltip(entry.location)));
  }
  return ScrollView(Column {
    Text("Plumora").Style({Font::System(30), c.primary}),
    narrow ? View(Column{std::move(create), std::move(browse)}.With(stretch, Spacing(8))) :
        Row{std::move(create).With(Grow()), std::move(browse).With(Grow())}.With(Spacing(12)),
#ifdef PLUMORA_MOBILE
    drafts.empty() ? View{} : View(Column(std::move(drafts)).With(stretch)),
#endif
    Row {
      Text(msg::start_recent).Style({Font::System(17), c.on_surface}).With(Grow()),
      recent.empty() ? View{} : button(Text(msg::clear_recent).Style({Font::System(14), c.secondary})
          .With(Padding(EdgeInsets::Symmetric(10, 9))), msg::clear_recent, [w] { w.ClearRecent(); }),
    }.With(center, Padding(EdgeInsets{.top = 8})),
    Column(std::move(files)).With(stretch, Spacing(2)),
  }.With(stretch, Spacing(14), Padding(EdgeInsets::Symmetric(inset, std::clamp(size.height * 0.08F, 16.0F, 64.0F)))));
}

[[huxerui::composable]]
View Notebook(State<Book> book) {
  const auto& theme = UseTheme();
  const auto& c = theme.colors;
  const auto app = UseApplication();
  const auto window = UseWindow();
  const auto inbox = UseService<Session>();
  const Strings tr{UseService<Resources>(), UseEnvironment<Locale>()};
  Workspace w{book, UseState(Book::Ptr{}), UseState(false), UseState(false), UseState(Panel::None),
              UseState(std::size_t{0}), UseState(false), UseState(false), window, app, inbox->history,
              UseState(false), UseState(false), UseState(false), UseState(Cmd::Count),
              UseTaskScope(), UseService<FilePicker>(), app.Directories().temporary_directory,
              UseDialog(), UseToast(), tr, inbox};
  const Options options{inbox->preferences, app.Directories().data_directory, w.toast};
  const auto active = w.Active();
  const auto title = w.settings ? tr(msg::settings) + " — Plumora" :
      active ? (active->dirty ? "● " : "") + tr.Name(*active) + " — Plumora" : "Plumora";
  Lifecycle([window, title] { window.SetTitle(title); }, title);
  Lifecycle([window, inbox, book] {
    plumora::SetWindowIcon(window);
    inbox->hosts.push_back({window, book});
    inbox->windows.push_back(window);
    inbox->window_count = inbox->windows.size();
    return [window, inbox] {
#ifdef PLUMORA_WINDOWS_UPDATER
      if (inbox->update_owner == window) {
        inbox->update_owner.reset();
        inbox->update = UpdateStatus{};
      }
#endif
      std::erase_if(inbox->hosts, [window](const auto& host) { return host.window == window; });
      if (inbox->closing == window) inbox->closing.reset();
      std::erase(inbox->windows, window);
      inbox->window_count = inbox->windows.size();
    };
  });
#ifdef PLUMORA_WINDOWS_UPDATER
  Lifecycle([w, updater = UseService<desktopupdater::DesktopUpdater>()] {
    if (!std::exchange(w.session->startup_check_done, true)) CheckUpdates(w, updater, true);
  });
#endif
  Lifecycle([w, inbox] {
    if (inbox->restoring) w.busy = true;
    w.tasks.Launch([w, inbox]() -> Task<void> {
      if (inbox->restoring) co_await w.Restore();
      while (w.window.IsOpen()) {
        co_await Delay(std::chrono::seconds(1));
        if (inbox->closing || !w.window.IsOpen()) continue;
        w.AutoSave();
        if (!inbox->hosts.empty() && inbox->hosts.front().window == w.window)
          co_await inbox->Checkpoint(w.toast);
      }
    });
  });
  window.OnLifecycleChanged([window, inbox, w](WindowLifecycleState state) {
    if (state != WindowLifecycleState::Active && !inbox->restoring && !inbox->drag &&
        !inbox->closing && !inbox->Flush()) w.toast.Show(msg::recovery_failed);
#ifdef PLUMORA_MOBILE
    // The OS can suspend an asynchronous write. Keep the local snapshot first.
    if (state == WindowLifecycleState::Background && !inbox->restoring && !inbox->closing)
      w.AutoSave(true);
#endif
    if (state == WindowLifecycleState::Active) {
      std::erase(inbox->windows, window);
      inbox->windows.push_back(window);
    }
  });
  Lifecycle([w, inbox, window] {
    if (inbox->restoring || inbox->files.empty() || w.busy || w.confirming ||
        (!inbox->windows.empty() && inbox->windows.back() != window)) return;
    window.Activate();
    inbox->pending = 0;
    w.Open(std::exchange(inbox->files, {}));
  }, inbox->pending.Get(), w.busy.Get(), w.confirming.Get(), tr.locale);

  const auto help = [w] { w.SetSettings(true, true); };
  window.OnCloseRequest([w] {
    if (w.allow_close) return false;
    if (w.confirming || w.busy || w.session->drag) return true;
    const auto& pages = w.book->pages;
    auto count = std::count_if(pages.begin(), pages.end(), [](const auto& page) { return page->dirty.Get(); });
    const bool resume = w.session->hosts.size() == 1 &&
                        w.session->preferences->startup == plumora::Startup::Restore;
    auto prepare = [w](bool discard) {
      if (discard) w.session->closing = w.window;
      if (w.session->Flush()) return true;
      w.session->closing.reset();
      w.toast.Show(msg::recovery_failed);
      return false;
    };
    if (!count || resume) return !prepare(!resume);
#ifdef PLUMORA_MOBILE
    w.BeforeReplace([w, prepare] { if (prepare(true)) w.Exit(); });
#else
    w.Confirm(count == 1 ? w.tr(msg::unsaved_one) : w.tr(msg::unsaved_many, count), [w, prepare] {
      if (prepare(true)) w.Exit();
    });
#endif
    return true;
  }, tr.locale);
  const auto& keys = options.values->shortcuts;
  // Desktop menus own their bindings, including native AppKit equivalents.
  // Aliases, tab navigation and mobile bindings use window shortcuts.
  for (std::size_t i = 0; i < keys.count; ++i) {
    const auto cmd = static_cast<Cmd>(i);
#ifndef PLUMORA_MOBILE
    if (cmd < Cmd::Next && cmd != Cmd::NewAlt && cmd != Cmd::ZoomPlus) continue;
#else
    if (cmd == Cmd::Fullscreen || cmd >= Cmd::Next) continue;
#endif
    const auto chord = keys[cmd];
    window.OnShortcut(chord.key, chord.modifiers, [w, cmd] {
      w.Run(cmd);
      return true;
    }, tr.locale);
  }
  const auto intercept = [w, options](const KeyEvent& event) {
    if (RecordShortcut(w, options, event)) return true;
    if (event.type != KeyEventType::Down || w.confirming || w.settings || w.panel.Get() != Panel::None)
      return false;
    const plumora::Chord chord{event.key, event.modifiers};
    const auto& current = options.values->shortcuts;
    const auto cmd = current.Find(chord);
#ifdef PLUMORA_MOBILE
    if (cmd == Cmd::Fullscreen || (cmd >= Cmd::Next && cmd != Cmd::Count)) return false;
#endif
    // Intercept overrides before the editor consumes a built-in editing chord.
    if (cmd != Cmd::Count) {
      if (!event.repeat) w.Run(cmd);
      return true;
    }
    static const plumora::ShortcutMap defaults;
    const auto old = defaults.Find(chord);
    return old >= Cmd::Undo && old <= Cmd::All;
  };
  const auto back = [w] {
    if (w.confirming) return false;
    if (w.recording.Get() != Cmd::Count) w.recording = Cmd::Count;
    else if (w.settings) w.SetSettings(w.shortcuts_page.Get());
    else if (w.panel.Get() != Panel::None) w.DismissPanel();
    else if (w.focus_mode) w.FocusMode();
#ifdef PLUMORA_MOBILE
    else if (auto tab = w.Active()) w.Close(tab);
#endif
    else return false;
    return true;
  };
  window.OnShortcut(Key::Escape, {}, back);
  const auto stretch = CrossAlign(CrossAxisAlignment::Stretch);
  const auto prefs = options.values.Get();
#ifdef PLUMORA_MOBILE
  auto page = active ? EditorPage(active, !w.settings, w.panel.Get() != Panel::None, prefs.wrap, prefs.wysiwyg,
      static_cast<float>(prefs.font_size), prefs.font_family).Key(active->id)
      .With(Padding(EdgeInsets::Symmetric(12, 0))) : StartPage(w);
#else
  const bool compact = window.ClientSize().width < 720;
  std::vector<View> pages;
  for (const auto& tab : book->pages) {
    pages.push_back(EditorPage(tab, tab == active && !w.settings, w.panel.Get() != Panel::None, prefs.wrap, prefs.wysiwyg,
                               static_cast<float>(prefs.font_size), prefs.font_family).Key(tab->id));
  }
  const auto inset = w.focus_mode ? std::max(12.0F, (window.ClientSize().width - 860) / 2)
                                  : compact ? 10.0F : 24.0F;
  auto page = active ? IndexedPages(std::move(pages), book->active).With(Padding(EdgeInsets::Symmetric(inset, 0)))
                     : StartPage(w);
#endif
  const bool overlay = w.panel.Get() != Panel::None;
  // Only the second layer changes. Keep the editor and its controller mounted.
  auto editor = Stack {
    std::move(page),
    overlay ? FloatingPanel(w) : View{},
  }.With(Grow(), Align(HorizontalAlignment::Stretch, VerticalAlignment::Stretch));
  auto body = Column {
    Toolbar(w, options), w.focus_mode ? View(Row{}) : View(Divider()),
#ifdef PLUMORA_WINDOWS_UPDATER
    inbox->update->notify && !w.focus_mode && !w.settings && !w.confirming && !w.busy
        ? WindowsUpdate(w, true) : View{},
#endif
    std::move(editor),
    active && prefs.status_bar && !w.focus_mode ? StatusBar(w, options) : View{},
  }.With(stretch);
#ifndef PLUMORA_MOBILE
  // Crossing from the tab strip to the toolbar generates an exit and an
  // enter together. Invalidate the deferred exit until the drag clears it.
  const auto leave_strip = [w](const TabDrag& drag, const DropEvent& e) {
    const auto live = drag.Live();
    if (!live || live->owner.window != w.window) return;
    ++live->motion;
    if (e.window_position.y >= 72) drag.Outside(w, e.window_position);
  };
  body = std::move(body).With(DropTarget::Accepts<TabDrag>([window](const TabDrag& drag) {
    const auto live = drag.Live();
    return live && live->owner.window == window;
  }).Scope(drag_scope))
    .On<TabDrop::Entered>(leave_strip)
    .On<TabDrop::Moved>(leave_strip)
    .On<TabDrop::Exited>([w](const TabDrag& drag, const DropEvent& e) { drag.Outside(w, e.window_position); })
    .On<TabDrop::Dropped>([w](const TabDrag& drag, const DropEvent& e) {
      const auto live = drag.Live();
      if (live && live->owner.window == w.window && e.window_position.y >= 72) drag.Detach(e.window_position);
    });
  if (overlay || w.focus_mode) body = std::move(body).On<ViewEvents::BackRequested>([back] { back(); });
#else
  if (active) body = std::move(body).On<ViewEvents::BackRequested>([back] { back(); });
#endif
  // IconButton derives its hover and press clip from the theme's normal surface.
  auto buttons = UseEnvironment<IconButtonStyle>();
  buttons.normal.corner_radii = CornerRadii{buttons.state_layer_size * 0.5F};
  auto settings = !w.settings ? View(Row{}) : w.shortcuts_page ? ShortcutsPage(w, options) : SettingsPage(w, options, help);
  return ProvideEnvironment(std::move(buttons), Column {
#ifndef PLUMORA_MOBILE
    TabStrip(w),
#endif
    IndexedPages({std::move(body), std::move(settings)}, w.settings ? 1 : 0).With(Grow()),
  }.With(stretch, Background(c.background)).On<ViewEvents::KeyIntercept>(intercept));
}

void InstallActivationHandler(ApplicationContext& context) {
#ifdef PLUMORA_WINDOWS_UPDATER
  desktopupdater::MakeInstallHook(plumora::WindowsUpdates())(context);
#endif
  const auto inbox = std::make_shared<Session>();
  context.Provide(inbox);
  const auto app = UseApplication();
  const auto data = app.Directories().data_directory;
  inbox->history = std::make_shared<History>(data);
  inbox->recovery = std::make_shared<RecoveryFile>(data);
  inbox->restoring = inbox->recovery->file.Exists();
  auto saved = data.Child("preferences.ini").ReadString();
#ifndef PLUMORA_MOBILE
  // Read the old desktop preferences only until a Plumora preference file exists.
  if (!saved.Succeeded() && !data.Child("preferences.ini").Exists()) {
    if (auto parent = data.Parent()) {
#if defined(_WIN32)
      if (auto root = parent->Parent()) saved = root->Child("Pluma").Child("data").Child("preferences.ini").ReadString();
#elif defined(__APPLE__)
      saved = parent->Child("dev.farna.pluma").Child("preferences.ini").ReadString();
#else
      saved = parent->Child("Pluma").Child("preferences.ini").ReadString();
#endif
    }
  }
  if (saved.Succeeded()) inbox->preferences = Preferences::Decode(saved.Value());
#else
  if (saved.Succeeded()) inbox->preferences = Preferences::Decode(saved.Value(), Preferences::Device::Mobile);
  else if (!data.Child("preferences.ini").Exists())
    inbox->preferences = Preferences::Decode({}, Preferences::Device::Mobile);
#endif
  if (const auto& startup = app.StartupActivation()) inbox->Receive(*startup);
  if (!inbox->restoring && inbox->files.empty() && inbox->preferences->startup == plumora::Startup::Blank)
    inbox->book.Update([](Book& tabs) { tabs.Add(); });
  context.OnActivation([inbox](ApplicationActivation activation) { inbox->Receive(activation); });
}

[[huxerui::composable]]
View WindowContent(State<Book> book) {
  const auto prefs = UseService<Session>()->preferences.Get();
  const bool dark = prefs.Dark(UseSystemThemeBrightness() == ThemeBrightness::Dark);
  const bool chinese = prefs.Chinese(UseEnvironment<Locale>().LanguageTag());
  const auto locale = Locale::FromLanguageTag(chinese ? "zh-Hans" : "en");
  return ProvideEnvironment(locale, ink::InkTheme(Notebook(book), dark ? ThemeBrightness::Dark : ThemeBrightness::Light));
}

View App() {
  const auto inbox = UseService<Session>();
#ifdef PLUMORA_WINDOWS_UPDATER
  Lifecycle([tasks = UseTaskScope(), updater = UseService<desktopupdater::DesktopUpdater>()] {
    if (updater->LastUpdateReport().status == desktopupdater::PostUpdateStatus::Succeeded) {
      tasks.Launch([updater]() -> Task<void> { co_await updater->ConfirmUpdateHealthAsync(); });
    }
  });
#endif
#ifndef PLUMORA_MOBILE
  Lifecycle([inbox] {
    // Closing the first desktop window should release its documents even if others stay open.
    return [inbox] { inbox->book = State<Book>{}; };
  });
#endif
  return WindowContent(inbox->book);
}

} // namespace

const Application application{
    App,
    {.window = window_options, .show_debug_overlay = false,
#ifndef PLUMORA_MOBILE
     .single_instance = true,
#endif
     .application_hooks = {InstallActivationHandler}}
};
