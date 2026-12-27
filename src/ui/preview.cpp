#include "ui/components.h"

#ifdef PLUMORA_DEBUG_PREVIEW
namespace plumora::ui {
namespace {
constexpr Size desktop{1040, 680}, phone{390, 844}, tablet{768, 1024};

void SetPreview(const Workspace& w, Preview mode, std::optional<Size> size = {}) {
  if (w.session->drag || w.confirming) return;
  const auto window = w.window;
  const auto minimum = mode == Preview::Desktop ? Layout::desktop_min : Layout::phone_min;
  window.SetMinimumSize(Size{minimum, Layout::min_height});
  w.preview = mode;
  if (size) {
    if (window.IsFullscreen()) window.SetFullscreen(false);
    if (window.IsMaximized()) window.Restore();
    window.SetClientSize(*size);
  }
}
} // namespace

void BindPreviewShortcuts(const Workspace& w, const Options& options) {
  const auto bind = [&](Key key, Preview mode, Size size) {
    const auto modifiers = ShortcutMap::shifted;
    // User-defined bindings and shortcut recording take precedence.
    if (options.values->shortcuts.Find({key, modifiers}) != Cmd::Count) return;
    w.window.OnShortcut(key, modifiers, [w, mode, size] {
      if (w.recording.Get() != Cmd::Count) return false;
      SetPreview(w, mode, size);
      return true;
    });
  };
  bind(Key::Digit1, Preview::Automatic, desktop);
  bind(Key::Digit2, Preview::Automatic, phone);
  bind(Key::Digit3, Preview::Mobile, tablet);
}

[[huxerui::composable]]
View PreviewMenu(Workspace w) {
  auto menu = UseMenu();
  auto anchor = UseViewHandle();
  const auto show = [w, menu, anchor] {
    auto mode = [w](StringResource label, Preview value) {
      return CheckColumnItem(label, [w, value] { SetPreview(w, value); }, w.preview.Get() == value);
    };
    auto preset = [w](StringVariant label, Size size, Preview value = Preview::Automatic) {
      return CheckColumnItem(label, [w, size, value] { SetPreview(w, value, size); });
    };
    menu.Show(anchor, {
      mode(msg::preview_auto, Preview::Automatic),
      mode(msg::preview_desktop, Preview::Desktop),
      mode(msg::preview_mobile, Preview::Mobile),
      MenuSection{},
      preset("360 × 800", {360, 800}),
      preset("390 × 844", phone),
      preset("430 × 932", {430, 932}),
      preset("768 × 1024", tablet, Preview::Mobile),
      MenuSection{},
      preset(msg::preview_reset, desktop),
    });
  };
  return Text(w.tr(msg::developer)).Style({Font::System(14), UseTheme().colors.on_surface_variant})
      .With(anchor, Focusable{}, PointerCursor(PointerCursorKind::Hand), Padding(EdgeInsets::Symmetric(9, 7)),
            CornerRadius(tool_radius), Semantics{.role = SemanticRole::Button, .label = msg::developer},
            Indication{.hover = IndicationLayer{.fill = UseTheme().colors.surface_container_high,
                                               .placement = IndicationPlacement::BehindContent}})
      .OnClick(show);
}

} // namespace plumora::ui
#endif
