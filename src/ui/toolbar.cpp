#include "ui/components.h"
#include "markdown.h"

namespace plumora::ui {

namespace md = plumora::markdown;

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
View MarkdownTools(Workspace w, Layout layout) {
  const bool compact = layout.CompactTools();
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
  if (layout.Phone()) {
    items.push_back(Tool(plumora_ui::images::md_format, msg::md_format, show)
        .With(anchor, PreventFocusChange{}));
  } else {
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
  }
  if (!compact) {
    for (const auto& action : markdown_actions) {
      items.push_back(Tool(action.icon, action.label, [w, value = action.style] { ApplyMarkdown(w, value); })
          .With(PreventFocusChange{}));
    }
  }
  return Row(std::move(items)).With(CrossAlign(CrossAxisAlignment::Center), Enabled(!w.settings && !w.confirming));
}

[[huxerui::composable]]
View Toolbar(Workspace w, Options options, Layout layout) {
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
    MenuItem(msg::open_encoding, ReadEncodingItems([w](Encoding encoding) { w.Open({}, encoding); }))
        .Enabled(!w.busy),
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
  if (layout.Phone()) buttons.minimum_interactive_size = 44;
  auto menu_style = UseEnvironment<MenuStyle>();
  menu_style.separator_mode = MenuSeparatorMode::BetweenSections;
  std::vector<View> items;
  const auto width = layout.width;
  const auto action = [&](ImageVariant icon, StringResource label, std::function<void()> click, bool enabled) {
    items.push_back(Tool(icon, label, std::move(click)).With(Enabled(enabled)));
  };
  if (layout.Phone()) {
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
    if (tab && !w.focus_mode) {
      if (layout.ShowHistoryTools()) {
        action(ink::icons::undo, msg::undo, undo, tab->can_undo);
        action(ink::icons::redo, msg::redo, redo, tab->can_redo);
      }
      if (layout.ShowOpen()) action(ink::icons::folder, msg::open_file, open, !w.busy);
      action(ink::icons::save, msg::save, save, !w.busy);
      if (layout.ShowSearch()) action(ink::icons::search, w.Searching() ? msg::hide : msg::find_replace, [w] {
        if (w.Searching()) w.DismissPanel();
        else w.Show(Panel::Replace);
      }, true);
      if (layout.ShowMarkdown()) items.push_back(MarkdownTools(w, layout));
      items.push_back(Tool(ink::icons::more, msg::more_tools, [menu, anchor, file, editing, view] {
        menu.Show(anchor, {file, editing, view});
      }).With(anchor));
    }
    menu_style.maximum_height = std::max(120.0F, window.ClientSize().height - 64.0F);
    return Theme(ThemeDefinition{}.Set(std::move(menu_style)).Set(std::move(buttons)),
        Row(std::move(items)).With(CrossAlign(CrossAxisAlignment::Center), Frame{.height = 48.0F},
            Padding(EdgeInsets::Symmetric(6, 0)), Background(c.background)));
  }
  items.push_back(MenuBar({std::move(file), std::move(editing), std::move(view)}));
#ifndef __APPLE__
  if (tab) items.push_back(Row{Rule(c.outline, 18)}.With(Padding(EdgeInsets::Symmetric(6, 0))));
#endif
  if (tab) {
    if (layout.ShowHistoryTools()) {
      action(ink::icons::undo, msg::undo, undo, tab->can_undo);
      action(ink::icons::redo, msg::redo, redo, tab->can_redo);
    }
    items.push_back(Row{Rule(c.outline, 18)}.With(Padding(EdgeInsets::Symmetric(6, 0))));
    if (layout.ShowOpen()) {
      action(ink::icons::folder, msg::open_file, open, !w.busy);
      action(ink::icons::save, msg::save, save, !w.busy);
    }
    action(ink::icons::search, w.Searching() ? msg::hide : msg::find_replace, [w] {
      if (w.Searching()) w.DismissPanel();
      else w.Show(Panel::Replace);
    }, true);
    items.push_back(Row{Rule(c.outline, 18)}.With(Padding(EdgeInsets::Symmetric(6, 0))));
    auto formatting = menu_style;
    formatting.maximum_height = std::max(120.0F, window.ClientSize().height - 104.0F);
    items.push_back(Theme(ThemeDefinition{}.Set(std::move(formatting)), MarkdownTools(w, layout)));
  }
  items.push_back(Spacer().With(Grow()));
  action(ink::icons::settings, msg::settings, settings, true);
  auto tools = Theme(ThemeDefinition{}.Set(std::move(menu_style)).Set(std::move(buttons)),
      Row(std::move(items)).With(CrossAlign(CrossAxisAlignment::Center),
          Padding(EdgeInsets::Symmetric(width < 400 ? 4 : 12, 0))));
  return IndexedPages({std::move(tools), Row{}}, w.focus_mode ? 1 : 0);
}

} // namespace plumora::ui
