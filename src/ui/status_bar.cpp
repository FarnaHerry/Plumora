#include "ui/components.h"

namespace plumora::ui {

[[huxerui::composable]]
View StatusMenu(Workspace w, Book::Ptr tab, std::string label, StringResource hint,
                std::function<std::vector<MenuEntry>()> entries) {
  const auto& c = UseTheme().colors;
  const auto anchor = UseViewHandle();
  const auto menu = UseMenu();
  const auto show = [w, tab, anchor, menu, entries = std::move(entries)] {
    if (w.Active() != tab || w.busy || w.confirming) return;
    menu.Show(anchor, entries(), {.placement = {AnchorSide::Above, AnchorAlignment::End},
                                  .max_height = std::max(120.0F, w.window.ClientSize().height - 48.0F)});
  };
  return Text(label).Style({Font::System(13), c.on_surface_variant}).LineLimit(1)
      .With(anchor, Focusable{}, PreventFocusChange{}, PointerCursor(PointerCursorKind::Hand),
            Enabled(!w.busy && !w.confirming), Tooltip(hint),
            Padding(EdgeInsets::Symmetric(4, 4)), CornerRadius(tool_radius),
            Semantics{.role = SemanticRole::Button, .label = hint, .value = label},
            Indication{.hover = IndicationLayer{.fill = c.surface_container_high,
                                               .placement = IndicationPlacement::BehindContent}})
      .OnClick(show);
}

[[huxerui::composable]]
View ZoomDialog(DialogContext context, Workspace w, Book::Ptr tab) {
  const auto& c = UseTheme().colors;
  auto initial = TextEditingValue::FromText(std::to_string(ZoomPercent(tab->scale.Get())));
  initial.selection.anchor = 0;
  const auto input = UseState(std::move(initial));
  const auto invalid = UseState(false);
  const auto field = UseViewHandle();
  const auto dismiss = [context, flag = w.confirming] {
    if (!context.Dismiss()) return false;
    flag = false;
    return true;
  };
  const auto apply = [dismiss, w, tab, input, invalid, field] {
    if (input->composition || w.Active() != tab) return;
    const auto percent = ParseZoom(input->text);
    if (!percent) {
      invalid = true;
      field.RequestFocus();
      return;
    }
    // Let the text field finish its submit event before removing its input session.
    w.tasks.Post([dismiss, tab, percent = *percent] {
      if (dismiss()) tab->SetZoom(percent);
    });
  };
  return Column {
    Text(msg::choose_zoom).Style({Font::System(19), c.on_surface}),
    TextField(input).Label(w.tr(msg::zoom_percent, min_zoom, max_zoom))
        .InputConfiguration({.type = TextInputType::Number, .action = TextInputAction::Done})
        .Validation(invalid ? ValidationResult::Invalid(w.tr(msg::zoom_error, min_zoom, max_zoom))
                            : ValidationResult::None())
        .OnChanged([input, invalid](const TextEditingValue& value) {
          if (input->text != value.text) invalid = false;
          input = value;
        }).OnSubmitted(apply).With(field),
    Row {
      Row{}.With(Grow()),
      Button(msg::cancel_zoom).OnClick([dismiss] { dismiss(); }).With(ink::Outlined{}),
      Button(msg::apply_zoom).OnClick(apply),
    }.With(Spacing(10)),
  }.With(CrossAlign(CrossAxisAlignment::Stretch), Spacing(16), Padding(20),
         Frame{.width = std::min(340.0F, UseWindow().ClientSize().width - 32.0F)},
         Background(c.surface_container), CornerRadius(16));
}

[[huxerui::composable]]
View ZoomButton(Workspace w, Book::Ptr tab) {
  const auto label = std::to_string(ZoomPercent(tab->scale.Get())) + "%";
  return StatusMenu(w, tab, label, msg::choose_zoom, [w, tab] {
    const auto current = ZoomPercent(tab->scale.Get());
    std::vector<MenuEntry> items{
        CheckColumnItem(msg::custom_zoom, [w, tab] {
          if (w.Active() != tab || w.busy || w.confirming) return;
          w.confirming = true;
          auto id = std::make_shared<LayerId>();
          *id = w.dialog.Show([w, tab](DialogContext context) { return ZoomDialog(context, w, tab); },
              DialogOptions{.on_dismiss_request = [dialog = w.dialog, id, flag = w.confirming] {
                if (dialog.Dismiss(*id)) flag = false;
              }});
        }), MenuSection{}};
    for (auto percent : zoom_presets) {
      items.emplace_back(CheckColumnItem(std::to_string(percent) + "%", [w, tab, percent] {
        if (w.Active() != tab || w.busy || w.confirming) return;
        tab->SetZoom(percent);
      }, current == percent));
    }
    return items;
  });
}

[[huxerui::composable]]
View EndingButton(Workspace w, Book::Ptr tab) {
  const auto label = EndingLabel(w.tr, ResolveEnding(tab->Ending()));
  return StatusMenu(w, tab, label, msg::choose_ending, [w, tab] {
    std::vector<MenuEntry> items;
    for (auto ending : line_endings) {
      if (ending == LineEnding::Platform) items.emplace_back(MenuSection{});
      items.emplace_back(CheckColumnItem(EndingLabel(w.tr, ending), [w, tab, ending] {
        if (w.Active() == tab && !w.busy && !w.confirming) tab->SetEnding(ending);
      }, tab->Ending() == ending));
    }
    return items;
  });
}

[[huxerui::composable]]
View EncodingButton(Workspace w, Book::Ptr tab) {
  const auto label = std::string(EncodingName(tab->file->encoding));
  return StatusMenu(w, tab, label, msg::choose_encoding, [w, tab] {
    const auto& info = tab->file.Get();
    const auto reopen = [w, tab](std::optional<Encoding> encoding) {
      if (w.Active() == tab) w.Reopen(encoding);
    };
    std::vector<MenuEntry> read{
        CheckColumnItem(msg::detect_encoding, [reopen] { reopen({}); }), MenuSection{}};
    auto choices = ReadEncodingItems(reopen, info.encoding);
    read.insert(read.end(), choices.begin(), choices.end());
    std::vector<MenuEntry> write;
    for (auto encoding : writable_encodings) {
      if (encoding == Encoding::Utf16LEBom || encoding == Encoding::Utf32LEBom)
        write.emplace_back(MenuSection{});
      write.emplace_back(CheckColumnItem(std::string(EncodingName(encoding)), [w, tab, encoding] {
        if (w.Active() == tab) w.Save({.encoding = encoding});
      }, info.encoding == encoding));
    }
    return std::vector<MenuEntry>{
      MenuItem(msg::reopen_encoding, std::move(read)).Enabled(info.target || info.local),
      MenuItem(msg::save_encoding, std::move(write)),
    };
  });
}

[[huxerui::composable]]
View StatusBar(Workspace w, Options options, Layout layout) {
  const auto& c = UseTheme().colors;
  const auto width = layout.width;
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
  items.push_back(label(w.tr(msg::position, tab->caret->line + 1, tab->caret->column + 1), c.on_surface_variant)
      .With(Tooltip(msg::go_to_line), PointerCursor(PointerCursorKind::Hand))
      .OnClick([w] { w.Show(Panel::Line); }));
  items.push_back(Rule(c.outline, 13));
  items.push_back(label(selected ? w.tr(msg::selection_count, selected, count)
      : count == 1 ? w.tr(msg::one_character) : w.tr(msg::characters, count), c.on_surface_variant).With(Grow()));
  if (w.busy || (tab->dirty && layout.ShowUnsavedLabel()))
    items.push_back(label(w.tr(w.busy ? msg::busy : msg::unsaved), c.secondary));
  if (layout.ShowMode()) {
    items.push_back(Rule(c.outline, 13));
    items.push_back(label(w.tr(options.values->wysiwyg ? msg::md_live : msg::md_source), c.on_surface_variant)
        .With(Tooltip(msg::md_toggle), PointerCursor(PointerCursorKind::Hand), PreventFocusChange{})
        .OnClick([options] { options.Set(&Preferences::wysiwyg, !options.values->wysiwyg); }));
  }
  if (layout.ShowZoom()) {
    items.push_back(Rule(c.outline, 13));
    items.push_back(ZoomButton(w, tab));
  }
  if (layout.ShowEndings()) {
    items.push_back(Rule(c.outline, 13));
    items.push_back(EndingButton(w, tab));
  }
  if (layout.ShowEncoding()) {
    items.push_back(Rule(c.outline, 13));
    auto style = UseEnvironment<MenuStyle>();
    style.maximum_height = std::max(120.0F, w.window.ClientSize().height - 48.0F);
    items.push_back(Theme(ThemeDefinition{}.Set(std::move(style)), EncodingButton(w, tab)));
  }
  return Row(std::move(items)).With(Frame{.height = 28.0F}, CrossAlign(CrossAxisAlignment::Center),
      Spacing(width < 600 ? 7 : 14), Padding(EdgeInsets::Symmetric(width < 600 ? 8 : 18, 0)),
      Border::Top(Separator(c.on_surface)), Background(c.background));
}

} // namespace plumora::ui
