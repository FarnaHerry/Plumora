#include "ui/components.h"
#include "brand.h"

namespace plumora::ui {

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
           Indication{.hover = IndicationLayer{.fill = c.surface_container,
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

[[huxerui::composable]]
View SettingsPage(Workspace w, Options options, std::function<void()> help, Layout layout) {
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
  const auto row = [&c, center, layout](StringVariant label, View control) {
    if (layout.StackedSettings()) {
      return View(Column {
        Text(label).Style({Font::System(16), c.on_surface}), std::move(control),
      }.With(Spacing(5), Padding(EdgeInsets::Symmetric(0, 4))));
    }
    return View(Row {
      Text(label).Style({Font::System(16), c.on_surface}).With(Grow()),
      std::move(control),
    }.With(center, Frame{.min_height = 52.0F}));
  };
  using Item = SegmentedButtonItem;
  std::vector<Item> modes{
      Item::IconOnly(plumora_ui::images::system_theme, msg::system_mode),
      Item::IconOnly(ink::icons::sun, msg::light_mode),
      Item::IconOnly(ink::icons::moon, msg::dark_mode)};
  std::vector<StringVariant> languages{msg::system_mode, "简体中文", "English"};
  const auto indexOf = [](const auto& choices, auto value) {
    return static_cast<std::size_t>(std::find(choices.begin(), choices.end(), value) - choices.begin());
  };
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
      Text(msg::settings).Style({Font::System(layout.StackedSettings() ? 19 : 24), c.primary}).With(Grow()),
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
    Divider(), section(msg::new_documents),
    row(msg::default_encoding, Select(writable_encodings, indexOf(writable_encodings, selected.default_encoding),
            [](Encoding encoding) { return Text(std::string(EncodingName(encoding))).LineLimit(1); })
        .OnChanged([options](std::size_t index) {
          options.Set(&Preferences::default_encoding, writable_encodings[index]);
        }).With(Frame{.width = 224.0F}, Tooltip(msg::default_encoding))),
    row(msg::default_ending, Select(line_endings, indexOf(line_endings, selected.default_ending),
            [tr = w.tr](LineEnding ending) { return Text(EndingLabel(tr, ending)).LineLimit(1); })
        .OnChanged([options](std::size_t index) {
          options.Set(&Preferences::default_ending, line_endings[index]);
        }).With(Frame{.width = 224.0F}, Tooltip(msg::default_ending))),
    Divider(), section(msg::editing),
    ink::BrushSwitch(msg::wysiwyg, selected.wysiwyg).OnChanged([options](bool value) {
      options.Set(&Preferences::wysiwyg, value);
    }),
    row(msg::font_family, FontSetting(w, options)),
    Text(msg::font_sample).LineLimit(1).Overflow(TextOverflow::MiddleEllipsis)
        .Style({Font::FromFamily(EditorFont(selected.font_family), static_cast<float>(selected.font_size)), c.on_surface})
        .With(Padding(12), Background(c.background), CornerRadius(8)),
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
#elif defined(PLUMORA_WINDOWS_STORE)
    Button(msg::store_updates).OnClick([w] {
      w.tasks.Launch([w]() -> Task<void> {
        if (!co_await w.app.OpenUriAsync(Uri("ms-windows-store://downloadsandupdates")))
          w.toast.Show(msg::store_open_error);
      });
    }).With(ink::Outlined{}),
#endif
  }.With(CrossAlign(CrossAxisAlignment::Stretch), Spacing(10), Padding(EdgeInsets::Symmetric(inset, 20))))
      .On<ViewEvents::BackRequested>(back);
}

} // namespace plumora::ui
