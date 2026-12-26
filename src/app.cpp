#include <huxerui/huxerui.h>
#include <huxerui/codeeditor.h>
#include <ink/ink.h>

#include "text_file.h"
#include "tab_book.h"
#include "desktop.h"
#include "preferences.h"
#include <plumora_ui_resources.h>

#include <chrono>
#include <cmath>
#include <functional>
#include <memory>
#include <utility>

using namespace huxerui;
namespace ce = huxerui::codeeditor;
namespace msg = plumora_ui::strings;
using plumora::Language;
using plumora::Appearance;
using plumora::Preferences;

namespace {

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
};

struct Tab {
  std::size_t id;
  ce::EditorController editor;
  State<plumora::TextStats> stats;
  ce::Document document;
  State<std::size_t> selection{0};
  State<float> scale{1.0F};
  State<bool> can_undo{false}, can_redo{false};
  std::optional<ViewHandle> focus;
  State<DocumentState> file;
  State<bool> dirty{false};
  State<ce::TextPosition> caret{ce::TextPosition{}};
  std::size_t revision = 0;

  explicit Tab(std::size_t id, plumora::TextFile content = {}, std::optional<FileReference> target = {})
      : id(id), stats(plumora::TextStats(content.text)), document(std::move(content.text)),
        file(DocumentState{target, target ? target->Name() : "", content.has_bom}) {}

