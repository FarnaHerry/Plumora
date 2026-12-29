#include "window_frame.h"
#include "desktop.h"
#include <huxerui/huxerui.h>
#include <huxerui/linux/platform_registry.h>
#include <gtk/gtk.h>
#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <string>
#include <unordered_map>
#include <utility>

#if defined(GDK_WINDOWING_WAYLAND) && defined(PLUMORA_WAYLAND)
#include <gdk/wayland/gdkwayland.h>
#include <wayland-client-core.h>
#include <wayland-client-protocol.h>
#endif

#if (defined(GDK_WINDOWING_WAYLAND) && defined(PLUMORA_WAYLAND)) || \
    (defined(GDK_WINDOWING_X11) && defined(PLUMORA_X11))
#include <dlfcn.h>
#endif

#if defined(GDK_WINDOWING_X11) && (defined(PLUMORA_XSHAPE) || defined(PLUMORA_X11))
#include <gdk/x11/gdkx.h>
#if defined(PLUMORA_X11)
#include <X11/Xlib.h>
#endif
#if defined(PLUMORA_XSHAPE)
#include <X11/extensions/shape.h>
#include <vector>
#endif
#ifdef None
#undef None
#endif
#ifdef Success
#undef Success
#endif
#ifdef Always
#undef Always
#endif
#endif

#if defined(GDK_WINDOWING_X11) && defined(PLUMORA_XSHAPE)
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
    XShapeCombineMask(display, xid, ShapeBounding, 0, 0, 0, ShapeSet);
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

