#include <huxerui/huxerui.h>
#include <huxerui/codeeditor.h>
#include <ink/ink.h>

#include "text_file.h"
#include "tab_book.h"
#include "desktop.h"

#include <chrono>
#include <functional>
#include <memory>
#include <utility>

using namespace huxerui;
namespace ce = huxerui::codeeditor;

namespace {

const WindowOptions window_options{
    .title = "Pluma",
#ifndef PLUMA_MOBILE
    .initial_size = {1040, 680},
    .minimum_size = Size{780, 380},
    .chrome_mode = WindowChromeMode::Custom,
    .title_bar_height = 64.0F,
#endif
};

struct DocumentState {
  std::optional<FileReference> target;
  std::string name = "未命名";
  bool has_bom = false;
};

struct Tab {
  std::size_t id;
  ce::EditorController editor;
  ce::Document document;
  std::optional<ViewHandle> focus;
  State<DocumentState> file;
  State<bool> dirty{false};
  State<ce::TextPosition> caret{ce::TextPosition{}};
  std::size_t revision = 0;

  explicit Tab(std::size_t id, pluma::TextFile content = {}, std::optional<FileReference> target = {})
      : id(id), document(std::move(content.text)),
        file(DocumentState{target, target ? target->Name() : "未命名 " + std::to_string(id), content.has_bom}) {}

  void Focus() const {
    if (focus) focus->RequestFocus();
  }
};

using Book = pluma::TabBook<Tab>;

struct Session {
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
  TaskScope tasks;
  std::shared_ptr<FilePicker> picker;
  File temp;
  DialogHandle dialog;
  ToastHandle toast;

  Book::Ptr Active() const { return book->Current(); }

  void DismissSearch() const {
    if (searching) Active()->editor.ClearSearch();
    searching = false;
  }

  void Select(std::size_t index) const {
    if (confirming || index >= book->pages.size()) return;
    DismissSearch();
    book.Update([index](Book& tabs) { tabs.Select(index); });
    Active()->Focus();
  }

  void Cycle(bool backwards) const {
    if (confirming) return;
    DismissSearch();
    book.Update([backwards](Book& tabs) { tabs.Cycle(backwards); });
  }

  void New() const {
    if (confirming) return;
    DismissSearch();
    book.Update([](Book& tabs) { tabs.Add(); });
  }

  void Confirm(std::string message, std::function<void()> proceed) const {
    if (confirming || busy) return;
    confirming = true;
    dialog.Show("放弃未保存的更改？", std::move(message), "放弃更改", "返回编辑",
        [flag = confirming, proceed] { flag = false; proceed(); },
        [flag = confirming] { flag = false; },
        DialogOptions{.dismiss_on_outside_press = false, .dismiss_on_cancel = false});
  }

  void Close() const {
    if (confirming || busy) return;
    auto tab = Active();
    auto close = [w = *this, tab] {
      w.DismissSearch();
      w.book.Update([tab](Book& tabs) { tabs.Close(tab); });
    };
    if (tab->dirty) Confirm("“" + tab->file->name + "”还有更改未保存。", close);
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
          w.toast.Show("读取失败，请检查文件权限");
          continue;
        }
        const auto& bytes = data.Value();
        auto decoded = pluma::Decode(bytes.empty() ? std::string_view{} :
            std::string_view(reinterpret_cast<const char*>(bytes.data()), bytes.size()));
        if (!decoded) {
          w.toast.Show("无法打开，请选择 UTF-8 文本文件");
          continue;
        }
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
      auto output = pluma::TextFile{snapshot.GetText(), info.has_bom}.Encode();
      const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
      const auto staged = w.temp.Child("pluma-" + std::to_string(stamp) + ".txt");
      bool saved = false;
      if (co_await staged.WriteStringAsync(std::move(output))) {
        if (!save_as && info.target && info.target->CanWrite()) {
          saved = co_await info.target->ReplaceWithAsync(staged);
        } else {
          SaveFileOptions options;
          options.suggested_name = info.target ? info.name : "未命名.txt";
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
      w.toast.Show(saved ? "已保存" : "未完成保存");
      if (w.Active() == tab) tab->Focus();
    });
  }
};

