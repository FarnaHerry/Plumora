#include "ui/components.h"

namespace plumora::ui {

[[huxerui::composable]]
View StartPage(Workspace w, Layout layout) {
  const auto& c = UseTheme().colors;
  const auto size = UseWindow().ClientSize();
  const bool narrow = layout.StackedStart();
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
  const auto& keys = w.session->preferences->shortcuts;
  const auto fresh = layout.Phone() ? std::string{} : keys[Cmd::New].Label();
  const auto open = layout.Phone() ? std::string{} : keys[Cmd::Open].Label();
  auto create = action(ink::icons::add, msg::start_new, fresh, [w] { w.New(); });
  auto browse = action(ink::icons::folder, msg::start_open, open, [w] { w.Open(); });
  const auto& recent = w.history->list->entries;
  std::vector<View> files;
#ifdef PLUMORA_MOBILE
  std::vector<View> drafts;
  if (!w.session->drafts->empty()) {
    drafts.push_back(Text(msg::older_drafts).Style({Font::System(17), c.primary}));
    for (const auto& draft : w.session->drafts.Get()) {
      const auto name = draft.meta.name.empty() ? w.tr(msg::untitled, draft.meta.id) : draft.meta.name;
      drafts.push_back(button(Row {
        icon(ink::icons::document, c.secondary, 21),
        Text(name).LineLimit(1).Overflow(TextOverflow::MiddleEllipsis).With(Grow()),
      }.With(center, Spacing(12), Frame{.min_height = 48.0F}, Padding(EdgeInsets::Symmetric(12, 6))),
          name, [w, id = draft.meta.id] { w.RecoverDraft(id); }));
    }
  }
#endif
  if (recent.empty()) {
    files.push_back(Text(msg::start_empty).Style({Font::System(14), c.on_surface_variant})
        .With(Padding(EdgeInsets::Symmetric(0, 12))));
  }
  for (const auto& entry : recent) {
    const auto name = entry.Name();
    files.push_back(button(Row {
      icon(ink::icons::document, c.on_surface_variant, 21),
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
#ifdef PLUMORA_MOBILE
    drafts.empty() ? View{} : View(Column(std::move(drafts)).With(stretch)),
#endif
    Row {
      Text(msg::start_recent).Style({Font::System(17), c.on_surface}).With(Grow()),
      recent.empty() ? View{} : button(Text(msg::clear_recent).Style({Font::System(14), c.secondary})
          .With(Padding(EdgeInsets::Symmetric(10, 9))), msg::clear_recent, [w] { w.ClearRecent(); }),
    }.With(center, Padding(EdgeInsets{.top = 8})),
    Column(std::move(files)).With(stretch, Spacing(2)),
  }.With(stretch, Spacing(14), Padding(EdgeInsets::Symmetric(inset, std::clamp(size.height * 0.08F, 16.0F, 64.0F)))));
}

} // namespace plumora::ui