#if defined(GDK_WINDOWING_WAYLAND) && defined(PLUMORA_WAYLAND)
namespace {
extern const wl_interface plumora_xdg_toplevel_drag_v1_interface;

const wl_interface* toplevel_drag_types[] = {
    &plumora_xdg_toplevel_drag_v1_interface,
    &wl_data_source_interface,
};

const wl_message toplevel_drag_manager_requests[] = {
    {"destroy", "", nullptr},
    {"get_xdg_toplevel_drag", "no", toplevel_drag_types},
};

const wl_interface plumora_xdg_toplevel_drag_manager_v1_interface = {
    "xdg_toplevel_drag_manager_v1", 1,
    2, toplevel_drag_manager_requests,
    0, nullptr,
};

const wl_interface* toplevel_attach_types[] = {nullptr, nullptr, nullptr};

const wl_message toplevel_drag_requests[] = {
    {"destroy", "", nullptr},
    {"attach", "oii", toplevel_attach_types},
};

const wl_interface plumora_xdg_toplevel_drag_v1_interface = {
    "xdg_toplevel_drag_v1", 1,
    2, toplevel_drag_requests,
    0, nullptr,
};

struct WaylandDragTracker {
  std::mutex mutex;
  std::unordered_map<wl_proxy*, wl_surface*> xdg_surface_to_wl;
  std::unordered_map<wl_surface*, wl_proxy*> wl_to_xdg_toplevel;
  wl_display* bound_display = nullptr;
  wl_proxy* manager = nullptr;
  bool manager_checked = false;
  bool armed = false;
  GtkWindow* armed_window = nullptr;
  GtkWindow* cursor_window = nullptr;
  wl_proxy* active_source = nullptr;
  wl_proxy* active_drag = nullptr;
  wl_proxy* attached_toplevel = nullptr;
  wl_surface* pending_surface = nullptr;
  std::int32_t pending_x = 0;
  std::int32_t pending_y = 0;
};

WaylandDragTracker& WaylandTracker() {
  static WaylandDragTracker tracker;
  return tracker;
}

bool IsTrackedInterface(const char* name) noexcept {
  if (!name) return false;
  if (name[0] == 'x') {
    return std::strcmp(name, "xdg_wm_base") == 0 ||
           std::strcmp(name, "xdg_surface") == 0 ||
           std::strcmp(name, "xdg_toplevel") == 0;
  }
  if (name[0] == 'w') {
    return std::strcmp(name, "wl_data_device") == 0 ||
           std::strcmp(name, "wl_data_source") == 0 ||
           std::strcmp(name, "wp_cursor_shape_device_v1") == 0;
  }
  return false;
}

void UnpackWaylandArgs(const char* signature, std::va_list ap, wl_argument (&args)[20]) noexcept {
  if (!signature) return;
  std::size_t index = 0;
  for (const char* p = signature; *p != '\0' && index < 20; ++p) {
    switch (*p) {
    case 'i':
    case 'f':
    case 'h':
      args[index++].i = va_arg(ap, std::int32_t);
      break;
    case 'u':
      args[index++].u = va_arg(ap, std::uint32_t);
      break;
    case 's':
      args[index++].s = va_arg(ap, const char*);
      break;
    case 'o':
    case 'n':
      args[index++].o = va_arg(ap, wl_object*);
      break;
    case 'a':
      args[index++].a = va_arg(ap, wl_array*);
      break;
    default:
      break;
    }
  }
}

void DestroyToplevelDragProxy(wl_proxy* drag_proxy) noexcept {
  if (!drag_proxy) return;
  wl_proxy_marshal_array_flags(drag_proxy, 0, nullptr, wl_proxy_get_version(drag_proxy),
                               WL_MARSHAL_FLAG_DESTROY, nullptr);
}

void AttachToplevelLocked(WaylandDragTracker& t, wl_proxy* toplevel, std::int32_t x, std::int32_t y) noexcept {
  if (!t.active_drag || !toplevel || t.attached_toplevel) return;
  wl_argument req[3]{};
  req[0].o = reinterpret_cast<wl_object*>(toplevel);
  req[1].i = x;
  req[2].i = y;
  wl_proxy_marshal_array_flags(t.active_drag, 1, nullptr, wl_proxy_get_version(t.active_drag), 0, req);
  t.attached_toplevel = toplevel;
  t.pending_surface = nullptr;
}

wl_proxy* EraseTrackedProxyLocked(WaylandDragTracker& t, wl_proxy* proxy, const char* cls) {
  wl_proxy* stale_drag = nullptr;
  if (std::strcmp(cls, "xdg_surface") == 0) {
    t.xdg_surface_to_wl.erase(proxy);
  } else if (std::strcmp(cls, "xdg_toplevel") == 0) {
    if (t.attached_toplevel == proxy) t.attached_toplevel = nullptr;
    for (auto it = t.wl_to_xdg_toplevel.begin(); it != t.wl_to_xdg_toplevel.end();) {
      if (it->second == proxy) it = t.wl_to_xdg_toplevel.erase(it);
      else ++it;
    }
  } else if (std::strcmp(cls, "wl_data_source") == 0 && t.active_source == proxy) {
    t.active_source = nullptr;
    t.cursor_window = nullptr;
    t.attached_toplevel = nullptr;
    t.pending_surface = nullptr;
    stale_drag = std::exchange(t.active_drag, nullptr);
  }
  return stale_drag;
}

void ClearWaylandWindowRefs(GtkWidget* widget, gpointer) {
  auto& t = WaylandTracker();
  std::lock_guard lock(t.mutex);
  if (reinterpret_cast<GtkWidget*>(t.armed_window) == widget) {
    t.armed = false;
    t.armed_window = nullptr;
  }
  if (reinterpret_cast<GtkWidget*>(t.cursor_window) == widget) {
    t.cursor_window = nullptr;
  }
}

wl_proxy* EnsureWaylandDragManager(wl_display* display) {
  if (!display) return nullptr;
  auto& t = WaylandTracker();
  {
    std::lock_guard lock(t.mutex);
    if (t.bound_display != display) {
      t.bound_display = display;
      t.manager = nullptr;
      t.manager_checked = false;
    }
    if (t.manager_checked) return t.manager;
    t.manager_checked = true;
  }
  wl_proxy* found = nullptr;
  static constexpr wl_registry_listener listener = {
      +[](void* data, wl_registry* registry, std::uint32_t name, const char* interface, std::uint32_t version) {
        auto*& out = *static_cast<wl_proxy**>(data);
        if (!out && std::strcmp(interface, "xdg_toplevel_drag_manager_v1") == 0 && version >= 1) {
          out = static_cast<wl_proxy*>(
              wl_registry_bind(registry, name, &plumora_xdg_toplevel_drag_manager_v1_interface, 1));
        }
      },
      +[](void*, wl_registry*, std::uint32_t) {},
  };
  if (wl_registry* registry = wl_display_get_registry(display)) {
    wl_registry_add_listener(registry, &listener, &found);
    wl_display_roundtrip(display);
    wl_registry_destroy(registry);
  }
  std::lock_guard lock(t.mutex);
  if (t.bound_display == display) t.manager = found;
  else if (found) wl_proxy_marshal_array_flags(found, 0, nullptr, 1, WL_MARSHAL_FLAG_DESTROY, nullptr);
  return t.manager;
}
} // namespace