View Brand(const ThemeSpec& theme) {
  const auto& c = theme.colors;
  auto feather = Canvas([ink = c.primary](PaintContext& paint, Size) {
    Path plume;
    plume.MoveTo({2, 34}).CubicTo({7, 24}, {18, 13}, {29, 5})
        .CubicTo({21, 9}, {13, 16}, {7, 24}).CubicTo({9, 10}, {20, 3}, {35, 1})
        .QuadraticTo({34, 7}, {31, 11}).LineTo({24, 14}).LineTo({30, 13})
        .QuadraticTo({27, 17}, {24, 19}).LineTo({16, 21}).LineTo({22, 21})
        .QuadraticTo({18, 25}, {10, 26}).LineTo({3, 35}).Close();
    paint.FillPath(std::move(plume), ink);
  }).With(Frame{.width = 36.0F, .height = 36.0F});
  return Row {
    std::move(feather),
    Text("Pluma").Style({Font::FromFamily(FontFamily::Named("Georgia"), 29), c.primary}),
    Canvas([seal = c.secondary](PaintContext& paint, Size) {
      paint.DrawRect({0, 0, 8, 12}, seal, 1.5F);
    }).With(Frame{.width = 8.0F, .height = 12.0F}),
  }.With(Spacing(7), CrossAlign(CrossAxisAlignment::Center));
}

[[huxerui::composable]]
View SearchPanel(Workspace w) {
  auto query = UseState(TextEditingValue{});
  auto replacement = UseState(TextEditingValue{});
  auto field = UseViewHandle();
  Lifecycle([field] { field.RequestFocus(); });
  const auto next = [w] {
    if (!w.Active()->editor.FindNextSearchMatch()) w.toast.Show("未找到匹配项");
  };
  const auto replace = [w, query, replacement] {
    if (query->text.empty() || query->composition || replacement->composition) return;
    const auto result = w.Active()->editor.GetSearchState();
    if (!result || !result->match_count || result->pattern != query->text) {
      w.toast.Show("未找到匹配项");
      return;
    }
    if (w.Active()->editor.ReplaceAllSearchMatches(replacement->text)) {
      w.toast.Show("已替换 " + std::to_string(result->match_count) + " 处");
    }
  };
  auto input = TextField(query).Placeholder("查找").OnChanged([w, query](const TextEditingValue& value) {
      query = value;
      if (value.composition) return;
      if (value.text.empty()) w.Active()->editor.ClearSearch();
      else w.Active()->editor.Search({.pattern = value.text});
    }).OnSubmitted(next).With(field, Grow());
  auto replace_input = TextField(replacement).Placeholder("替换为").OnChanged([replacement](const TextEditingValue& value) {
      replacement = value;
    }).With(Grow());
#ifdef PLUMA_MOBILE
  return Column {
    Row {std::move(input), Button("下一处").OnClick(next).With(ink::Outlined{})},
    Row {std::move(replace_input), Button("全部替换").OnClick(replace)},
  }.With(Spacing(4), CrossAlign(CrossAxisAlignment::Stretch));
#else
  return Row {
    std::move(input), Button("下一处").OnClick(next).With(ink::Outlined{}),
    std::move(replace_input),
    Button("全部替换").OnClick(replace),
    Button("关闭").OnClick([w] {
      w.Active()->editor.ClearSearch();
      w.searching = false;
      w.Active()->Focus();
    }).With(ink::Outlined{}),
  }.With(Spacing(10), CrossAlign(CrossAxisAlignment::Center), Padding(EdgeInsets::Symmetric(0, 10)));
#endif
}

[[huxerui::composable]]
View EditorPage(Book::Ptr tab, bool selected, bool searching, bool wrap, float font_size) {
  const auto& theme = UseTheme();
  const auto& c = theme.colors;
  auto focus = UseViewHandle();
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
      .On<ce::EditorEvents::TextChanged>([tab](const ce::TextChangedEvent&) {
        ++tab->revision;
        tab->dirty = true;
      })
      .On<ce::EditorEvents::CursorChanged>([tab](const ce::CursorChangedEvent& event) {
        tab->caret = event.cursor_position;
      })
      .With(Padding(EdgeInsets::Symmetric(0, 16)));
}

