#include <huxerui/app.h>
#include "desktop.h"

#if defined(_WIN32)
#include <huxerui/windows/platform_registry.h>
#include "resource.h"
#elif defined(__linux__) && !defined(__ANDROID__)
#include <huxerui/linux/platform_registry.h>
#include <gtk/gtk.h>
#elif defined(__APPLE__)
#ifndef PLUMORA_MOBILE
#include <CoreGraphics/CoreGraphics.h>
#endif
#endif

#ifdef _WIN32
bool plumora::DragPointer(const huxerui::WindowHandle& window, huxerui::Point& point) {
  const auto hwnd = huxerui::windows::GetPlatformWindow(window);
  POINT pos;
  if (!hwnd || !GetCursorPos(&pos) || !ScreenToClient(hwnd, &pos)) return false;
  const auto dpi = GetDpiForWindow(hwnd);
  if (!dpi) return false;
  point = {pos.x * 96.0F / dpi, pos.y * 96.0F / dpi};
  return true;
}
#elif defined(__APPLE__) && !defined(PLUMORA_MOBILE)
bool plumora::DragPointer(const huxerui::WindowHandle& window, huxerui::Point& point) {
  const auto origin = window.Position();
  if (!origin) return false;
  const auto event = CGEventCreate(nullptr);
  if (!event) return false;
  const auto pos = CGEventGetLocation(event);
  CFRelease(event);
  point = {static_cast<float>(pos.x) - origin->x, static_cast<float>(pos.y) - origin->y};
  return true;
}
#endif

void plumora::SetWindowIcon(const huxerui::WindowHandle& window) {
#if defined(_WIN32)
  if (HWND hwnd = huxerui::windows::GetPlatformWindow(window)) {
    const auto set_icon = [hwnd](WPARAM kind, int size) {
      auto icon = LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDI_PLUMORA),
                             IMAGE_ICON, size, size, LR_SHARED);
      if (icon) SendMessageW(hwnd, WM_SETICON, kind, reinterpret_cast<LPARAM>(icon));
    };
    set_icon(ICON_BIG, GetSystemMetrics(SM_CXICON));
    set_icon(ICON_SMALL, GetSystemMetrics(SM_CXSMICON));
  }
#elif defined(__linux__) && !defined(__ANDROID__)
  if (auto* native = huxerui::linux::GetPlatformWindow(window)) {
    gtk_window_set_icon_name(native, "dev.farna.Plumora");
  }
#else
  // AppKit loads CFBundleIconFile from the application bundle.
  (void)window;
#endif
}

int main() {
#if defined(__linux__) && !defined(__ANDROID__)
  g_set_prgname("dev.farna.Plumora");
  g_set_application_name("Plumora");
#endif
  return huxerui::RunApplication();
}