  void Changed(const ce::TextChangedEvent& event) {
    ++revision;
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

struct Session {
  State<Preferences> preferences{Preferences{}};
  State<Book> book{[] { Book initial; initial.Add(); return initial; }()};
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
  State<bool> busy;
  State<bool> confirming;
  State<bool> searching;
  State<bool> settings;
  TaskScope tasks;
  std::shared_ptr<FilePicker> picker;
  File temp;
  DialogHandle dialog;
  ToastHandle toast;
  Strings tr;

  Book::Ptr Active() const { return book->Current(); }

  void DismissSearch() const {
    if (searching) Active()->editor.ClearSearch();
    searching = false;
  }

  void Select(std::size_t index) const {
    if (confirming || index >= book->pages.size()) return;
    settings = false;
    DismissSearch();
    book.Update([index](Book& tabs) { tabs.Select(index); });
    Active()->Focus();
  }

  void Cycle(bool backwards) const {
    if (confirming) return;
    settings = false;
    DismissSearch();
    book.Update([backwards](Book& tabs) { tabs.Cycle(backwards); });
  }

  void New() const {
    if (confirming) return;
    settings = false;
    DismissSearch();
    book.Update([](Book& tabs) { tabs.Add(); });
  }

  void Confirm(StringVariant message, std::function<void()> proceed) const {
    if (confirming || busy) return;
    confirming = true;
    dialog.Show(msg::discard_title, std::move(message), msg::discard, msg::keep_editing,
        [flag = confirming, proceed] { flag = false; proceed(); },
        [flag = confirming] { flag = false; },
        DialogOptions{.dismiss_on_outside_press = false, .dismiss_on_cancel = false});
  }

  void Close(Book::Ptr tab) const {
    if (confirming || busy) return;
    auto close = [w = *this, tab] {
      if (w.Active() == tab) w.DismissSearch();
      w.book.Update([tab](Book& tabs) { tabs.Close(tab); });
      if (!w.searching) w.Active()->Focus();
    };
    if (tab->dirty) Confirm(tr(msg::unsaved_tab, tr.Name(*tab)), close);
    else close();
  }

  void Open(std::vector<FileReference> requested = {}) const {
    if (busy || confirming) return;
    busy = true;
    tasks.Launch([w = *this, requested = std::move(requested)]() -> Task<void> {
      auto files = requested;
      if (files.empty()) files = co_await w.picker->OpenFilesAsync();
      for (const auto& source : files) {
        const auto path = source.AsFile();
        const auto& pages = w.book->pages;
        auto existing = std::find_if(pages.begin(), pages.end(), [&](const auto& page) {
          const auto& target = page->file->target;
          return path && target && path == target->AsFile();
        });
        if (existing != pages.end()) {
          w.Select(static_cast<std::size_t>(existing - pages.begin()));
          continue;
        }
        auto data = co_await source.ReadBytesAsync();
        if (!data.Succeeded()) {
          w.toast.Show(msg::read_failed);
          continue;
        }
        const auto& bytes = data.Value();
        auto decoded = plumora::Decode(bytes.empty() ? std::string_view{} :
            std::string_view(reinterpret_cast<const char*>(bytes.data()), bytes.size()));
        if (!decoded) {
          w.toast.Show(msg::invalid_text);
          continue;
        }
        w.settings = false;
        w.DismissSearch();
        w.book.Update([&](Book& tabs) {
          // Only replace the untouched initial placeholder.
          auto first = tabs.Current();
          if (tabs.pages.size() == 1 && first->id == 1 && !first->file->target && !first->revision)
            tabs.pages.clear();
          tabs.Add(std::move(*decoded), source);
        });
      }
      w.busy = false;
      w.Active()->Focus();
    });
  }

  void Save(bool save_as) const {
    if (busy || confirming) return;
    auto tab = Active();
    auto document = tab->editor.GetDocument();
    if (!document) return;
    busy = true;
    tasks.Launch([w = *this, save_as, tab, snapshot = document->CreateSnapshot(), version = tab->revision]() -> Task<void> {
      auto info = tab->file.Get();
      auto output = plumora::TextFile{snapshot.GetText(), info.has_bom}.Encode();
      const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
      const auto staged = w.temp.Child("plumora-" + std::to_string(stamp) + ".txt");
      bool saved = false;
      if (co_await staged.WriteStringAsync(std::move(output))) {
        if (!save_as && info.target && info.target->CanWrite()) {
          saved = co_await info.target->ReplaceWithAsync(staged);
        } else {
          SaveFileOptions options;
          options.suggested_name = info.name.empty() ? w.tr(msg::default_file) : info.name;
          auto result = co_await w.picker->SaveFileAsync(staged, options);
          saved = result.saved;
          if (saved) {
            info.target = result.destination;
            info.name = info.target ? info.target->Name() : options.suggested_name;
            tab->file = std::move(info);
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

[[huxerui::composable]]
View SearchPanel(Workspace w) {
  auto query = UseState(TextEditingValue{});
  auto replacement = UseState(TextEditingValue{});
  auto field = UseViewHandle();
  Lifecycle([field] { field.RequestFocus(); });
  const auto next = [w] {
    if (!w.Active()->editor.FindNextSearchMatch()) w.toast.Show(msg::no_matches);
  };
  const auto replace = [w, query, replacement] {
    if (query->text.empty() || query->composition || replacement->composition) return;
    const auto result = w.Active()->editor.GetSearchState();
    if (!result || !result->match_count || result->pattern != query->text) {
      w.toast.Show(msg::no_matches);
      return;
    }
    if (w.Active()->editor.ReplaceAllSearchMatches(replacement->text)) {
      w.toast.Show(result->match_count == 1 ? w.tr(msg::replaced_one) :
                   w.tr(msg::replaced_many, result->match_count));
    }
  };
  auto input = TextField(query).Placeholder(msg::find).OnChanged([w, query](const TextEditingValue& value) {
      query = value;
      if (value.composition) return;
      if (value.text.empty()) w.Active()->editor.ClearSearch();
      else w.Active()->editor.Search({.pattern = value.text});
    }).OnSubmitted(next).With(field, Grow());
  auto replace_input = TextField(replacement).Placeholder(msg::replace_with).OnChanged([replacement](const TextEditingValue& value) {
      replacement = value;
    }).With(Grow());
#ifdef PLUMORA_MOBILE
  return Column {
    Row {std::move(input), Button(msg::find_next).OnClick(next).With(ink::Outlined{})}.With(Spacing(6)),
    Row {std::move(replace_input), Button(msg::replace_all).OnClick(replace)}.With(Spacing(6)),
  }.With(Spacing(6), Padding(EdgeInsets::Symmetric(0, 6)), CrossAlign(CrossAxisAlignment::Stretch))
      .On<ViewEvents::BackRequested>([w] { w.DismissSearch(); });
#else
  return Row {
    std::move(input), Button(msg::find_next).OnClick(next).With(ink::Outlined{}),
    std::move(replace_input),
    Button(msg::replace_all).OnClick(replace),
    IconButton(plumora_ui::images::close_tab, msg::close).OnClick([w] {
      w.DismissSearch();
      w.Active()->Focus();
    }).With(Background(Color::Transparent()), Tooltip(msg::close)),
  }.With(Spacing(10), CrossAlign(CrossAxisAlignment::Center), Padding(EdgeInsets::Symmetric(0, 10)));
#endif
}

[[huxerui::composable]]
View EditorPage(Book::Ptr tab, bool selected, bool searching, bool wrap, float font_size) {
  const auto& theme = UseTheme();
  const auto& c = theme.colors;
  auto focus = UseViewHandle();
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
  Lifecycle([tab, focus] {
    tab->focus = focus;
    return [tab] { tab->focus.reset(); };
  });
  Lifecycle([focus, selected, searching] {
    if (selected && !searching) focus.RequestFocus();
  }, selected, searching);
  ce::EditorOptions options;
  options.focus_handle = focus;
  options.document = tab->document;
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
  return ce::CodeEditor(tab->editor, std::move(options))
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

View Tool(ImageVariant image, StringVariant label, std::function<void()> action) {
  return IconButton(image, label).OnClick(std::move(action))
      .With(Background(Color::Transparent()), Tooltip(label));
}

[[huxerui::composable]]
View TabStrip(Workspace w) {
  const auto& theme = UseTheme();
  const auto& c = theme.colors;
  auto hovered = UseState<std::size_t>(0);
  auto scroll = UseScrollController();
  auto& measure = UseTextMeasurer();
  const auto center = CrossAlign(CrossAxisAlignment::Center);
  const auto& tabs = w.book.Get();
  const auto font = Font::System(14);
  std::vector<View> items;
  float offset = 0, left = 0, right = 0;
  for (std::size_t i = 0; i < tabs.pages.size(); ++i) {
    const auto tab = tabs.pages[i];
    const bool selected = i == tabs.active;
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
    offset += width;
    items.push_back(Row {
      Text(label).Style({font, selected ? c.on_surface : c.on_surface_variant})
          .VerticalAlign(TextVerticalAlign::Center)
          .LineLimit(1).Overflow(TextOverflow::MiddleEllipsis)
          .With(Grow(), Frame{.height = 40.0F}, Padding(EdgeInsets::Symmetric(12, 0)), Tooltip(name))
          .OnClick([w, i] { w.Select(i); }),
      show_close ? Tool(plumora_ui::images::close_tab, w.tr(msg::close_named, name),
                        [w, tab] { w.Close(tab); })
                 : View(Text(tab->dirty ? "●" : "").Style({Font::System(12), c.secondary})
                      .Align(TextAlign::Center).VerticalAlign(TextVerticalAlign::Center)
                      .With(Frame{.width = 40.0F, .height = 40.0F}).OnClick([w, i] { w.Select(i); })),
    }.With(center, Frame{.width = width, .height = 42.0F},
           Background(hot ? c.surface_container_high : selected ? c.background : Color::Transparent()),
           Border::Bottom(selected ? c.secondary : Color::Transparent(), 2),
           PointerCursor(PointerCursorKind::Hand))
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
  auto strip = ScrollView(Row(std::move(items)).With(center)).ScrollAxis(Axis::Horizontal)
      .Controller(scroll).With(Frame{.height = 44.0F, .max_width = offset + 40.0F});
#ifdef PLUMORA_MOBILE
  return Row {std::move(strip).With(Grow())}.With(center, Background(bar_color));
#else
  // Native controls reserve their own insets, including the left-hand macOS controls.
  return WindowTitleBar {
    Brand(theme),
    // Only the wrapper grows. Otherwise the scroll view consumes clicks in the empty title bar.
    Row {w.settings ? View{} : View(std::move(strip))}.With(Grow(), WindowDragRegion{}),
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
    Divider(), section(msg::appearance),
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
      (current->editor.*method)();
      current->Focus();
    };
  };
  const auto undo = edit(&ce::EditorController::Undo);
  const auto redo = edit(&ce::EditorController::Redo);
  const auto selected = tab->selection.Get() != 0;
  // Leave keyboard editing to text inputs while the search panel or settings are open.
  const auto editing_item = [w](StringResource label, Key key, auto action, bool enabled = true,
                                KeyModifiers modifiers = command) {
    auto item = MenuItem(label, action).Enabled(enabled && !w.settings);
    if (w.searching || w.settings) return item;
    return std::move(item).Shortcut(key, modifiers);
  };
  auto file = MenuItem(msg::file, {
    MenuItem(msg::new_tab, [w] { w.New(); }).Shortcut(Key::N, command),
    MenuItem(msg::open_file, open).Enabled(!w.busy).Shortcut(Key::O, command),
    MenuSection{},
    MenuItem(msg::save, save).Enabled(!w.busy).Shortcut(Key::S, command),
    MenuItem(msg::save_as, [w] { w.Save(true); }).Enabled(!w.busy).Shortcut(Key::S, shifted),
    MenuSection{},
    MenuItem(msg::close_tab, close).Shortcut(Key::W, command),
#if !defined(PLUMORA_MOBILE) && !defined(__APPLE__)
    MenuItem(msg::quit, [window] { window.Close(); }),
#endif
  });
  auto editing = MenuItem(msg::edit_menu, {
    editing_item(msg::undo, Key::Z, undo, tab->can_undo),
#ifdef __APPLE__
    editing_item(msg::redo, Key::Z, redo, tab->can_redo, shifted),
#else
    editing_item(msg::redo, Key::Y, redo, tab->can_redo),
#endif
    MenuSection{},
    editing_item(msg::cut, Key::X, edit(&ce::EditorController::CutToClipboard), selected),
    editing_item(msg::copy, Key::C, edit(&ce::EditorController::CopyToClipboard), selected),
    editing_item(msg::paste, Key::V, edit(&ce::EditorController::PasteFromClipboard)),
    editing_item(msg::select_all, Key::A, edit(&ce::EditorController::SelectAll)),
    MenuSection{},
    MenuItem(msg::find_replace, find).Shortcut(Key::F, command),
  });
  auto view = MenuItem(msg::view_menu, {
    MenuItem(msg::zoom_in, [w] { w.Active()->Zoom(10); }).Shortcut(Key::Equal, command),
    MenuItem(msg::zoom_out, [w] { w.Active()->Zoom(-10); }).Shortcut(Key::Minus, command),
    MenuItem(msg::zoom_reset, [w] { w.Active()->Zoom(0); }).Shortcut(Key::Digit0, command),
    MenuSection{},
    MenuItem(msg::wrap, [options] { options.Set(&Preferences::wrap, !options.values->wrap); })
        .Checked(options.values->wrap),
    MenuItem(msg::status_bar, [options] { options.Set(&Preferences::status_bar, !options.values->status_bar); })
        .Checked(options.values->status_bar),
#ifndef PLUMORA_MOBILE
    MenuItem(msg::fullscreen, [window] { window.SetFullscreen(!window.IsFullscreen()); })
        .Checked(window.IsFullscreen()).Shortcut(Key::F11),
#endif
    MenuSection{},
    MenuItem(msg::shortcuts, help).Shortcut(Key::F1),
    MenuItem(msg::settings, settings).Shortcut(Key::Comma, command),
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
  items.push_back(Row{Rule(c.outline, 18)}.With(Padding(EdgeInsets::Symmetric(6, 0))));
#endif
#endif
  const auto action = [&](ImageVariant icon, StringResource label, std::function<void()> click, bool enabled) {
    items.push_back(Tool(icon, label, std::move(click)).With(Enabled(enabled)));
  };
  const bool narrow = window.ClientSize().width < 320;
  if (!narrow) {
    action(plumora_ui::images::undo, msg::undo, undo, tab->can_undo);
    action(plumora_ui::images::redo, msg::redo, redo, tab->can_redo);
  }
#ifndef PLUMORA_MOBILE
  items.push_back(Row{Rule(c.outline, 18)}.With(Padding(EdgeInsets::Symmetric(6, 0))));
#endif
  action(plumora_ui::images::open_doc, msg::open_file, open, !w.busy);
  action(plumora_ui::images::save_doc, msg::save, save, !w.busy);
  action(plumora_ui::images::find_doc, w.searching ? msg::hide : msg::find_replace, find, true);
  items.push_back(Spacer().With(Grow()));
  action(plumora_ui::images::settings, msg::settings, settings, true);
  return Theme(ThemeDefinition{}.Set(std::move(menu_style)).Set(std::move(buttons)),
      Row(std::move(items)).With(CrossAlign(CrossAxisAlignment::Center),
          Padding(EdgeInsets::Symmetric(window.ClientSize().width < 400 ? 4 : 12, 0))));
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
  items.push_back(label(w.tr(msg::position, tab->caret->line + 1, tab->caret->column + 1), c.on_surface_variant));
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
View Notebook() {
  const auto& theme = UseTheme();
  const auto& c = theme.colors;
  const auto app = UseApplication();
  const auto window = UseWindow();
  const auto inbox = UseService<Session>();
  const auto book = inbox->book;
  const Strings tr{UseService<Resources>(), UseEnvironment<Locale>()};
  Workspace w{book, UseState(false), UseState(false), UseState(false), UseState(false),
              UseTaskScope(), UseService<FilePicker>(), app.Directories().temporary_directory,
              UseDialog(), UseToast(), tr};
  const Options options{inbox->preferences, app.Directories().data_directory, w.toast};
  const auto active = w.Active();
  const auto title = (w.settings ? tr(msg::settings) : (active->dirty ? "● " : "") + tr.Name(*active)) + " — Plumora";
  Lifecycle([window, title] { window.SetTitle(title); }, title);
  Lifecycle([window] { plumora::SetWindowIcon(window); });
  Lifecycle([w, inbox, window] {
    if (inbox->files.empty() || w.busy || w.confirming) return;
    window.Activate();
    inbox->pending = 0;
    w.Open(std::exchange(inbox->files, {}));
  }, inbox->pending.Get(), w.busy.Get(), w.confirming.Get(), tr.locale);

  const auto fresh = [w] { w.New(); };
  const auto find = [w] {
    if (w.confirming) return;
    w.settings = false;
    if (w.searching) w.DismissSearch();
    else w.searching = true;
  };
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
        w.tr(msg::help_zoom, mod) + "\n" + w.tr(msg::help_settings, mod), msg::got_it);
  };
  window.OnCloseRequest([w, window] {
    if (w.confirming || w.busy) return true;
    const auto& pages = w.book->pages;
    auto count = std::count_if(pages.begin(), pages.end(), [](const auto& page) { return page->dirty.Get(); });
    if (!count) return false;
    w.Confirm(count == 1 ? w.tr(msg::unsaved_one) : w.tr(msg::unsaved_many, count), [w, window] {
      for (const auto& page : w.book->pages) page->dirty = false;
      window.Close();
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
  bind(Key::F1, {}, help);
  bind(Key::Equal, command, [w] { w.Active()->Zoom(10); });
  bind(Key::Minus, command, [w] { w.Active()->Zoom(-10); });
  bind(Key::Digit0, command, [w] { w.Active()->Zoom(0); });
  bind(Key::S, shifted, [w] { w.Save(true); });
#endif
  bind(Key::H, command, [w] { w.settings = false; w.searching = true; });
  bind(Key::Tab, {.control = true}, [w] { w.Cycle(false); });
  bind(Key::Tab, {.shift = true, .control = true}, [w] { w.Cycle(true); });
  for (int i = 0; i < 9; ++i) {
    bind(static_cast<Key>(static_cast<int>(Key::Digit1) + i), command, [w, i] {
      w.Select(i == 8 ? w.book->pages.size() - 1 : static_cast<std::size_t>(i));
    });
  }
  bind(Key::Equal, shifted, [w] { w.Active()->Zoom(10); });
  window.OnShortcut(Key::Escape, {}, [find, w] {
    if (w.confirming) return false;
    if (w.settings) { w.settings = false; return true; }
    if (!w.searching) return false;
    find();
    return true;
  });
  const bool compact = window.ClientSize().width < 720;
  const auto stretch = CrossAlign(CrossAxisAlignment::Stretch);
  const auto prefs = options.values.Get();
  std::vector<View> pages;
  for (const auto& tab : book->pages) {
    pages.push_back(EditorPage(tab, tab == active && !w.settings, w.searching, prefs.wrap,
                               static_cast<float>(prefs.font_size)).Key(tab->id));
  }
  auto editor = Column {
    // Keep the editor subtree in the same slot. Remounting would attach its controller twice.
    w.searching ? SearchPanel(w) : View(Row{}),
    IndexedPages(std::move(pages), book->active).With(Grow()),
  }.With(Grow(), stretch, Padding(EdgeInsets::Symmetric(compact ? 10 : 24, 0)));
  auto body = Column {
#ifdef PLUMORA_MOBILE
    TabStrip(w),
#endif
    Toolbar(w, options, find, help), Divider(),
    std::move(editor),
    prefs.status_bar ? StatusBar(w) : View{},
  }.With(stretch);
  return Column {
#ifndef PLUMORA_MOBILE
    TabStrip(w),
#endif
    IndexedPages({std::move(body), SettingsPage(w, options, help)}, w.settings ? 1 : 0).With(Grow()),
  }.With(stretch, Background(c.background));
}

void InstallActivationHandler(ApplicationContext& context) {
  const auto inbox = std::make_shared<Session>();
  context.Provide(inbox);
  const auto app = UseApplication();
  const auto data = app.Directories().data_directory;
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
  context.OnActivation([inbox](ApplicationActivation activation) { inbox->Receive(activation); });
}

View App() {
  const auto prefs = UseService<Session>()->preferences.Get();
  const bool dark = prefs.Dark(UseSystemThemeBrightness() == ThemeBrightness::Dark);
  const bool chinese = prefs.Chinese(UseEnvironment<Locale>().LanguageTag());
  const auto locale = Locale::FromLanguageTag(chinese ? "zh-Hans" : "en");
  return ProvideEnvironment(locale, ink::InkTheme(Notebook(), dark ? ThemeBrightness::Dark : ThemeBrightness::Light));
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
