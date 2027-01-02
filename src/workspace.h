#pragma once

#include "session.h"
#include "ui/layout.h"

namespace plumora::ui {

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
#ifdef PLUMORA_DEBUG_PREVIEW
  State<Preview> preview;
#endif

  Book::Ptr Active() const { return book->Current(); }

  bool Searching() const { return panel.Get() == Panel::Find || panel.Get() == Panel::Replace; }

  void DismissPanel() const;

  void SetSettings(bool visible, bool customize = false) const;

  void Run(Cmd action) const;

  void About() const;

  void Show(Panel type) const;

  void FocusMode() const;

  void Select(std::size_t index) const;

  void Cycle(bool backwards) const;

#ifdef PLUMORA_MOBILE
  void BeforeReplace(std::function<void()> proceed) const;

  void RecoverDraft(std::size_t id) const;
#endif

  void New() const;

  void Zoom(int delta) const;

  void Confirm(StringVariant message, std::function<void()> proceed) const;

  void Exit() const;

  void Close(Book::Ptr tab) const;

  Task<bool> Load(DocumentState info, std::string key, std::size_t revision,
                  std::optional<Encoding> encoding = {}) const;

  void Open(std::vector<FileReference> requested = {}, std::optional<Encoding> encoding = {}) const;

  void BeginOpen(std::vector<FileReference> requested, std::optional<Encoding> encoding) const;

  void Reopen(std::optional<Encoding> encoding) const;

  void Recent(plumora::RecentFile entry) const;

  void BeginRecent(plumora::RecentFile entry) const;

  void ClearRecent() const;

  Task<void> Restore() const;

  void AutoSave(bool background = false) const;

  struct SaveRequest {
    bool save_as = false;
    std::optional<Encoding> encoding;
    Book::Ptr automatic;
    std::function<void()> after_save;
  };
  void Save(SaveRequest request) const;
};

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

} // namespace plumora::ui
