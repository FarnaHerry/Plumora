#pragma once

#include <huxerui/huxerui.h>

namespace plumora::ui {
inline constexpr float tool_radius = 8;
inline constexpr float tab_radius = 10;

// Blend to an opaque fill so the long-title fade ends on exactly the tab color.
inline huxerui::Color TabFill(const huxerui::ThemeSpec& theme, bool selected, bool hovered) {
  const auto& c = theme.colors;
  if (hovered) return c.surface_container_high;
  if (!selected) return huxerui::Color::Transparent();
  const float strength = theme.brightness == huxerui::ThemeBrightness::Dark ? 0.07F : 0.05F;
  const auto mix = [strength](float a, float b) { return a + strength * (b - a); };
  return {mix(c.background.red, c.on_surface.red), mix(c.background.green, c.on_surface.green),
          mix(c.background.blue, c.on_surface.blue), 1.0F};
}

inline huxerui::Color Separator(huxerui::Color foreground) {
  foreground.alpha *= 0.10F;
  return foreground;
}
} // namespace plumora::ui
