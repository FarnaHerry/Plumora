#include "window_frame.h"
#include <huxerui/linux/platform_registry.h>
#include <gtk/gtk.h>
#include <string>

#if defined(GDK_WINDOWING_X11) && defined(PLUMORA_XSHAPE)
#include <gdk/x11/gdkx.h>
#include <X11/extensions/shape.h>
#include <cmath>
#include <vector>

namespace {
// Transparent pixels are black on uncomposited X11. Shape the native window
// instead, using one span per curved scanline and one for the center.
void ShapeWindow(GdkSurface* surface) {
  G_GNUC_BEGIN_IGNORE_DEPRECATIONS
  auto* display = gdk_x11_display_get_xdisplay(gdk_surface_get_display(surface));
  const auto xid = gdk_x11_surface_get_xid(surface);
  G_GNUC_END_IGNORE_DEPRECATIONS
  const auto state = gdk_toplevel_get_state(GDK_TOPLEVEL(surface));
  if (state & (GDK_TOPLEVEL_STATE_FULLSCREEN | GDK_TOPLEVEL_STATE_MAXIMIZED | GDK_TOPLEVEL_STATE_TILED)) {
    XShapeCombineMask(display, xid, ShapeBounding, 0, 0, None, ShapeSet);
    return;
  }
  const int scale = gdk_surface_get_scale_factor(surface);
  const int radius = plumora::window_corner_radius * scale;
  const int width = gdk_surface_get_width(surface) * scale;
  const int height = gdk_surface_get_height(surface) * scale;
  if (width <= radius * 2 || height <= radius * 2) return;
  std::vector<XRectangle> spans;
  spans.reserve(2 * radius + 1);
  auto span = [&](int inset, int y, int rows) {
    spans.push_back({static_cast<short>(inset), static_cast<short>(y),
                     static_cast<unsigned short>(width - 2 * inset), static_cast<unsigned short>(rows)});
  };
  for (int y = 0; y < radius; ++y) {
    const double dy = radius - y - 0.5;
    const int inset = std::lround(radius - std::sqrt(radius * radius - dy * dy));
    span(inset, y, 1);
    span(inset, height - 1 - y, 1);
  }
  span(0, radius, height - 2 * radius);
  XShapeCombineRectangles(display, xid, ShapeBounding, 0, 0, spans.data(), static_cast<int>(spans.size()),
                          ShapeSet, Unsorted);
}

void AttachShape(GtkWidget* widget, gpointer) {
  auto* surface = gtk_native_get_surface(GTK_NATIVE(widget));
  if (!surface || !GDK_IS_X11_SURFACE(surface)) return;
  G_GNUC_BEGIN_IGNORE_DEPRECATIONS
  int event, error;
  if (!XShapeQueryExtension(gdk_x11_display_get_xdisplay(gtk_widget_get_display(widget)), &event, &error)) return;
  G_GNUC_END_IGNORE_DEPRECATIONS
  g_signal_connect(surface, "layout", G_CALLBACK(+[](GdkSurface* s, int, int, gpointer) { ShapeWindow(s); }), nullptr);
  g_signal_connect(surface, "notify::state", G_CALLBACK(+[](GdkSurface* s, GParamSpec*, gpointer) { ShapeWindow(s); }), nullptr);
  ShapeWindow(surface);
}
} // namespace
#endif

void plumora::SetWindowCorners(const huxerui::WindowHandle& window, bool rounded) {
  auto* native = huxerui::linux::GetPlatformWindow(window);
  if (!native) return;
  auto* widget = GTK_WIDGET(native);
  auto* display = gtk_widget_get_display(widget);
  if (!gdk_display_is_rgba(display) || !gdk_display_is_composited(display)) {
#if defined(GDK_WINDOWING_X11) && defined(PLUMORA_XSHAPE)
    if (!g_object_get_data(G_OBJECT(widget), "plumora-window-shape")) {
      g_object_set_data(G_OBJECT(widget), "plumora-window-shape", GINT_TO_POINTER(1));
      g_signal_connect_after(widget, "realize", G_CALLBACK(AttachShape), nullptr);
      if (gtk_widget_get_realized(widget)) AttachShape(widget, nullptr);
    }
#endif
    return;
  }
  if (!g_object_get_data(G_OBJECT(display), "plumora-window-style")) {
    auto* style = gtk_css_provider_new();
    // Breeze paints a GtkWindow shadow outside the rounded clip. On an
    // undecorated surface it is cut off at the rectangular buffer edges.
    const auto css = "window.plumora-rounded:not(.maximized):not(.fullscreen):not(.tiled) {"
                     " background: transparent; box-shadow: none;"
                     " border-radius: " + std::to_string(window_corner_radius) + "px; }";
    gtk_css_provider_load_from_string(style, css.c_str());
    gtk_style_context_add_provider_for_display(display, GTK_STYLE_PROVIDER(style), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_set_data_full(G_OBJECT(display), "plumora-window-style", style, g_object_unref);
  }
  gtk_widget_set_overflow(widget, GTK_OVERFLOW_HIDDEN);
  if (rounded) gtk_widget_add_css_class(widget, "plumora-rounded");
  else gtk_widget_remove_css_class(widget, "plumora-rounded");
}