extern "C" __attribute__((visibility("default")))
wl_proxy* wl_proxy_marshal_flags(wl_proxy* proxy, std::uint32_t opcode, const wl_interface* interface,
                                 std::uint32_t version, std::uint32_t flags, ...) {
  const auto* proxy_iface = proxy ? *reinterpret_cast<const wl_interface* const*>(proxy) : nullptr;
  const char* signature = (proxy_iface && static_cast<int>(opcode) < proxy_iface->method_count)
                              ? proxy_iface->methods[opcode].signature
                              : nullptr;
  wl_argument args[20]{};
  std::va_list ap;
  va_start(ap, flags);
  UnpackWaylandArgs(signature, ap, args);
  va_end(ap);

  const char* cls = proxy_iface ? proxy_iface->name : nullptr;
  if (!IsTrackedInterface(cls)) {
    return wl_proxy_marshal_array_flags(proxy, opcode, interface, version, flags, args);
  }

  auto& t = WaylandTracker();
  if ((flags & WL_MARSHAL_FLAG_DESTROY) != 0) {
    wl_proxy* stale_drag = nullptr;
    {
      std::lock_guard lock(t.mutex);
      stale_drag = EraseTrackedProxyLocked(t, proxy, cls);
    }
    DestroyToplevelDragProxy(stale_drag);
    return wl_proxy_marshal_array_flags(proxy, opcode, interface, version, flags, args);
  }

  if (std::strcmp(cls, "wp_cursor_shape_device_v1") == 0 && opcode == 1) {
    constexpr std::uint32_t wp_cursor_shape_grabbing = 17;
    {
      std::lock_guard lock(t.mutex);
      if (t.cursor_window && g_object_get_data(G_OBJECT(t.cursor_window), "huxerui-tab-drag-active")) {
        args[1].u = wp_cursor_shape_grabbing;
      }
    }
    return wl_proxy_marshal_array_flags(proxy, opcode, interface, version, flags, args);
  }

  if (std::strcmp(cls, "wl_data_device") == 0 && opcode == 0) {
    wl_proxy* stale_drag = nullptr;
    GtkWindow* mark_window = nullptr;
    {
      std::lock_guard lock(t.mutex);
      if (t.armed && t.manager && args[0].o) {
        t.armed = false;
        mark_window = std::exchange(t.armed_window, nullptr);
        stale_drag = std::exchange(t.active_drag, nullptr);
        t.attached_toplevel = nullptr;
        t.active_source = reinterpret_cast<wl_proxy*>(args[0].o);
        wl_argument req[2]{};
        req[0].o = nullptr;
        req[1].o = args[0].o;
        t.active_drag = wl_proxy_marshal_array_flags(
            t.manager, 1, &plumora_xdg_toplevel_drag_v1_interface,
            wl_proxy_get_version(t.manager), 0, req);
      }
    }
    DestroyToplevelDragProxy(stale_drag);
    if (mark_window) {
      g_object_set_data(G_OBJECT(mark_window), "huxerui-toplevel-drag", GINT_TO_POINTER(1));
    }
    return wl_proxy_marshal_array_flags(proxy, opcode, interface, version, flags, args);
  }

  wl_proxy* created = wl_proxy_marshal_array_flags(proxy, opcode, interface, version, flags, args);
  if (!created) return nullptr;

  if (std::strcmp(cls, "xdg_wm_base") == 0 && opcode == 2 && args[1].o) {
    std::lock_guard lock(t.mutex);
    t.xdg_surface_to_wl[created] = reinterpret_cast<wl_surface*>(args[1].o);
  } else if (std::strcmp(cls, "xdg_surface") == 0 && opcode == 1) {
    std::lock_guard lock(t.mutex);
    if (const auto it = t.xdg_surface_to_wl.find(proxy); it != t.xdg_surface_to_wl.end() && it->second) {
      t.wl_to_xdg_toplevel[it->second] = created;
      if (t.pending_surface == it->second) {
        AttachToplevelLocked(t, created, t.pending_x, t.pending_y);
      }
    }
  }
  return created;
}

