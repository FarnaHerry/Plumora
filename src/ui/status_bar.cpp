#include "ui/components.h"

namespace plumora::ui {

[[huxerui::composable]]
View EncodingButton(Workspace w, Book::Ptr tab) {
  const auto& c = UseTheme().colors;
  const auto anchor = UseViewHandle();
  const auto menu = UseMenu();
  const auto label = std::string(EncodingName(tab->file->encoding));
  const auto show = [w, tab, anchor, menu] {
    if (w.Active() != tab || w.busy || w.confirming) return;
    const auto& info = tab->file.Get();
    const auto reopen = [w, tab](std::optional<Encoding> encoding) {
      if (w.Active() == tab) w.Reopen(encoding);
    };
    std::vector<MenuEntry> read{
        CheckColumnItem(msg::detect_encoding, [reopen] { reopen({}); }), MenuSection{}};
    auto choices = ReadEncodingItems(reopen, info.encoding);
    read.insert(read.end(), choices.begin(), choices.end());
    std::vector<MenuEntry> write;
    for (auto encoding : {Encoding::Utf8, Encoding::Utf8Bom, Encoding::Gb18030,
                          Encoding::Utf16LEBom, Encoding::Utf16BEBom, Encoding::Utf16LE, Encoding::Utf16BE,
                          Encoding::Utf32LEBom, Encoding::Utf32BEBom, Encoding::Utf32LE, Encoding::Utf32BE}) {
      if (encoding == Encoding::Utf16LEBom || encoding == Encoding::Utf32LEBom)
        write.emplace_back(MenuSection{});
      write.emplace_back(CheckColumnItem(std::string(EncodingName(encoding)), [w, tab, encoding] {
        if (w.Active() == tab) w.Save({.encoding = encoding});
      }, info.encoding == encoding));
    }
    menu.Show(anchor, {
      MenuItem(msg::reopen_encoding, std::move(read)).Enabled(info.target || info.local),
      MenuItem(msg::save_encoding, std::move(write)),
    }, {.placement = {AnchorSide::Above, AnchorAlignment::End}});
  };
  return Text(label).Style({Font::System(13), c.on_surface_variant}).LineLimit(1)
      .With(anchor, Focusable{}, PreventFocusChange{}, PointerCursor(PointerCursorKind::Hand),
            Enabled(!w.busy && !w.confirming), Tooltip(msg::choose_encoding),
            Padding(EdgeInsets::Symmetric(4, 4)), CornerRadius(tool_radius),
            Semantics{.role = SemanticRole::Button, .label = msg::choose_encoding, .value = label},
            Indication{.hover = IndicationLayer{.fill = c.surface_container_high,
                                               .placement = IndicationPlacement::BehindContent}})
      .OnClick(show);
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
  if (layout.ShowMode()) {
    items.push_back(Rule(c.outline, 13));
    items.push_back(label(w.tr(options.values->wysiwyg ? msg::md_live : msg::md_source), c.on_surface_variant)
        .With(Tooltip(msg::md_toggle), PointerCursor(PointerCursorKind::Hand), PreventFocusChange{})
        .OnClick([options] { options.Set(&Preferences::wysiwyg, !options.values->wysiwyg); }));
  }
  if (layout.ShowZoom()) info(std::to_string(std::lround(tab->scale.Get() * 100)) + "%");
  if (layout.ShowEndings()) {
    using E = plumora::TextStats::Endings;
    switch (stats.LineEndings(breaks)) {
      case E::CRLF: info("CRLF"); break;
      case E::CR: info("CR"); break;
      case E::LF: info("LF"); break;
      case E::Mixed: info(w.tr(msg::mixed)); break;
      case E::None: break;
    }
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
