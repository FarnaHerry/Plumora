#include "session.h"

namespace plumora::ui {

Task<std::optional<std::string>> ReadDocument(DocumentState info) {
  auto read = info.target ? info.target->ReadBytesAsync() : info.local->ReadBytesAsync();
  auto data = co_await std::move(read);
  if (!data.Succeeded()) co_return std::nullopt;
  const auto& bytes = data.Value();
  if (bytes.empty()) co_return std::string{};
  co_return std::string(reinterpret_cast<const char*>(bytes.data()), bytes.size());
}

void Tab::Changed(const ce::TextChangedEvent& event) {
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

void Tab::SetEnding(LineEnding ending) {
  const auto last = document.GetLineCount() - 1;
  if (last && stats->LineEndings(last) != ResolveEnding(ending)) {
    const auto scroll = editor.GetScrollMetrics();
    if (!editor.ConvertLineEndings([ending](std::string& text) { NormalizeEndings(text, ending); })) return;
    if (scroll) editor.SetScroll(scroll->scroll_x, scroll->scroll_y);
  }
  preferred_ending = ending;
  Focus();
}

void Tab::Zoom(int delta) const {
  const int percent = static_cast<int>(std::lround(scale.Get() * 100));
  scale = delta ? std::clamp(percent + delta, 75, 500) / 100.0F : 1.0F;
}

void Tab::CaptureView() {
  saved_range = editor.GetSelection();
  saved_scroll = editor.GetScrollMetrics();
  if (auto position = editor.GetCursorPosition()) caret = *position;
}

void Tab::Focus() const {
  if (focus) focus->RequestFocus();
}

std::string Strings::Name(const Tab& tab) const {
  return tab.file->name.empty() ? (*this)(msg::untitled, tab.id) : tab.file->name;
}

void History::Save(plumora::RecentFiles next) {
  list = next;
  const auto staging = index.Parent()->Child("recent.tmp");
  if (!staging.WriteString(next.Encode()) || !staging.MoveTo(index, true)) {
    staging.Delete();
    if (next.entries.empty()) index.Delete();
  }
}

Task<void> History::Forget(plumora::RecentFile entry) {
  temporary.erase(entry.key);
#if defined(__APPLE__) || defined(PLUMORA_MOBILE)
  (void)co_await FileReference::ForgetAsync("recent-" + entry.key);
#endif
  co_return;
}

Task<void> History::Remember(Book::Ptr tab) {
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

std::string SessionImage::Encode() const {
  plumora::Recovery state;
  state.active = active;
  for (const auto& page : pages) {
    auto tab = page.meta;
    tab.text = page.text.GetText();
    if (tab.dirty && !tab.name.empty() && page.original.IsValid())
      tab.original = page.original.GetText();
    state.tabs.push_back(std::move(tab));
  }
  return state.Encode();
}

bool RecoveryFile::Write(const SessionImage& image, std::size_t generation) {
  std::lock_guard guard(mutex);
  if (generation <= committed) return true;
  committed = generation;
  if (image.pages.empty()) return file.Delete();
  auto staged = file.Parent()->Child("session.tmp");
  if (staged.WriteString(image.Encode()) && staged.MoveTo(file, true)) return true;
  staged.Delete();
  return false;
}

SessionImage Session::Capture() const {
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
          tab->dirty.Get(), info.name, path, tab->recent_key, {}, {}, info.encoding}, tab->revision.Get(),
          tab->document.CreateSnapshot(), tab->baseline});
    }
  }
#ifdef PLUMORA_MOBILE
  // Never discard unvisited drafts migrated from a multi-tab version.
  image.pages.insert(image.pages.end(), drafts->begin(), drafts->end());
#endif
  return image;
}

bool Session::Flush() {
  if (restoring || drag) return false;
  auto image = Capture();
  if (last == image) return true;
  if (!recovery->Write(image, ++generation)) return false;
  last = std::move(image);
  failed = false;
  return true;
}

Task<void> Session::Checkpoint(ToastHandle toast) {
  if (restoring || drag || closing) co_return;
  auto image = Capture();
  // A cursor-only change can wait for a lifecycle flush, especially on large files.
  if (last && last->active == image.active &&
      std::ranges::equal(last->pages, image.pages, [](const auto& a, const auto& b) {
        return a.meta.id == b.meta.id && a.meta.dirty == b.meta.dirty && a.meta.key == b.meta.key &&
               a.meta.name == b.meta.name && a.meta.path == b.meta.path && a.meta.zoom == b.meta.zoom &&
               a.revision == b.revision && a.meta.encoding == b.meta.encoding;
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

void Session::Receive(const ApplicationActivation& activation) {
  if (const auto* batch = std::get_if<FileActivation>(&activation)) {
    files.insert(files.end(), batch->files.begin(), batch->files.end());
    pending = files.size();
  }
}

} // namespace plumora::ui