extern "C" __attribute__((visibility("default")))
void wl_proxy_destroy(wl_proxy* proxy) {
  using DestroyFn = void (*)(wl_proxy*);
  static const auto real_destroy = reinterpret_cast<DestroyFn>(dlsym(RTLD_NEXT, "wl_proxy_destroy"));
  if (!proxy) return;
  const auto* proxy_iface = *reinterpret_cast<const wl_interface* const*>(proxy);
  const char* cls = proxy_iface ? proxy_iface->name : nullptr;
  if (IsTrackedInterface(cls)) {
    auto& t = WaylandTracker();
    wl_proxy* stale_drag = nullptr;
    {
      std::lock_guard lock(t.mutex);
      stale_drag = EraseTrackedProxyLocked(t, proxy, cls);
    }
    DestroyToplevelDragProxy(stale_drag);
  }
  if (real_destroy) real_destroy(proxy);
}
#endif

#if defined(GDK_WINDOWING_X11) && defined(PLUMORA_X11)
namespace {
struct X11DragTracker {
  GtkWindow* source_window = nullptr;
  bool has_initial_pos = false;
  int initial_x = 0;
  int initial_y = 0;
  GtkWindow* active_window = nullptr;
  float grab_x = 0.0F;
  float grab_y = 0.0F;
  guint timer = 0;
  Display* grab_cursor_display = nullptr;
  Cursor grab_cursor = 0;
};

X11DragTracker& X11Tracker() {
  static X11DragTracker tracker;
  return tracker;
}

void SyncX11DraggedWindow() {
  auto& x11 = X11Tracker();
  if (!x11.active_window || !GTK_IS_WINDOW(x11.active_window)) return;
  auto* widget = GTK_WIDGET(x11.active_window);
  if (!gtk_widget_get_mapped(widget)) return;
  auto* surface = gtk_native_get_surface(GTK_NATIVE(x11.active_window));
  if (!surface || !GDK_IS_X11_SURFACE(surface)) return;
  G_GNUC_BEGIN_IGNORE_DEPRECATIONS
  Display* display = gdk_x11_display_get_xdisplay(gdk_surface_get_display(surface));
  const Window xid = gdk_x11_surface_get_xid(surface);
  G_GNUC_END_IGNORE_DEPRECATIONS
  Window root_ret = 0, child_ret = 0;
  int root_x = 0, root_y = 0, win_x = 0, win_y = 0;
  unsigned int mask = 0;
  if (!XQueryPointer(display, DefaultRootWindow(display), &root_ret, &child_ret,
                     &root_x, &root_y, &win_x, &win_y, &mask)) return;
  const int scale = std::max(1, gdk_surface_get_scale_factor(surface));
  const int target_x = root_x - static_cast<int>(std::lround(x11.grab_x * scale));
  const int target_y = root_y - static_cast<int>(std::lround(x11.grab_y * scale));
  XMoveWindow(display, xid, target_x, target_y);
  XFlush(display);
}

void ClearX11WindowRefs(GtkWidget* widget, gpointer) {
  auto& x11 = X11Tracker();
  if (reinterpret_cast<GtkWidget*>(x11.source_window) == widget) {
    x11.source_window = nullptr;
    x11.has_initial_pos = false;
  }
  if (reinterpret_cast<GtkWidget*>(x11.active_window) == widget) {
    x11.active_window = nullptr;
  }
}
} // namespace

extern "C" __attribute__((visibility("default")))
int XIGrabDevice(Display* dpy, int deviceid, Window grab_window, Time time, Cursor cursor,
                 int grab_mode, int paired_device_mode, int owner_events, void* mask) {
  using GrabFn = int (*)(Display*, int, Window, Time, Cursor, int, int, int, void*);
  using LoadCursorFn = Cursor (*)(Display*, const char*);
  static const auto real_grab = reinterpret_cast<GrabFn>(dlsym(RTLD_NEXT, "XIGrabDevice"));
  static const auto load_cursor = reinterpret_cast<LoadCursorFn>(dlsym(RTLD_DEFAULT, "XcursorLibraryLoadCursor"));
  auto& x11 = X11Tracker();
  if (x11.source_window && g_object_get_data(G_OBJECT(x11.source_window), "huxerui-tab-drag-active") && dpy) {
    if (x11.grab_cursor_display != dpy) {
      x11.grab_cursor_display = dpy;
      x11.grab_cursor = load_cursor ? load_cursor(dpy, "grabbing") : 0;
    }
    if (x11.grab_cursor != 0) cursor = x11.grab_cursor;
  }
  return real_grab ? real_grab(dpy, deviceid, grab_window, time, cursor,
                               grab_mode, paired_device_mode, owner_events, mask)
                   : 0;
}
#endif

