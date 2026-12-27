#pragma once

#include <huxerui/huxerui.h>

namespace plumora::ui {
inline constexpr float tool_radius = 8;
inline constexpr float tab_radius = 8;

inline huxerui::Color Separator(huxerui::Color foreground) {
  foreground.alpha *= 0.10F;
  return foreground;
}
} // namespace plumora::ui
