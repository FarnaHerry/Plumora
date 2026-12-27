#include "ui/components.h"
#include "brand.h"

#ifndef PLUMORA_MOBILE
namespace plumora::ui {

[[huxerui::composable]]
View TitleBar(Workspace w, Layout layout) {
  const auto& theme = UseTheme();
  const auto& c = theme.colors;
#ifdef PLUMORA_DEBUG_PREVIEW
  if (layout.Phone()) {
    // This row belongs to the desktop host. The mobile toolbar below is shared
    // with Android and iOS, including the file name and focus-mode controls.
    const auto size = w.window.ClientSize();
    auto dimensions = std::to_string(std::lround(size.width)) + " × " + std::to_string(std::lround(size.height));
    return WindowTitleBar {
      Text(dimensions).Style({Font::System(13), c.on_surface_variant}).LineLimit(1)
          .With(Grow(), WindowDragRegion{}),
      PreviewMenu(w),
    }.With(Spacing(6), Padding(EdgeInsets::Symmetric(10, 0)), Background(c.background));
  }
#endif
  if (auto tab = w.Active(); tab && w.focus_mode && !w.settings) {
    auto title = Text((tab->dirty ? "● " : "") + w.tr.Name(*tab))
        .Style({Font::System(14), c.on_surface_variant}).LineLimit(1).Overflow(TextOverflow::MiddleEllipsis)
        .With(Grow(), WindowDragRegion{});
    auto leave = Tool(plumora_ui::images::focus_exit, msg::leave_focus, [w] { w.FocusMode(); });
    return WindowTitleBar{std::move(title), std::move(leave)}
        .With(Padding(EdgeInsets::Symmetric(18, 0)), Background(c.background));
  }
  // The native controls reserve their own insets, including on macOS.
  return WindowTitleBar {
    plumora::Brand(theme),
    TabStrip(w).With(Grow()),
#ifdef PLUMORA_DEBUG_PREVIEW
    PreviewMenu(w),
#else
    Row{}.With(Frame{.width = 64.0F, .height = 44.0F}, WindowDragRegion{}),
#endif
  }.With(Spacing(10), Padding(EdgeInsets::Symmetric(12, 0)), Background(c.background));
}

} // namespace plumora::ui
#endif