void plumora::BeginWindowDrag(const huxerui::WindowHandle& window) {
  plumora::EndWindowDrag(false);
  auto* native = huxerui::linux::GetPlatformWindow(window);
  if (!native) return;
  g_object_set_data(G_OBJECT(native), "huxerui-tab-drag-active", GINT_TO_POINTER(1));
  auto* display = gtk_widget_get_display(GTK_WIDGET(native));
#if defined(GDK_WINDOWING_WAYLAND) && defined(PLUMORA_WAYLAND)
  if (GDK_IS_WAYLAND_DISPLAY(display)) {
    if (!g_object_get_data(G_OBJECT(native), "plumora-wayland-drag-watch")) {
      g_object_set_data(G_OBJECT(native), "plumora-wayland-drag-watch", GINT_TO_POINTER(1));
      g_signal_connect(native, "destroy", G_CALLBACK(ClearWaylandWindowRefs), nullptr);
    }
    wl_display* wl = gdk_wayland_display_get_wl_display(display);
    wl_proxy* manager = EnsureWaylandDragManager(wl);
    std::lock_guard lock(WaylandTracker().mutex);
    WaylandTracker().cursor_window = native;
    WaylandTracker().armed = manager != nullptr;
    WaylandTracker().armed_window = manager ? native : nullptr;
    return;
  }
#endif
#if defined(GDK_WINDOWING_X11) && defined(PLUMORA_X11)
  if (GDK_IS_X11_DISPLAY(display)) {
    auto& x11 = X11Tracker();
    x11.source_window = native;
    if (!g_object_get_data(G_OBJECT(native), "plumora-x11-drag-watch")) {
      g_object_set_data(G_OBJECT(native), "plumora-x11-drag-watch", GINT_TO_POINTER(1));
      g_signal_connect(native, "destroy", G_CALLBACK(ClearX11WindowRefs), nullptr);
      g_signal_connect_after(native, "map", G_CALLBACK(+[](GtkWidget*, gpointer) { SyncX11DraggedWindow(); }), nullptr);
    }
    if (auto* surface = gtk_native_get_surface(GTK_NATIVE(native));
        surface && GDK_IS_X11_SURFACE(surface) && gtk_widget_get_mapped(GTK_WIDGET(native))) {
      G_GNUC_BEGIN_IGNORE_DEPRECATIONS
      Display* xdisplay = gdk_x11_display_get_xdisplay(display);
      const Window xid = gdk_x11_surface_get_xid(surface);
      G_GNUC_END_IGNORE_DEPRECATIONS
      Window child = 0;
      x11.has_initial_pos = XTranslateCoordinates(
          xdisplay, xid, DefaultRootWindow(xdisplay), 0, 0, &x11.initial_x, &x11.initial_y, &child) != 0;
    }
  }
#endif
}

