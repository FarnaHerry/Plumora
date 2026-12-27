#include <huxerui/app.h>
#include "desktop.h"
#include <algorithm>

#if defined(_WIN32)
#include <huxerui/windows/platform_registry.h>
#include <dwrite.h>
#include <wrl/client.h>
#include "resource.h"
#elif defined(__linux__) && !defined(__ANDROID__)
#include <huxerui/linux/platform_registry.h>
#include <gtk/gtk.h>
#include <pango/pangocairo.h>
#ifdef GDK_WINDOWING_WAYLAND
#include <gdk/wayland/gdkwayland.h>
#endif

bool plumora::IsWayland() {
#ifdef GDK_WINDOWING_WAYLAND
  return GDK_IS_WAYLAND_DISPLAY(gdk_display_get_default());
#else
  return false;
#endif
}
#elif defined(__APPLE__)
#include <CoreText/CoreText.h>
#ifndef PLUMORA_MOBILE
#include <CoreGraphics/CoreGraphics.h>
#endif
#endif

#if !defined(PLUMORA_MOBILE) && !defined(__APPLE__)
bool plumora::ReduceMotion() {
#ifdef _WIN32
  BOOL enabled = TRUE;
  return SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &enabled, 0) && !enabled;
#elif defined(__linux__)
  gboolean enabled = TRUE;
  if (auto* settings = gtk_settings_get_default())
    g_object_get(settings, "gtk-enable-animations", &enabled, nullptr);
  return !enabled;
#else
  return false;
#endif
}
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

std::vector<std::string> plumora::FontFamilies() {
  std::vector<std::string> names;
#if defined(_WIN32)
  // Match the renderer's DirectWrite family names. GDI also returns face
  // names (e.g. individual weights) that resolve to a fallback family.
  using Microsoft::WRL::ComPtr;
  ComPtr<IDWriteFactory> factory;
  ComPtr<IDWriteFontCollection> collection;
  if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                 reinterpret_cast<IUnknown**>(factory.GetAddressOf()))) ||
      FAILED(factory->GetSystemFontCollection(collection.GetAddressOf()))) return names;
  wchar_t locale[LOCALE_NAME_MAX_LENGTH]{};
  GetUserDefaultLocaleName(locale, LOCALE_NAME_MAX_LENGTH);
  for (UINT32 i = 0; i < collection->GetFontFamilyCount(); ++i) {
    ComPtr<IDWriteFontFamily> family;
    ComPtr<IDWriteLocalizedStrings> labels;
    if (FAILED(collection->GetFontFamily(i, family.GetAddressOf())) ||
        FAILED(family->GetFamilyNames(labels.GetAddressOf()))) continue;
    UINT32 index = 0;
    BOOL found = false;
    if (FAILED(labels->FindLocaleName(locale, &index, &found)) || !found) index = 0;
    wchar_t wide[256];
    char name[1024];
    if (SUCCEEDED(labels->GetString(index, wide, 256)) &&
        WideCharToMultiByte(CP_UTF8, 0, wide, -1, name, sizeof(name), nullptr, nullptr) > 1)
      names.emplace_back(name);
  }
#elif defined(__APPLE__)
  if (auto families = CTFontManagerCopyAvailableFontFamilyNames()) {
    for (CFIndex i = 0; i < CFArrayGetCount(families); ++i) {
      auto family = static_cast<CFStringRef>(CFArrayGetValueAtIndex(families, i));
      char name[512];
      if (CFStringGetCString(family, name, sizeof(name), kCFStringEncodingUTF8) && name[0] != '.')
        names.emplace_back(name);
    }
    CFRelease(families);
  }
#elif defined(__ANDROID__)
  names = {"sans-serif", "sans-serif-condensed", "sans-serif-light", "sans-serif-medium", "serif"};
#elif defined(__linux__)
  PangoFontFamily** families = nullptr;
  int count = 0;
  pango_font_map_list_families(pango_cairo_font_map_get_default(), &families, &count);
  for (int i = 0; i < count; ++i) names.emplace_back(pango_font_family_get_name(families[i]));
  g_free(families);
#endif
  std::ranges::sort(names);
  names.erase(std::unique(names.begin(), names.end()), names.end());
  return names;
}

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
