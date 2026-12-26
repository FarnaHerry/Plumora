#include <huxerui/huxerui.h>
#include <huxerui/codeeditor.h>
#include <ink/ink.h>

#include "text_file.h"
#include "navigation.h"
#include "markdown.h"
#include "tab_book.h"
#include "desktop.h"
#include "preferences.h"
#include <plumora_ui_resources.h>

#include <chrono>
#include <cmath>
#include <functional>
#include <map>
#include <memory>
#include <utility>

using namespace huxerui;
namespace ce = huxerui::codeeditor;
namespace md = plumora::markdown;
namespace msg = plumora_ui::strings;
using plumora::Language;
using plumora::Appearance;
using plumora::Preferences;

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

struct Tab {
  std::size_t id;
  ce::EditorController editor;
  State<plumora::TextStats> stats;
  ce::Document document;
  std::shared_ptr<ce::UndoManager> undo_history = ce::EditorOptions::CreateUndoHistory();
  std::optional<ce::TextRange> saved_range;
  std::optional<ce::ScrollMetrics> saved_scroll;
  State<std::size_t> selection{0};
  State<float> scale{1.0F};
  State<bool> can_undo{false}, can_redo{false};
  std::optional<ViewHandle> focus;
  State<DocumentState> file;
  State<bool> dirty{false};
  State<ce::TextPosition> caret{ce::TextPosition{}};
  State<std::size_t> revision{0};
  std::string recent_key;

  explicit Tab(std::size_t id, plumora::TextFile content = {}, std::optional<FileReference> target = {})
      : id(id), stats(plumora::TextStats(content.text)), document(std::move(content.text)),
        file(DocumentState{target, target ? target->Name() : "", content.has_bom}) {}

  void Changed(const ce::TextChangedEvent& event) {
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

struct Session {
  std::shared_ptr<LiveDrag> drag;
  std::shared_ptr<History> history;
  State<Preferences> preferences{Preferences{}};
  State<Book> book{Book{}};
  std::vector<WindowHandle> windows;
  State<std::size_t> window_count{1};
  std::vector<FileReference> files;
  State<std::size_t> pending{0};

  void Receive(const ApplicationActivation& activation) {
    if (const auto* batch = std::get_if<FileActivation>(&activation)) {
      files.insert(files.end(), batch->files.begin(), batch->files.end());
      pending = files.size();
    }
  }
};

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

  void New() const {
    if (confirming) return;
    settings = false;
    DismissPanel();
    book.Update([](Book& tabs) { tabs.Add(); });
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
      if (!w.Active()) w.focus_mode = false;
      else if (w.panel.Get() == Panel::None) w.Active()->Focus();
    };
    if (tab->dirty) Confirm(tr(msg::unsaved_tab, tr.Name(*tab)), close);
    else close();
  }

  Task<bool> Load(DocumentState info, std::string key = {}) const {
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
    auto read = info.target ? info.target->ReadBytesAsync() : info.local->ReadBytesAsync();
    auto data = co_await std::move(read);
    if (!data.Succeeded()) {
      if (key.empty()) toast.Show(msg::read_failed);
      co_return false;
    }
    const auto& bytes = data.Value();
    auto decoded = plumora::Decode(bytes.empty() ? std::string_view{} :
        std::string_view(reinterpret_cast<const char*>(bytes.data()), bytes.size()));
    if (!decoded) {
      toast.Show(msg::invalid_text);
      co_return true;
    }
    settings = false;
    DismissPanel();
    book.Update([&](Book& tabs) {
      auto first = tabs.Current();
      if (tabs.pages.size() == 1 && first->id == 1 && first->file->name.empty() && !first->revision)
        tabs.pages.clear();
      tabs.Add(std::move(*decoded), info.target);
      auto tab = tabs.Current();
      if (info.local) {
        info.has_bom = tab->file->has_bom;
        tab->file = info;
      }
      tab->recent_key = key;
    });
    co_await history->Remember(Active());
    co_return true;
  }

  void Open(std::vector<FileReference> requested = {}) const {
    if (busy || confirming) return;
    busy = true;
    tasks.Launch([w = *this, requested = std::move(requested)]() -> Task<void> {
      auto files = requested;
      if (files.empty()) files = co_await w.picker->OpenFilesAsync();
      for (const auto& source : files) {
        DocumentState info{source, source.Name()};
        co_await w.Load(std::move(info));
      }
      w.busy = false;
      if (auto active = w.Active()) active->Focus();
    });
  }