[[huxerui::composable]]
View Notebook(State<bool> dark) {
  const auto& theme = UseTheme();
  const auto& c = theme.colors;
  const auto app = UseApplication();
  const auto window = UseWindow();
  auto wrap = UseState(true);
  auto font_size = UseState(18.0F);
  const auto inbox = UseService<Session>();
  const auto book = inbox->book;
  Workspace w{book, UseState(false), UseState(false), UseState(false),
              UseTaskScope(), UseService<FilePicker>(), app.Directories().temporary_directory,
              UseDialog(), UseToast()};
  const auto active = w.Active();
  const auto title = (active->dirty ? "● " : "") + active->file->name + " — Pluma";
  Lifecycle([window, title] { window.SetTitle(title); }, title);
  Lifecycle([window] { pluma::SetWindowIcon(window); });
  Lifecycle([w, inbox, window] {
    if (inbox->files.empty() || w.busy || w.confirming) return;
    window.Activate();
    inbox->pending = 0;
    w.Open(std::exchange(inbox->files, {}));
  }, inbox->pending.Get(), w.busy.Get(), w.confirming.Get());

  const auto fresh = [w] { w.New(); };
  const auto find = [w] {
    if (w.confirming) return;
    if (w.searching) w.DismissSearch();
    else w.searching = true;
  };
  const auto help = [w] {
#ifdef __APPLE__
    const std::string mod = "⌘";
#else
    const std::string mod = "Ctrl + ";
#endif
    w.dialog.Show("键盘快捷键",
        mod + "N / T   新建标签页        " + mod + "W   关闭标签页\n" +
        "Ctrl + Tab / Ctrl + Shift + Tab   切换标签页\n" +
        mod + "1–8   跳转标签页        " + mod + "9   最后一个\n" +
        mod + "O   打开文件        " + mod + "S   保存\n" +
        mod + "Shift + S   另存为\n" +
        mod + "F / H   查找和替换        Esc   收起\n" +
        mod + "+ / −   调整字号        " + mod + "0   重置字号", "知道了");
  };
  window.OnCloseRequest([w, window] {
    if (w.confirming || w.busy) return true;
    const auto& pages = w.book->pages;
    auto count = std::count_if(pages.begin(), pages.end(), [](const auto& page) { return page->dirty.Get(); });
    if (!count) return false;
    w.Confirm("有 " + std::to_string(count) + " 个标签页尚未保存。关闭窗口会放弃全部更改。", [w, window] {
      for (const auto& page : w.book->pages) page->dirty = false;
      window.Close();
    });
    return true;
  });
#ifdef __APPLE__
  KeyModifiers command{.meta = true};
#else
  KeyModifiers command{.control = true};
#endif
  const auto bind = [window, w](Key key, KeyModifiers mods, std::function<void()> action) {
    window.OnShortcut(key, mods, [w, action] {
      if (!w.confirming) action();
      return true;
    });
  };
  bind(Key::N, command, fresh);
  bind(Key::T, command, fresh);
  bind(Key::W, command, [w] { w.Close(); });
  bind(Key::O, command, [w] { w.Open(); });
  bind(Key::S, command, [w] { w.Save(false); });
  bind(Key::F, command, find);
  bind(Key::H, command, [w] { w.searching = true; });
  bind(Key::F1, {}, help);
  bind(Key::Tab, {.control = true}, [w] { w.Cycle(false); });
  bind(Key::Tab, {.shift = true, .control = true}, [w] { w.Cycle(true); });
  for (int i = 0; i < 9; ++i) {
    bind(static_cast<Key>(static_cast<int>(Key::Digit1) + i), command, [w, i] {
      w.Select(i == 8 ? w.book->pages.size() - 1 : static_cast<std::size_t>(i));
    });
  }
  auto larger = [font_size] { font_size = std::min(36.0F, font_size.Get() + 1); };
  bind(Key::Equal, command, larger);
  bind(Key::Minus, command, [font_size] { font_size = std::max(12.0F, font_size.Get() - 1); });
  bind(Key::Digit0, command, [font_size] { font_size = 18.0F; });
  command.shift = true;
  bind(Key::Equal, command, larger);
  bind(Key::S, command, [w] { w.Save(true); });
  window.OnShortcut(Key::Escape, {}, [find, w] {
    if (!w.searching || w.confirming) return false;
    find();
    return true;
  });
  const auto center = CrossAlign(CrossAxisAlignment::Center);
  const bool compact = window.ClientSize().width < 920.0F;
  const auto menu = UseMenu();
  const auto menu_target = UseViewHandle();
  const auto quiet = [&theme](const char* label, std::function<void()> action) {
    return Button(label).OnClick(std::move(action))
        .With(Background(Color::Transparent()), Foreground(theme.colors.primary), theme.interactions.indication);
  };
#ifdef PLUMA_MOBILE
  const auto mobile_menu = [menu, menu_target, fresh, w, wrap, dark, larger, font_size, help] {
    menu.Show(menu_target, {
        MenuItem("新建标签页", fresh),
        MenuItem("另存为", [w] { w.Save(true); }),
        MenuItem("关闭当前页", [w] { w.Close(); }),
        MenuItem(wrap ? "关闭换行" : "自动换行", [wrap] { wrap = !wrap; }),
        MenuItem(dark ? "浅色" : "深色", [dark] { dark = !dark; }),
        MenuItem("放大字号", larger),
        MenuItem("缩小字号", [font_size] { font_size = std::max(12.0F, font_size.Get() - 1); }),
        MenuItem("快捷键", help),
    });
  };
  auto header = Row {
    quiet("菜单", mobile_menu).With(menu_target),
    quiet("打开", [w] { w.Open(); }),
    quiet(w.searching ? "收起" : "查找", find),
    Button("保存").OnClick([w] { w.Save(false); }).With(Enabled(!w.busy)),
  }.With(center, Padding(EdgeInsets::Symmetric(4, 4)));
#else
  const auto file_menu = [menu, menu_target, fresh, w] {
    menu.Show(menu_target, {
        MenuItem("新建", fresh),
        MenuItem("打开", [w] { w.Open(); }),
        MenuItem("另存为", [w] { w.Save(true); }),
    });
  };
  auto header = WindowTitleBar {
    Brand(theme),
    Text((active->dirty ? "●  " : "") + active->file->name)
        .Style({Font::System(14), active->dirty ? c.secondary : c.on_surface_variant})
        .LineLimit(1).Overflow(TextOverflow::MiddleEllipsis)
        .With(Grow(), Padding(EdgeInsets::Symmetric(14, 0))),
    compact ? View(quiet("文件", file_menu).With(menu_target)) : View(Row {
      quiet("新建", fresh),
      quiet("打开", [w] { w.Open(); }),
      quiet("另存为", [w] { w.Save(true); }),
    }.With(Spacing(4), center)),
    quiet("查找", find),
    Button("保存").OnClick([w] { w.Save(false); }).With(Enabled(!w.busy)),
  }.With(center, Spacing(4), Padding(EdgeInsets::Symmetric(20, 0)), Background(c.background));
#endif

  std::vector<StringVariant> labels;
  std::vector<View> pages;
  for (const auto& tab : book->pages) {
    labels.emplace_back((tab->dirty ? "●  " : "") + tab->file->name);
    pages.push_back(EditorPage(tab, tab == active, w.searching, wrap, font_size).Key(tab->id));
  }
  auto strip = Row {
    Tabs(std::move(labels), book->active).OnChanged([w](std::size_t index) { w.Select(index); }).With(Grow()),
#ifdef PLUMA_MOBILE
    quiet("＋", fresh).With(Tooltip("新建标签页")),
#else
    quiet("＋ 新建", fresh).With(Tooltip("新建标签页")),
    quiet("× 关闭", [w] { w.Close(); }).With(Tooltip("关闭当前标签页")),
    quiet("快捷键", help).With(Tooltip("F1")),
#endif
  }.With(center);
  const auto position = "第 " + std::to_string(active->caret->line + 1) + " 行   第 " +
                        std::to_string(active->caret->column + 1) + " 列";
  auto footer = Row {
    Text(position).Style({Font::System(13), c.on_surface_variant}),
    Text(active->file->has_bom ? "UTF-8 BOM" : "UTF-8").Style({Font::System(13), c.on_surface_variant}),
    Text(w.busy ? "处理中" : active->dirty ? "未保存" : "").Style({Font::System(13), c.secondary}),
#ifndef PLUMA_MOBILE
    Spacer().With(Grow()),
    ink::BrushSwitch("自动换行", wrap).OnChanged([wrap](bool value) { wrap = value; }),
    SpinBox(font_size.Get()).Range(12, 36).Step(1).Decimals(0).Suffix(" px")
        .OnChanged([font_size](double size) { font_size = static_cast<float>(size); })
        .With(Frame{.width = 126.0F}),
    SegmentedButton({"浅色", "深色"}, dark ? 1 : 0)
        .OnChanged([dark](std::size_t index) { dark = index == 1; }),
#endif
  }.With(center, Spacing(18), Padding(EdgeInsets::Symmetric(0, 10)));
  auto body = Column {
    Divider(), std::move(strip),
    w.searching ? SearchPanel(w) : View(Row{}),
    IndexedPages(std::move(pages), book->active).With(Grow()), Divider(), std::move(footer),
  }.With(Grow(), CrossAlign(CrossAxisAlignment::Stretch), Padding(EdgeInsets::Symmetric(compact ? 8 : 24, 0)));
  return Column {std::move(header), std::move(body)}
      .With(CrossAlign(CrossAxisAlignment::Stretch), Background(c.background));
}

void InstallActivationHandler(ApplicationContext& context) {
  const auto inbox = std::make_shared<Session>();
  context.Provide(inbox);
  const auto app = UseApplication();
  if (const auto& startup = app.StartupActivation()) inbox->Receive(*startup);
  context.OnActivation([inbox](ApplicationActivation activation) { inbox->Receive(activation); });
}

View App() {
  auto dark = UseState(UseSystemThemeBrightness() == ThemeBrightness::Dark);
  return ink::InkTheme(Notebook(dark), dark ? ThemeBrightness::Dark : ThemeBrightness::Light);
}

} // namespace

const Application application{
    App,
    {.window = window_options, .show_debug_overlay = false,
#ifndef PLUMA_MOBILE
     .single_instance = true,
#endif
     .application_hooks = {InstallActivationHandler}}
};
