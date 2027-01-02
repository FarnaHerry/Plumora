#include "workspace.h"
#include <ink/ink.h>
#include <span>

namespace plumora::ui {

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

void Workspace::DismissPanel() const {
  if (Searching() && Active()) Active()->editor.ClearSearch();
  panel = Panel::None;
  panel_bottom = false;
}

void Workspace::SetSettings(bool visible, bool customize) const {
  if (confirming) return;
  recording = Cmd::Count;
  shortcuts_page = customize;
  settings = visible;
  if (visible) DismissPanel();
  else if (auto tab = Active()) tab->Focus();
}

void Workspace::Run(Cmd action) const {
  if (confirming || recording.Get() != Cmd::Count) return;
  const auto tab = Active();
  switch (action) {
    case Cmd::New:
    case Cmd::NewAlt: New(); break;
    case Cmd::Open: Open(); break;
    case Cmd::Save:
    case Cmd::SaveAs: Save({.save_as = action == Cmd::SaveAs}); break;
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

void Workspace::About() const {
  dialog.Show(msg::about, "Plumora  ·  " + tr(msg::version, PLUMORA_VERSION) +
      "\n© 2026 FarnaHerry  ·  MIT\nHuxerUI  ·  Ink  ·  Lib-CodeEditor", msg::got_it);
}

void Workspace::Show(Panel type) const {
  if (confirming || !Active()) return;
  settings = false;
  if (type == Panel::Line) DismissPanel();
  else if (!Searching()) panel_bottom = window.ClientSize().width < 500;
  panel = type;
  panel_request = panel_request.Get() + 1;
}

void Workspace::FocusMode() const {
  if (confirming || !Active()) return;
  settings = false;
  DismissPanel();
  focus_mode = !focus_mode;
  Active()->Focus();
}

void Workspace::Select(std::size_t index) const {
  if (confirming || index >= book->pages.size()) return;
  settings = false;
  DismissPanel();
  book.Update([index](Book& tabs) { tabs.Select(index); });
  Active()->Focus();
}

void Workspace::Cycle(bool backwards) const {
  if (confirming) return;
  settings = false;
  DismissPanel();
  book.Update([backwards](Book& tabs) { tabs.Cycle(backwards); });
}

#ifdef PLUMORA_MOBILE
void Workspace::BeforeReplace(std::function<void()> proceed) const {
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
    w.Save({.after_save = proceed});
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

void Workspace::RecoverDraft(std::size_t id) const {
  if (Active() || busy || confirming) return;
  auto drafts = session->drafts.Get();
  const auto found = std::ranges::find_if(drafts, [id](const auto& d) { return d.meta.id == id; });
  if (found == drafts.end()) return;
  auto tab = std::make_shared<Tab>(id, plumora::TextFile{found->text.GetText(), found->meta.encoding});
  tab->file = DocumentState{{}, found->meta.name, found->meta.encoding};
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
void Workspace::New() const {
  if (confirming || session->restoring) return;
#ifdef PLUMORA_MOBILE
  BeforeReplace([w = *this] {
    w.settings = false;
    w.DismissPanel();
    w.book.Update([prefs = w.session->preferences](Book& tabs) { tabs.Replace(prefs.Get()); });
    if (!w.session->Flush()) w.toast.Show(msg::recovery_failed);
  });
#else
  settings = false;
  DismissPanel();
  book.Update([prefs = session->preferences](Book& tabs) { tabs.Add(prefs.Get()); });
#endif
}

void Workspace::Zoom(int delta) const {
  if (auto tab = Active()) tab->SetZoom(delta ? ZoomPercent(tab->scale.Get()) + delta : 100);
}

void Workspace::Confirm(StringVariant message, std::function<void()> proceed) const {
  if (confirming || busy) return;
  confirming = true;
  dialog.Show(msg::discard_title, std::move(message), msg::discard, msg::keep_editing,
      [flag = confirming, proceed] { flag = false; proceed(); },
      [flag = confirming] { flag = false; },
      DialogOptions{.dismiss_on_outside_press = false, .dismiss_on_cancel = false});
}

void Workspace::Exit() const {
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

void Workspace::Close(Book::Ptr tab) const {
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

Task<bool> Workspace::Load(DocumentState info, std::string key, std::size_t revision,
                           std::optional<Encoding> encoding) const {
  const auto path = info.Path();
  const auto& pages = book->pages;
  auto existing = std::find_if(pages.begin(), pages.end(), [&](const auto& page) {
    return (!key.empty() && page->recent_key == key) || (path && path == page->file->Path());
  });
  if (existing != pages.end() && !encoding) {
    Select(static_cast<std::size_t>(existing - pages.begin()));
    co_await history->Remember(Active());
    co_return true;
  }
  auto data = co_await ReadDocument(info);
  if (!data) {
    if (key.empty()) toast.Show(msg::read_failed);
    co_return false;
  }
  auto decoded = co_await RunWorker(plumora::Decode, std::move(*data), encoding);
  if (!decoded) {
    toast.Show(encoding ? msg::encoding_mismatch : msg::invalid_text);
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
      info.encoding = tab->file->encoding;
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

void Workspace::Open(std::vector<FileReference> requested, std::optional<Encoding> encoding) const {
#ifdef PLUMORA_MOBILE
  BeforeReplace([w = *this, requested = std::move(requested), encoding] { w.BeginOpen(requested, encoding); });
#else
  BeginOpen(std::move(requested), encoding);
#endif
}

void Workspace::BeginOpen(std::vector<FileReference> requested, std::optional<Encoding> encoding) const {
  if (busy || confirming) return;
  busy = true;
  tasks.Launch([w = *this, requested = std::move(requested), encoding]() -> Task<void> {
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
    if (files.empty() && encoding) {
      if (auto file = co_await w.picker->OpenFileAsync()) {
        // An explicit encoding on an already open file is a reload. Use the
        // same unsaved-changes prompt as the status bar.
        if (auto path = file->AsFile()) {
          const auto& pages = w.book->pages;
          auto match = std::ranges::find_if(pages, [&](const auto& tab) { return tab->file->Path() == path; });
          if (match != pages.end()) {
            w.busy = false;
            w.Select(static_cast<std::size_t>(match - pages.begin()));
            w.Reopen(encoding);
            co_return;
          }
        }
        files.push_back(*file);
      }
    } else if (files.empty()) files = co_await w.picker->OpenFilesAsync();
#endif
    for (const auto& source : files) {
      DocumentState info{source, source.Name()};
      co_await w.Load(std::move(info), {}, revision, encoding);
    }
    w.busy = false;
    if (auto active = w.Active()) active->Focus();
  });
}

void Workspace::Reopen(std::optional<Encoding> encoding) const {
  const auto tab = Active();
  if (!tab || busy || confirming || session->restoring || session->drag ||
      (!tab->file->target && !tab->file->local)) return;
  const auto reopen = [w = *this, tab, encoding] {
    if (w.Active() != tab || w.busy || (!tab->file->target && !tab->file->local)) return;
    w.busy = true;
    w.tasks.Launch([w, tab, encoding, version = tab->revision.Get()]() -> Task<void> {
      auto info = tab->file.Get();
      auto data = co_await ReadDocument(info);
      std::optional<TextFile> decoded;
      if (data) decoded = co_await RunWorker(plumora::Decode, std::move(*data), encoding);
      w.busy = false;
      if (w.Active() != tab || tab->revision.Get() != version) {
        w.toast.Show(msg::changed_during_open);
        co_return;
      }
      if (!decoded) {
        w.toast.Show(!data ? msg::read_failed : encoding ? msg::encoding_mismatch : msg::invalid_text);
        tab->Focus();
        co_return;
      }
      // A fresh view key also detaches the old undo history. Do not replace
      // other tabs or release the original document until decoding succeeds.
      info.encoding = decoded->encoding;
      auto next = std::make_shared<Tab>(Book::next_id++, std::move(*decoded));
      next->file = std::move(info);
      next->recent_key = tab->recent_key;
      next->scale = tab->scale.Get();
      const auto line = std::min(tab->caret->line, next->document.GetLineCount() - 1);
      next->caret = ce::TextPosition{line, std::min(tab->caret->column, next->document.GetLineColumns(line))};
      w.DismissPanel();
      w.book.Update([next](Book& tabs) { tabs.pages[tabs.active] = next; });
      if (!w.session->Flush()) w.toast.Show(msg::recovery_failed);
    });
  };
#ifdef PLUMORA_MOBILE
  BeforeReplace(reopen);
#else
  if (tab->dirty) Confirm(tr(msg::reopen_unsaved, tr.Name(*tab)), reopen);
  else reopen();
#endif
}

void Workspace::Recent(plumora::RecentFile entry) const {
#ifdef PLUMORA_MOBILE
  if (auto tab = Active(); tab && tab->recent_key == entry.key) return tab->Focus();
  BeforeReplace([w = *this, entry] { w.BeginRecent(entry); });
#else
  BeginRecent(std::move(entry));
#endif
}

void Workspace::BeginRecent(plumora::RecentFile entry) const {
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

void Workspace::ClearRecent() const {
  if (busy || confirming) return;
  busy = true;
  tasks.Launch([w = *this]() -> Task<void> {
    const auto old = w.history->list.Get();
    w.history->Save({});
    for (const auto& entry : old.entries) co_await w.history->Forget(entry);
    w.busy = false;
  });
}

Task<void> Workspace::Restore() const {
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
      auto text = ce::Document(std::move(item.text)).CreateSnapshot();
      drafts.push_back({std::move(item), 0, text, {}});
    }
    session->drafts = std::move(drafts);
#endif
    for (auto& item : state->tabs) {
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
      std::optional<plumora::TextFile> disk;
      if (info.target || info.local) {
        auto result = co_await ReadDocument(info);
        if (result) {
          plumora::TextFile baseline;
          baseline.encoding = item.encoding;
          if (item.encoding != plumora::Encoding::Utf8)
            baseline.text = item.dirty ? item.original : item.text;
          disk = co_await RunWorker([](std::string bytes, plumora::TextFile original) {
            return plumora::DecodeForRestore(bytes, std::move(original));
          }, std::move(*result), std::move(baseline));
        }
      }
      const auto source = plumora::Resolve(item, disk);
      if (source == plumora::RestoreSource::Copy) {
        copy = true;
        info.target.reset();
        info.local.reset();
      }
      const bool from_disk = source == plumora::RestoreSource::Disk;
      auto content = from_disk ? std::move(*disk) : plumora::TextFile{std::move(item.text), item.encoding};
      info.encoding = content.encoding;
      auto tab = std::make_shared<Tab>(item.id, std::move(content));
      Book::next_id = std::max(Book::next_id, item.id + 1);
      tab->file = info;
      if (info.local || info.target) tab->recent_key = item.key;
      tab->dirty = !from_disk && (item.dirty || source == plumora::RestoreSource::Copy);
      if (tab->dirty && disk && source == plumora::RestoreSource::Draft)
        tab->baseline = ce::Document(std::move(disk->text)).CreateSnapshot();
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
    if (session->files.empty() && session->preferences->startup == plumora::Startup::Blank)
      restored.Add(session->preferences.Get());
  }
  book = std::move(restored);
  session->restoring = false;
  busy = false;
}

void Workspace::AutoSave(bool background) const {
  if (busy || confirming || session->drag || !session->preferences->auto_save) return;
  for (const auto& tab : book->pages) {
    const auto& info = tab->file.Get();
    if (!tab->dirty || tab->auto_paused || (!info.local && (!info.target || !info.target->CanWrite()))) continue;
    if (!background && std::chrono::steady_clock::now() - tab->edited < std::chrono::seconds(2)) continue;
    Save({.automatic = tab});
    break;
  }
}

void Workspace::Save(SaveRequest request) const {
  if (busy || confirming) return;
  auto tab = request.automatic ? request.automatic : Active();
  if (!tab) return;
  busy = true;
  tasks.Launch([w = *this, tab, request = std::move(request), snapshot = tab->document.CreateSnapshot(),
                version = tab->revision.Get()]() -> Task<void> {
    const auto& [save_as, encoding, automatic, after_save] = request;
    auto info = tab->file.Get();
    const bool overwrite = !save_as && (info.local || (info.target && info.target->CanWrite()));
    if (automatic || (encoding && overwrite)) {
      if (automatic && info.local && !info.local->OpenRandomAccess(FileAccessMode::ReadWrite).Succeeded()) {
        tab->auto_paused = true;
        w.toast.Show(msg::not_saved);
        w.busy = false;
        co_return;
      }
      auto disk = co_await ReadDocument(info);
      const bool unchanged = co_await RunWorker([](std::optional<std::string> bytes,
                                                   ce::DocumentSnapshot original, plumora::Encoding encoding) {
        return bytes && *bytes == plumora::TextFile{original.GetText(), encoding}.Encode();
      }, std::move(disk), tab->baseline, info.encoding);
      if (!unchanged) {
        tab->auto_paused = true;
        w.toast.Show(automatic ? msg::auto_conflict : msg::encoding_conflict);
        w.busy = false;
        co_return;
      }
      if (automatic && (version != tab->revision || !w.session->preferences->auto_save)) {
        w.busy = false;
        co_return;
      }
    }
    if (encoding) info.encoding = *encoding;
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto staged = w.temp.Child("plumora-" + std::to_string(stamp) + ".txt");
    bool saved = false;
    const auto ready = co_await RunWorker([](File file, ce::DocumentSnapshot document, plumora::Encoding encoding) {
      const auto bytes = plumora::TextFile{document.GetText(), encoding}.Encode();
      return bytes && file.WriteBytes(std::as_bytes(std::span(*bytes)));
    }, staged, snapshot, info.encoding);
    if (ready) {
      if (overwrite && info.local) {
        // Stage a sibling for atomic replacement even if temporary storage is on another volume.
        const auto sibling = info.local->Parent()->Child(staged.Name() + ".tmp");
        if (co_await staged.CopyToAsync(sibling)) {
          saved = co_await sibling.MoveToAsync(*info.local, true);
          if (!saved) co_await sibling.DeleteAsync();
        }
      } else if (overwrite) {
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
        }
      }
    }
    if (saved) {
      if (!overwrite || encoding) tab->file = std::move(info);
      tab->baseline = snapshot;
      tab->auto_paused = false;
      if (version == tab->revision) tab->dirty = false;
      if (!overwrite && tab->file->target) co_await w.history->Remember(tab);
    } else if (automatic) tab->auto_paused = true;
    co_await staged.DeleteAsync();
    w.busy = false;
    if (!automatic || !saved) w.toast.Show(saved ? msg::saved : msg::not_saved);
    if (after_save && saved && !tab->dirty && w.Active() == tab) {
      after_save();
      co_return;
    }
    if (!automatic && w.Active() == tab) tab->Focus();
  });
}

} // namespace plumora::ui
