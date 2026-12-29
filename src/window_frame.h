#pragma once

#include <huxerui/window.h>

namespace plumora {

inline constexpr int window_corner_radius = 12;

// Apply the shape to the native window, including the title bar and overlays.
void SetWindowCorners(const huxerui::WindowHandle& window, bool rounded);

inline void UseWindowCorners(const huxerui::WindowHandle& window) {
  const bool rounded = !window.IsMaximized() && !window.IsFullscreen();
  auto apply = [window, rounded] { SetWindowCorners(window, rounded); };
#ifdef _WIN32
  // Win32 regions use physical pixels and don't follow the window on resize.
  huxerui::Lifecycle(apply, rounded, window.ClientSize(), window.CurrentDisplay(), window.IsMinimized());
#else
  huxerui::Lifecycle(apply, rounded);
#endif
}

} // namespace plumora
