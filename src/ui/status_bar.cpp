#include "ui/components.h"

namespace plumora::ui {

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
  if (layout.ShowEncoding()) info(std::string(plumora::EncodingName(tab->file->encoding)));
  return Row(std::move(items)).With(Frame{.height = 28.0F}, CrossAlign(CrossAxisAlignment::Center),
      Spacing(width < 600 ? 7 : 14), Padding(EdgeInsets::Symmetric(width < 600 ? 8 : 18, 0)),
      Border::Top(Separator(c.on_surface)), Background(c.background));
}

} // namespace plumora::ui
