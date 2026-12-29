#include "window_frame.h"
#include <huxerui/windows/platform_registry.h>

void plumora::SetWindowCorners(const huxerui::WindowHandle& window, bool rounded) {
  const HWND hwnd = huxerui::windows::GetPlatformWindow(window);
  if (!hwnd || IsIconic(hwnd)) return;
  if (!rounded || IsZoomed(hwnd)) {
    SetWindowRgn(hwnd, nullptr, TRUE);
    return;
  }
  RECT bounds{};
  if (!GetWindowRect(hwnd, &bounds)) return;
  const int diameter = MulDiv(2 * window_corner_radius, GetDpiForWindow(hwnd), 96);
  // GDI excludes the lower and right edges. Keep the last row and column.
  const auto region = CreateRoundRectRgn(0, 0, bounds.right - bounds.left + 1,
                                       bounds.bottom - bounds.top + 1, diameter, diameter);
  // On success the window manager owns the region.
  if (region && !SetWindowRgn(hwnd, region, TRUE)) DeleteObject(region);
}