  void Recent(plumora::RecentFile entry) const {
    if (busy || confirming) return;
    busy = true;
    tasks.Launch([w = *this, entry]() -> Task<void> {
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
      if (info.local || info.target) loaded = co_await w.Load(std::move(info), entry.key);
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

  void Save(bool save_as) const {
    if (busy || confirming) return;
    auto tab = Active();
    if (!tab) return;
    auto document = tab->editor.GetDocument();
    if (!document) return;
    busy = true;
    tasks.Launch([w = *this, save_as, tab, snapshot = document->CreateSnapshot(), version = tab->revision.Get()]() -> Task<void> {
      auto info = tab->file.Get();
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
        } else {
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
      if (saved && version == tab->revision) tab->dirty = false;
      w.toast.Show(saved ? msg::saved : msg::not_saved);
      if (w.Active() == tab) tab->Focus();
    });
  }
};

View Brand(const ThemeSpec& theme) {
  return Canvas([c = theme.colors](PaintContext& paint, Size) {
    Path feather;
    feather.MoveTo({2, 26}).CubicTo({6, 18}, {14, 10}, {22, 4})
        .CubicTo({16, 7}, {10, 12}, {6, 18}).CubicTo({7, 8}, {15, 3}, {27, 1})
        .QuadraticTo({26, 5}, {24, 8}).LineTo({18, 11}).LineTo({23, 10})
        .QuadraticTo({21, 13}, {18, 14}).LineTo({12, 16}).LineTo({17, 16})
        .QuadraticTo({14, 19}, {8, 20}).LineTo({3, 27}).Close();
    paint.FillPath(std::move(feather), c.primary);
    paint.DrawRect({19, 19, 6, 7}, c.secondary, 1.0F);
  }).With(Frame{.width = 28.0F, .height = 28.0F});
}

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
    Tool(expanded ? plumora_ui::images::next_match : plumora_ui::images::expand_replace,
         msg::toggle_replace, toggle),
    std::move(input),
    Tool(plumora_ui::images::prev_match, msg::previous, [navigate] { navigate(true); }).With(PreventFocusChange{}),
    Tool(plumora_ui::images::next_match, msg::find_next, [navigate] { navigate(false); }).With(PreventFocusChange{}),
    Tool(plumora_ui::images::close_tab, msg::close, [w] { w.DismissPanel(); }),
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
    Tool(plumora_ui::images::close_tab, msg::close, [w] { w.DismissPanel(); }),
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

[[huxerui::composable]]
View EditorPage(Book::Ptr tab, bool selected, bool searching, bool wrap, float font_size) {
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
  settings.font_family = FontFamily::System();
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

View WindowContent(State<Book> book);

// Keep the original drag source mounted until the platform ends its pointer
// sequence. The document itself has exactly one owner, even before mouse-up.
struct TabHost {
  WindowHandle window;
  State<Book> book;
};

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
  float grab_x = 110;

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

  std::shared_ptr<LiveDrag> Live() const {
    auto drag = source.session->drag;
    return drag && drag->page == page ? drag : nullptr;
  }

  bool Ready() const {
    return source.window.IsOpen() && !source.busy && !source.confirming &&
           (Live() || std::ranges::find(source.book->pages, page) != source.book->pages.end());
  }

  void Over(const Workspace& target, std::size_t slot, bool drop) const {
    if (!Ready() || !target.window.IsOpen() || target.busy || target.confirming ||
        target.focus_mode || target.settings) return;
    auto drag = Live();
    if (!drag) return;
    ++drag->motion;
    if (drag->floating && target.window == drag->floating->window) return;
    const bool same = drag->owner.window == target.window;
    if (same && !drop) return;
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
    drag->grab_x = std::clamp(52.0F + event.origin.x, 52.0F, 230.0F);
    drag->original_position = source.window.Position();
    drag->maximized = source.window.IsMaximized();
#if defined(_WIN32) || (defined(__APPLE__) && !defined(PLUMORA_MOBILE))
    if (drag->single && drag->maximized) source.window.Restore();
    // Native drag transports stop sending target events over the desktop.
    // Keep the cursor just above the moving frame to expose underlying strips.
    source.tasks.Launch([self = *this, drag]() -> Task<void> {
      while (self.Live() == drag) {
        co_await Delay(std::chrono::milliseconds(16));
        if (self.Live() != drag) break;
        Point local;
        const auto window = drag->owner.window;
        if (!plumora::DragPointer(window, local)) continue;
        const auto pos = window.Position();
        if (!pos) continue;
        const auto size = window.ClientSize();
        if ((drag->single && window == self.source.window) ||
            (drag->floating && window == drag->floating->window)) {
          const Point next{pos->x + local.x - drag->grab_x, pos->y + local.y + 8};
          if (*pos != next) window.SetPosition(next);
        } else if (local.x < 0 || local.y < 0 || local.x >= size.width || local.y >= size.height) {
          self.Detach(local);
        }
      }
    });
#endif
  }

#ifndef PLUMORA_MOBILE
  void Detach(Point point) const {
    auto drag = Live();
    if (!drag || drag->failed || !source.app.SupportsMultipleWindows() ||
        drag->owner.book->pages.size() < 2) return;
    auto options = window_options;
    const auto size = source.window.ClientSize();
    options.initial_size = {std::min(size.width, options.initial_size.width),
                            std::min(size.height, options.initial_size.height)};
    if (auto pos = drag->owner.window.Position())
      options.initial_position = Point{pos->x + point.x - drag->grab_x, pos->y + point.y + 8};
    if (drag->single) {
      if (drag->owner.window == source.window || !drag->Move({source.window, source.book}, 0)) return;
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
    if (options.initial_position) drag->owner.window.SetPosition(*options.initial_position);
    drag->owner.window.Show();
  }

  void Outside(const Workspace& host, Point point) const {
    auto drag = Live();
    if (!drag || drag->owner.window != host.window) return;
#if defined(_WIN32) || (defined(__APPLE__) && !defined(PLUMORA_MOBILE))
    // Horizontal movement into the native caption buttons is not a split.
    // Native pointer tracking handles movement beyond actual window edges.
    if (point.y < 72) return;
#endif
    const auto motion = ++drag->motion;
    source.tasks.Post([self = *this, drag, motion, point] {
      if (self.Live() == drag && drag->motion == motion) self.Detach(point);
    });
  }
#endif

  void Finish(bool canceled) const {
    auto drag = Live();
    if (!drag) return;
    source.session->drag.reset();
    if (canceled && source.window.IsOpen()) {
      const auto slot = source.book->RestoreSlot(page, drag->original_index);
      drag->Move({source.window, source.book}, slot);
      source.book.Update([drag](Book& tabs) { tabs.SelectPage(drag->originally_active); });
      if (drag->single && drag->original_position) source.window.SetPosition(*drag->original_position);
      if (drag->single && drag->maximized) source.window.Maximize();
      source.window.Show();
    }
    source.lifted = Book::Ptr{};
    source.tasks.Post([source = source, drag, canceled] {
      if (drag->floating) {
        if (drag->floating->book->pages.empty()) drag->floating->window.Close();
        else drag->floating->window.SetPointerPassThrough(false);
      }
      const auto& window = drag->owner.window;
      if (!canceled && ((drag->single && window == source.window) ||
                        (drag->floating && window == drag->floating->window))) {
        const auto display = window.CurrentDisplay();
        if (auto pos = window.Position(); pos && display) {
          const auto area = display->work_area;
          const auto size = window.ClientSize();
          window.SetPosition({
              std::clamp(pos->x, area.x, area.x + std::max(0.0F, area.width - size.width)),
              std::clamp(pos->y, area.y, area.y + std::max(0.0F, area.height - size.height))});
        }
      }
      if (drag->owner.window.IsOpen()) {
        drag->owner.window.Activate();
        if (auto tab = drag->owner.book->Current()) tab->Focus();
      }
      if (source.book->pages.empty() && source.window != drag->owner.window) source.Exit();
    });
  }
};

#ifdef PLUMORA_MOBILE
constexpr auto drag_scope = DragDropScope::Window;
#else
constexpr auto drag_scope = DragDropScope::Application;
#endif
using TabDrop = DropEvents<TabDrag>;

View DraggableLabel(View label, TabDrag drag, const std::string& name, ColorScheme colors) {
  if (drag.source.busy || drag.source.confirming) return label;
  auto preview = [name, colors] {
    return Text(name).Style({Font::System(14), colors.on_surface})
        .LineLimit(1).Overflow(TextOverflow::MiddleEllipsis)
        .With(Frame{.max_width = 220.0F}, Padding(10), Background(colors.surface_container_high),
              CornerRadius(tab_radius), Border::Bottom(colors.secondary, 2));
  };
  DragGesture gesture;
#ifdef PLUMORA_MOBILE
  gesture.minimum_press_duration = std::chrono::milliseconds(350);
#else
  gesture.minimum_distance = 6.0F;
#endif
  return std::move(label).With(DragSource(drag, preview, gesture).Scope(drag_scope))
      .On<DragSourceEvents::Started>([drag](const DragEvent& event) { drag.Start(event); })
      .On<DragSourceEvents::Canceled>([drag](const DragEvent&) { drag.Finish(true); })
      .On<DragSourceEvents::Ended>([drag](const DragDropResult& end) {
#ifndef PLUMORA_MOBILE
        if (end.released_outside_application) drag.Detach(end.drag.window_position);
#endif
        drag.Finish(false);
      });
}

[[huxerui::composable]]
View TabStrip(Workspace w) {
  const auto& theme = UseTheme();
  const auto& c = theme.colors;
  auto hovered = UseState<std::size_t>(0);
  auto insertion = UseState(std::optional<std::size_t>{});
  std::vector<float> centers;
  auto scroll = UseScrollController();
  auto& measure = UseTextMeasurer();
  const auto center = CrossAlign(CrossAxisAlignment::Center);
  const auto& tabs = w.book.Get();
  const auto font = Font::System(14);
  std::vector<View> items;
  float offset = 0, left = 0, right = 0;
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
#ifdef PLUMORA_MOBILE
    const bool show_close = selected || hot;
    const auto marked = "● " + name;
    const auto& label = show_close && tab->dirty ? marked : name;
    const auto& measured = marked;
#else
    const bool show_close = hot;
    const auto& label = name;
    const auto& measured = name;
#endif
    const auto width = std::clamp(measure.MeasureText(measured, TextStyle{.font = font}).size.width + 74, 128.0F, 222.0F);
    if (selected) {
      left = offset;
      right = left + width + (i + 1 == tabs.pages.size() ? 40 : 0);
    }
    if (!hidden) {
      centers.push_back(offset + width / 2);
      offset += width;
    }
    const bool before = insertion.Get() == i;
    const bool after = i + 1 == tabs.pages.size() && insertion.Get() == i + 1;
    auto title = Text(label).Style({font, selected ? c.on_surface : c.on_surface_variant})
          .VerticalAlign(TextVerticalAlign::Center)
          .LineLimit(1).Overflow(TextOverflow::MiddleEllipsis)
          .With(Grow(), Frame{.height = 40.0F}, Padding(EdgeInsets::Symmetric(12, 0)));
#ifndef PLUMORA_MOBILE
    // With no possible merge target, let the compositor move the actual
    // window, including native snap, restore and multi-display behavior.
    const bool native_move = tabs.pages.size() == 1 && w.session->window_count.Get() == 1 && !lifted;
#else
    constexpr bool native_move = false;
#endif
    items.push_back(Row {
      native_move ? View(std::move(title).With(WindowDragRegion{})) :
          DraggableLabel(std::move(title).With(Tooltip(name)).OnClick([w, i] { w.Select(i); }),
                         {w, tab}, name, c),
      show_close ? Tool(plumora_ui::images::close_tab, w.tr(msg::close_named, name),
                        [w, tab] { w.Close(tab); })
                 : View(Text(tab->dirty ? "●" : "").Style({Font::System(12), c.secondary})
                      .Align(TextAlign::Center).VerticalAlign(TextVerticalAlign::Center)
                      .With(Frame{.width = 40.0F, .height = 40.0F}).OnClick([w, i] { w.Select(i); })),
    }.With(center, Frame{.width = hidden ? 0.0F : width, .height = 42.0F}, Opacity(hidden ? 0.0F : 1.0F),
           CornerRadius(tab_radius),
           Background(hot ? c.surface_container_high : selected ? c.background : Color::Transparent()),
           Border(c.secondary, EdgeInsets{.right = after ? 3.0F : 0.0F, .bottom = selected ? 2.0F : 0.0F,
                                         .left = before ? 3.0F : 0.0F}),
           PointerCursor(native_move ? PointerCursorKind::Default : PointerCursorKind::Hand))
      .On<ViewEvents::Hover>([hovered, id = tab->id](const HoverEvent& event) {
        if (event.type == HoverEventType::Enter) hovered = id;
        if (event.type == HoverEventType::Leave && hovered.Get() == id) hovered = 0;
      }).Key(tab->id));
  }
  items.push_back(Tool(plumora_ui::images::add_tab, msg::new_tab, [w] { w.New(); }));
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
#ifdef PLUMORA_MOBILE
    return Row{std::move(title), std::move(leave)}.With(center, Frame{.height = 44.0F},
        Padding(EdgeInsets::Symmetric(12, 0)));
#else
    return WindowTitleBar{std::move(title), std::move(leave)}
        .With(Padding(EdgeInsets::Symmetric(18, 0)));
#endif
  }
  auto strip = ScrollView(Row(std::move(items)).With(center)).ScrollAxis(Axis::Horizontal)
      .Controller(scroll).With(Frame{.height = 44.0F, .max_width = offset + 40.0F});
  auto slot = [scroll, centers = std::move(centers)](const DropEvent& event) {
    return plumora::TabSlot(centers, event.position.x, scroll.Offset());
  };
  auto mark = [w, slot, insertion, scroll](const TabDrag& drag, const DropEvent& event) {
    if (scroll.ContentExtent() > scroll.ViewportExtent()) {
      if (event.position.x < 24) scroll.ScrollBy(-12);
      else if (event.position.x > scroll.ViewportExtent() - 24) scroll.ScrollBy(12);
    }
    insertion = slot(event);
    drag.Over(w, slot(event), false);
  };
  auto target = Row {
    w.settings ? View{} : View(std::move(strip)),
#ifndef PLUMORA_MOBILE
    // A DropTarget claims pointer hits on its entire row. A child drag region
    // wins the native hit test while letting tab drops reach the parent.
    Row{}.With(Grow(), Frame{.height = 44.0F}, WindowDragRegion{}),
#endif
  }
      .With(DropTarget::Accepts<TabDrag>([w](const TabDrag& drag) {
        return drag.Ready() && !w.settings && !w.confirming && !w.busy;
      }).Scope(drag_scope))
      .On<TabDrop::Entered>(mark).On<TabDrop::Moved>(mark)
      .On<TabDrop::Exited>([insertion, w](const TabDrag& drag, const DropEvent& event) {
        insertion = std::nullopt;
#ifndef PLUMORA_MOBILE
        drag.Outside(w, event.window_position);
#endif
      })
      .On<TabDrop::Dropped>([slot, w, insertion](const TabDrag& drag, const DropEvent& event) {
        insertion = std::nullopt;
        drag.Over(w, slot(event), true);
      });
#ifdef PLUMORA_MOBILE
  return std::move(target).With(center, Frame{.height = 44.0F}, Background(bar_color));
#else
  // Native controls reserve their own insets, including the left-hand macOS controls.
  return WindowTitleBar {
    Brand(theme),
    std::move(target).With(Grow()),
    Row{}.With(Frame{.width = 64.0F, .height = 44.0F}, WindowDragRegion{}),
  }.With(Spacing(10), Padding(EdgeInsets::Symmetric(12, 0)), Background(bar_color));
#endif
}

[[huxerui::composable]]
View SettingsPage(Workspace w, Options options, std::function<void()> help) {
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
      Item::IconOnly(plumora_ui::images::light_theme, msg::light_mode),
      Item::IconOnly(plumora_ui::images::dark_theme, msg::dark_mode)};
  std::vector<StringVariant> languages{msg::system_mode, "简体中文", "English"};
  const auto back = [w] { w.settings = false; };
  return ScrollView(Column {
    Row {
      Tool(plumora_ui::images::back, msg::back_to_editor, back),
      Text(msg::settings).Style({Font::System(24), c.primary}).With(Grow()),
      Button(msg::shortcuts).OnClick(help).With(ink::Outlined{}, Tooltip("F1")),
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
    row(msg::startup, Select(std::vector<StringVariant>{msg::start_home, msg::start_blank},
            static_cast<std::size_t>(selected.startup), [](const StringVariant& label) { return Text(label).LineLimit(1); })
        .OnChanged([options](std::size_t index) {
          options.Set(&Preferences::startup, static_cast<plumora::Startup>(index));
        }).With(Frame{.width = 166.0F}, Tooltip(msg::startup))),
    Divider(), section(msg::editing),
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
  }.With(CrossAlign(CrossAxisAlignment::Stretch), Spacing(10), Padding(EdgeInsets::Symmetric(inset, 20))))
      .On<ViewEvents::BackRequested>(back);
}

View Rule(Color color, float height) {
  color.alpha *= 0.32F;
  return Row{}.With(Frame{.width = 1.0F, .height = height}, Background(color));
}

#ifdef __APPLE__
constexpr KeyModifiers command{.meta = true};
constexpr KeyModifiers shifted{.shift = true, .meta = true};
#else
constexpr KeyModifiers command{.control = true};
constexpr KeyModifiers shifted{.shift = true, .control = true};
#endif

// Use for every row of a menu that contains toggles. HuxerUI uses the same
// themed size and gap for a leading icon and a check, but omits unchecked marks.
MenuItem CheckColumnItem(StringVariant label, std::function<void()> action,
                         std::optional<bool> checked = std::nullopt) {
  static const auto blank = VectorAsset::Create({1, 1}, [](VectorBuilder&) {});
  auto item = checked.value_or(false)
      ? MenuItem(std::move(label), std::move(action))
      : MenuItem(blank, std::move(label), std::move(action));
  // Keep ordinary commands distinct from unchecked toggles for accessibility.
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
    Image(plumora_ui::images::md_arrow).Fit(ImageFit::Contain).Tint(c.on_surface)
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
View Toolbar(Workspace w, Options options, std::function<void()> find, std::function<void()> help) {
  const auto& c = UseTheme().colors;
  const auto window = UseWindow();
  const auto tab = w.Active();
  const auto close = [w] {
    if (w.settings) w.settings = false;
    else w.Close(w.Active());
  };
  const auto open = [w] { w.Open(); };
  const auto save = [w] { w.Save(false); };
  const auto settings = [w] { if (!w.confirming) w.settings = !w.settings; };
  const auto edit = [w](auto method) {
    return [w, method] {
      if (w.confirming || w.settings) return;
      auto current = w.Active();
      if (!current) return;
      (current->editor.*method)();
      current->Focus();
    };
  };
  const auto undo = edit(&ce::EditorController::Undo);
  const auto redo = edit(&ce::EditorController::Redo);
  const auto selected = tab && tab->selection.Get() != 0;
  // Leave keyboard editing to text inputs while the search panel or settings are open.
  const auto editing_item = [w](StringResource label, Key key, auto action, bool enabled = true,
                                KeyModifiers modifiers = command) {
    auto item = MenuItem(label, action).Enabled(enabled && !w.settings);
    if (w.panel.Get() != Panel::None || w.settings) return item;
    return std::move(item).Shortcut(key, modifiers);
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
    MenuItem(msg::new_tab, [w] { w.New(); }).Shortcut(Key::N, command),
    MenuItem(msg::open_file, open).Enabled(!w.busy).Shortcut(Key::O, command),
    MenuItem(msg::recent_files, std::move(recent)).Enabled(!w.busy && !entries.empty()),
    MenuSection{},
    MenuItem(msg::save, save).Enabled(tab && !w.busy).Shortcut(Key::S, command),
    MenuItem(msg::save_as, [w] { w.Save(true); }).Enabled(tab && !w.busy).Shortcut(Key::S, shifted),
    MenuSection{},
    MenuItem(msg::close_tab, close).Enabled(tab || w.settings).Shortcut(Key::W, command),
#if !defined(PLUMORA_MOBILE) && !defined(__APPLE__)
    MenuItem(msg::quit, [window] { window.Close(); }),
#endif
  });
  auto editing = MenuItem(msg::edit_menu, {
    editing_item(msg::undo, Key::Z, undo, tab && tab->can_undo),
#ifdef __APPLE__
    editing_item(msg::redo, Key::Z, redo, tab && tab->can_redo, shifted),
#else
    editing_item(msg::redo, Key::Y, redo, tab && tab->can_redo),
#endif
    MenuSection{},
    editing_item(msg::cut, Key::X, edit(&ce::EditorController::CutToClipboard), selected),
    editing_item(msg::copy, Key::C, edit(&ce::EditorController::CopyToClipboard), selected),
    editing_item(msg::paste, Key::V, edit(&ce::EditorController::PasteFromClipboard)),
    editing_item(msg::select_all, Key::A, edit(&ce::EditorController::SelectAll)),
    MenuSection{},
    MenuItem(msg::find, find).Shortcut(Key::F, command),
    MenuItem(msg::find_replace, [w] { w.Show(Panel::Replace); }).Shortcut(Key::H, command),
    MenuItem(msg::go_to_line, [w] { w.Show(Panel::Line); }).Shortcut(Key::G, command),
  }).Enabled(tab != nullptr);
  auto view = MenuItem(msg::view_menu, {
    CheckColumnItem(msg::zoom_in, [w] { w.Zoom(10); }).Enabled(tab != nullptr).Shortcut(Key::Equal, command),
    CheckColumnItem(msg::zoom_out, [w] { w.Zoom(-10); }).Enabled(tab != nullptr).Shortcut(Key::Minus, command),
    CheckColumnItem(msg::zoom_reset, [w] { w.Zoom(0); }).Enabled(tab != nullptr).Shortcut(Key::Digit0, command),
    MenuSection{},
    CheckColumnItem(msg::wrap, [options] { options.Set(&Preferences::wrap, !options.values->wrap); },
                    options.values->wrap),
    CheckColumnItem(msg::focus_mode, [w] { w.FocusMode(); }, w.focus_mode.Get()).Enabled(tab != nullptr).Shortcut(Key::F8),
    CheckColumnItem(msg::status_bar, [options] { options.Set(&Preferences::status_bar, !options.values->status_bar); },
                    options.values->status_bar),
#ifndef PLUMORA_MOBILE
    CheckColumnItem(msg::fullscreen, [window] { window.SetFullscreen(!window.IsFullscreen()); },
                    window.IsFullscreen()).Shortcut(Key::F11),
#endif
    MenuSection{},
    CheckColumnItem(msg::shortcuts, help).Shortcut(Key::F1),
    CheckColumnItem(msg::settings, settings).Shortcut(Key::Comma, command),
  });

  auto buttons = UseEnvironment<IconButtonStyle>();
  buttons.disabled.background = Color::Transparent();
#ifdef PLUMORA_MOBILE
  buttons.minimum_interactive_size = 44;
#endif
  auto menu_style = UseEnvironment<MenuStyle>();
  menu_style.separator_mode = MenuSeparatorMode::BetweenSections;
  std::vector<View> items;
#ifdef PLUMORA_MOBILE
  const auto menu = UseMenu();
  const auto anchor = UseViewHandle();
  items.push_back(Tool(plumora_ui::images::more, msg::more_tools, [menu, anchor, file, editing, view] {
    menu.Show(anchor, {file, editing, view});
  }).With(anchor));
#else
  items.push_back(MenuBar({std::move(file), std::move(editing), std::move(view)}));
#ifndef __APPLE__
  if (tab) items.push_back(Row{Rule(c.outline, 18)}.With(Padding(EdgeInsets::Symmetric(6, 0))));
#endif
#endif
  const auto action = [&](ImageVariant icon, StringResource label, std::function<void()> click, bool enabled) {
    items.push_back(Tool(icon, label, std::move(click)).With(Enabled(enabled)));
  };
  const auto width = window.ClientSize().width;
  if (tab) {
    if (width >= 360) {
      action(plumora_ui::images::undo, msg::undo, undo, tab->can_undo);
      action(plumora_ui::images::redo, msg::redo, redo, tab->can_redo);
    }
#ifndef PLUMORA_MOBILE
    items.push_back(Row{Rule(c.outline, 18)}.With(Padding(EdgeInsets::Symmetric(6, 0))));
#endif
    if (width >= 280) {
      action(plumora_ui::images::open_doc, msg::open_file, open, !w.busy);
      action(plumora_ui::images::save_doc, msg::save, save, !w.busy);
    }
    action(plumora_ui::images::find_doc, w.Searching() ? msg::hide : msg::find_replace, [w] {
      if (w.Searching()) w.DismissPanel();
      else w.Show(Panel::Replace);
    }, true);
#ifdef PLUMORA_MOBILE
    const bool compact = width < 680;
#else
    items.push_back(Row{Rule(c.outline, 18)}.With(Padding(EdgeInsets::Symmetric(6, 0))));
    const bool compact = width < 840;
#endif
    auto formatting = menu_style;
    formatting.maximum_height = std::max(120.0F, window.ClientSize().height - 104.0F);
    items.push_back(Theme(ThemeDefinition{}.Set(std::move(formatting)), MarkdownTools(w, compact)));
  }
  items.push_back(Spacer().With(Grow()));
  action(plumora_ui::images::settings, msg::settings, settings, true);
  auto tools = Theme(ThemeDefinition{}.Set(std::move(menu_style)).Set(std::move(buttons)),
      Row(std::move(items)).With(CrossAlign(CrossAxisAlignment::Center),
          Padding(EdgeInsets::Symmetric(window.ClientSize().width < 400 ? 4 : 12, 0))));
  return IndexedPages({std::move(tools), Row{}}, w.focus_mode ? 1 : 0);
}

[[huxerui::composable]]
View StatusBar(Workspace w) {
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
  if (width >= 740) info(w.tr(msg::plain_text));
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
#elif defined(__APPLE__)
  const std::string fresh = "⌘N", open = "⌘O";
#else
  const std::string fresh = "Ctrl+N", open = "Ctrl+O";
#endif
  auto create = action(plumora_ui::images::add_tab, msg::start_new, fresh, [w] { w.New(); });
  auto browse = action(plumora_ui::images::open_doc, msg::start_open, open, [w] { w.Open(); });
  const auto& recent = w.history->list->entries;
  std::vector<View> files;
  if (recent.empty()) {
    files.push_back(Text(msg::start_empty).Style({Font::System(14), c.on_surface_variant})
        .With(Padding(EdgeInsets::Symmetric(0, 12))));
  }
  for (const auto& entry : recent) {
    const auto name = entry.Name();
    files.push_back(button(Row {
      icon(plumora_ui::images::document, c.on_surface_variant, 21),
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
              UseState(false), UseState(false),
              UseTaskScope(), UseService<FilePicker>(), app.Directories().temporary_directory,
              UseDialog(), UseToast(), tr, inbox};
  const Options options{inbox->preferences, app.Directories().data_directory, w.toast};
  const auto active = w.Active();
  const auto title = w.settings ? tr(msg::settings) + " — Plumora" :
      active ? (active->dirty ? "● " : "") + tr.Name(*active) + " — Plumora" : "Plumora";
  Lifecycle([window, title] { window.SetTitle(title); }, title);
  Lifecycle([window, inbox] {
    plumora::SetWindowIcon(window);
    inbox->windows.push_back(window);
    inbox->window_count = inbox->windows.size();
    return [window, inbox] {
      std::erase(inbox->windows, window);
      inbox->window_count = inbox->windows.size();
    };
  });
  window.OnLifecycleChanged([window, inbox](WindowLifecycleState state) {
    if (state == WindowLifecycleState::Active) {
      std::erase(inbox->windows, window);
      inbox->windows.push_back(window);
    }
  });
  Lifecycle([w, inbox, window] {
    if (inbox->files.empty() || w.busy || w.confirming ||
        (!inbox->windows.empty() && inbox->windows.back() != window)) return;
    window.Activate();
    inbox->pending = 0;
    w.Open(std::exchange(inbox->files, {}));
  }, inbox->pending.Get(), w.busy.Get(), w.confirming.Get(), tr.locale);

  const auto fresh = [w] { w.New(); };
  const auto find = [w] { w.Show(Panel::Find); };
  const auto help = [w] {
#ifdef __APPLE__
    const std::string mod = "⌘";
#else
    const std::string mod = "Ctrl + ";
#endif
    w.dialog.Show(msg::help_title,
        w.tr(msg::help_tabs, mod) + "\n" + w.tr(msg::help_cycle) + "\n" +
        w.tr(msg::help_jump, mod) + "\n" + w.tr(msg::help_files, mod) + "\n" +
        w.tr(msg::help_save_as, mod) + "\n" + w.tr(msg::help_search, mod) + "\n" +
        w.tr(msg::help_navigation, mod) + "\n" + w.tr(msg::help_zoom, mod) + "\n" + w.tr(msg::help_settings, mod), msg::got_it);
  };
  window.OnCloseRequest([w] {
    if (w.allow_close) return false;
    if (w.confirming || w.busy || w.session->drag) return true;
    const auto& pages = w.book->pages;
    auto count = std::count_if(pages.begin(), pages.end(), [](const auto& page) { return page->dirty.Get(); });
    if (!count) return false;
    w.Confirm(count == 1 ? w.tr(msg::unsaved_one) : w.tr(msg::unsaved_many, count), [w] {
      w.Exit();
    });
    return true;
  }, tr.locale);
  const auto bind = [window, w](Key key, KeyModifiers mods, std::function<void()> action) {
    window.OnShortcut(key, mods, [w, action] {
      if (!w.confirming) action();
      return true;
    }, w.tr.locale);
  };
  bind(Key::T, command, fresh);
#ifdef PLUMORA_MOBILE
  bind(Key::N, command, fresh);
  bind(Key::W, command, [w] {
    if (w.settings) w.settings = false;
    else w.Close(w.Active());
  });
  bind(Key::Comma, command, [w] { w.settings = !w.settings; });
  bind(Key::O, command, [w] { w.Open(); });
  bind(Key::S, command, [w] { w.Save(false); });
  bind(Key::F, command, find);
  bind(Key::F8, {}, [w] { w.FocusMode(); });
  bind(Key::G, command, [w] { w.Show(Panel::Line); });
  bind(Key::H, command, [w] { w.Show(Panel::Replace); });
  bind(Key::F1, {}, help);
  bind(Key::Equal, command, [w] { w.Zoom(10); });
  bind(Key::Minus, command, [w] { w.Zoom(-10); });
  bind(Key::Digit0, command, [w] { w.Zoom(0); });
  bind(Key::S, shifted, [w] { w.Save(true); });
#endif
  bind(Key::Tab, {.control = true}, [w] { w.Cycle(false); });
  bind(Key::Tab, {.shift = true, .control = true}, [w] { w.Cycle(true); });
  for (int i = 0; i < 9; ++i) {
    bind(static_cast<Key>(static_cast<int>(Key::Digit1) + i), command, [w, i] {
      if (w.Active()) w.Select(i == 8 ? w.book->pages.size() - 1 : static_cast<std::size_t>(i));
    });
  }
  bind(Key::Equal, shifted, [w] { w.Zoom(10); });
  const auto back = [w] {
    if (w.confirming) return false;
    if (w.settings) w.settings = false;
    else if (w.panel.Get() != Panel::None) w.DismissPanel();
    else if (w.focus_mode) w.FocusMode();
    else return false;
    return true;
  };
  window.OnShortcut(Key::Escape, {}, back);
  const bool compact = window.ClientSize().width < 720;
  const auto stretch = CrossAlign(CrossAxisAlignment::Stretch);
  const auto prefs = options.values.Get();
  std::vector<View> pages;
  for (const auto& tab : book->pages) {
    pages.push_back(EditorPage(tab, tab == active && !w.settings, w.panel.Get() != Panel::None, prefs.wrap,
                               static_cast<float>(prefs.font_size)).Key(tab->id));
  }
  const bool overlay = w.panel.Get() != Panel::None;
  const auto inset = w.focus_mode ? std::max(12.0F, (window.ClientSize().width - 860) / 2)
                                  : compact ? 10.0F : 24.0F;
  // Only the second layer changes. Keep the editor and its controller mounted.
  auto editor = Stack {
    active ? IndexedPages(std::move(pages), book->active).With(Padding(EdgeInsets::Symmetric(inset, 0)))
           : StartPage(w),
    overlay ? FloatingPanel(w) : View{},
  }.With(Grow(), Align(HorizontalAlignment::Stretch, VerticalAlignment::Stretch));
  auto body = Column {
#ifdef PLUMORA_MOBILE
    TabStrip(w),
#endif
    Toolbar(w, options, find, help), w.focus_mode ? View(Row{}) : View(Divider()),
    std::move(editor),
    active && prefs.status_bar && !w.focus_mode ? StatusBar(w) : View{},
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
#endif
  if (overlay || w.focus_mode) body = std::move(body).On<ViewEvents::BackRequested>([back] { back(); });
  // IconButton derives its hover and press clip from the theme's normal surface.
  auto buttons = UseEnvironment<IconButtonStyle>();
  buttons.normal.corner_radii = CornerRadii{tool_radius};
  return ProvideEnvironment(std::move(buttons), Column {
#ifndef PLUMORA_MOBILE
    TabStrip(w),
#endif
    IndexedPages({std::move(body), SettingsPage(w, options, help)}, w.settings ? 1 : 0).With(Grow()),
  }.With(stretch, Background(c.background)));
}

void InstallActivationHandler(ApplicationContext& context) {
  const auto inbox = std::make_shared<Session>();
  context.Provide(inbox);
  const auto app = UseApplication();
  const auto data = app.Directories().data_directory;
  inbox->history = std::make_shared<History>(data);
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
#endif
  if (saved.Succeeded()) inbox->preferences = Preferences::Decode(saved.Value());
  if (const auto& startup = app.StartupActivation()) inbox->Receive(*startup);
  if (inbox->files.empty() && inbox->preferences->startup == plumora::Startup::Blank)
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