bool plumora::AttachDraggedWindow(const huxerui::WindowHandle& window, huxerui::Point grab) {
  auto* native = huxerui::linux::GetPlatformWindow(window);
  if (!native) return false;
  auto* widget = GTK_WIDGET(native);
  gtk_widget_realize(widget);
  auto* surface = gtk_native_get_surface(GTK_NATIVE(native));
  if (!surface) return false;
#if defined(GDK_WINDOWING_WAYLAND) && defined(PLUMORA_WAYLAND)
  if (GDK_IS_WAYLAND_SURFACE(surface)) {
    wl_surface* ws = gdk_wayland_surface_get_wl_surface(surface);
    if (!ws) return false;
    wl_display* flush_display = nullptr;
    {
      auto& t = WaylandTracker();
      std::lock_guard lock(t.mutex);
      if (!t.active_drag) return false;
      const auto gx = static_cast<std::int32_t>(std::lround(grab.x));
      const auto gy = static_cast<std::int32_t>(std::lround(grab.y));
      const auto it = t.wl_to_xdg_toplevel.find(ws);
      wl_proxy* toplevel = it != t.wl_to_xdg_toplevel.end() ? it->second : nullptr;
      if (toplevel && !t.attached_toplevel) {
        AttachToplevelLocked(t, toplevel, gx, gy);
        flush_display = t.bound_display;
      } else if (!toplevel || t.attached_toplevel != toplevel) {
        t.pending_surface = ws;
        t.pending_x = gx;
        t.pending_y = gy;
      }
    }
    if (flush_display) wl_display_flush(flush_display);
    return true;
  }
#endif
#if defined(GDK_WINDOWING_X11) && defined(PLUMORA_X11)
  if (GDK_IS_X11_SURFACE(surface)) {
    auto& x11 = X11Tracker();
    x11.active_window = native;
    x11.grab_x = grab.x;
    x11.grab_y = grab.y;
    if (!g_object_get_data(G_OBJECT(native), "plumora-x11-drag-watch")) {
      g_object_set_data(G_OBJECT(native), "plumora-x11-drag-watch", GINT_TO_POINTER(1));
      g_signal_connect(native, "destroy", G_CALLBACK(ClearX11WindowRefs), nullptr);
      g_signal_connect_after(native, "map", G_CALLBACK(+[](GtkWidget*, gpointer) { SyncX11DraggedWindow(); }), nullptr);
    }
    SyncX11DraggedWindow();
    if (x11.timer == 0) {
      x11.timer = g_timeout_add(16, +[](gpointer) -> gboolean {
        SyncX11DraggedWindow();
        return G_SOURCE_CONTINUE;
      }, nullptr);
    }
    return true;
  }
#endif
  (void)grab;
  return false;
}

bool plumora::IsDragInsideWindow(const huxerui::WindowHandle& window) {
  auto* native = huxerui::linux::GetPlatformWindow(window);
  return native && g_object_get_data(G_OBJECT(native), "huxerui-drag-inside") != nullptr;
}

void plumora::EndWindowDrag(bool canceled) {
#if defined(GDK_WINDOWING_WAYLAND) && defined(PLUMORA_WAYLAND)
  {
    auto& t = WaylandTracker();
    wl_proxy* stale_drag = nullptr;
    wl_display* flush_display = nullptr;
    {
      std::lock_guard lock(t.mutex);
      if (t.armed_window) g_object_set_data(G_OBJECT(t.armed_window), "huxerui-toplevel-drag", nullptr);
      if (t.cursor_window) g_object_set_data(G_OBJECT(t.cursor_window), "huxerui-tab-drag-active", nullptr);
      t.armed = false;
      t.armed_window = nullptr;
      t.cursor_window = nullptr;
      t.active_source = nullptr;
      t.attached_toplevel = nullptr;
      t.pending_surface = nullptr;
      stale_drag = std::exchange(t.active_drag, nullptr);
      if (stale_drag) flush_display = t.bound_display;
    }
    if (stale_drag) {
      DestroyToplevelDragProxy(stale_drag);
      if (flush_display) wl_display_flush(flush_display);
    }
  }
#endif
#if defined(GDK_WINDOWING_X11) && defined(PLUMORA_X11)
  {
    auto& x11 = X11Tracker();
    if (x11.timer != 0) {
      g_source_remove(x11.timer);
      x11.timer = 0;
    }
    if (canceled && x11.has_initial_pos && x11.source_window && GTK_IS_WINDOW(x11.source_window)) {
      if (auto* surface = gtk_native_get_surface(GTK_NATIVE(x11.source_window));
          surface && GDK_IS_X11_SURFACE(surface)) {
        G_GNUC_BEGIN_IGNORE_DEPRECATIONS
        Display* xdisplay = gdk_x11_display_get_xdisplay(gdk_surface_get_display(surface));
        const Window xid = gdk_x11_surface_get_xid(surface);
        G_GNUC_END_IGNORE_DEPRECATIONS
        XMoveWindow(xdisplay, xid, x11.initial_x, x11.initial_y);
        XFlush(xdisplay);
      }
    }
    if (x11.source_window && GTK_IS_WINDOW(x11.source_window)) {
      g_object_set_data(G_OBJECT(x11.source_window), "huxerui-tab-drag-active", nullptr);
    }
    x11.source_window = nullptr;
    x11.has_initial_pos = false;
    x11.active_window = nullptr;
  }
#else
  (void)canceled;
#endif
}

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
