#include <huxerui/app.h>
#include "desktop.h"

#if defined(_WIN32)
#include <huxerui/windows/platform_registry.h>
#include "resource.h"
#elif defined(__linux__) && !defined(__ANDROID__)
#include <huxerui/linux/platform_registry.h>
#include <gtk/gtk.h>
#endif

void pluma::SetWindowIcon(const huxerui::WindowHandle& window) {
#if defined(_WIN32)
  if (HWND hwnd = huxerui::windows::GetPlatformWindow(window)) {
    const auto set_icon = [hwnd](WPARAM kind, int size) {
      auto icon = LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDI_PLUMA),
                             IMAGE_ICON, size, size, LR_SHARED);
      if (icon) SendMessageW(hwnd, WM_SETICON, kind, reinterpret_cast<LPARAM>(icon));
    };
    set_icon(ICON_BIG, GetSystemMetrics(SM_CXICON));
    set_icon(ICON_SMALL, GetSystemMetrics(SM_CXSMICON));
  }
#elif defined(__linux__) && !defined(__ANDROID__)
  if (auto* native = huxerui::linux::GetPlatformWindow(window)) {
    gtk_window_set_icon_name(native, "dev.farna.Pluma");
  }
#else
  // AppKit loads CFBundleIconFile from the application bundle.
  (void)window;
#endif
}

int main() {
#if defined(__linux__) && !defined(__ANDROID__)
  g_set_prgname("dev.farna.Pluma");
  g_set_application_name("Pluma");
#endif
  return huxerui::RunApplication();
}
