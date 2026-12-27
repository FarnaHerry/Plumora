#include "ui/components.h"

#ifndef PLUMORA_MOBILE
namespace plumora::ui {

namespace {
constexpr float label_inset = 12;
constexpr float close_size = 24;
constexpr float close_margin = 8;
constexpr float close_slot = close_size + close_margin;

struct TabUnderline {
  class Extension;
  float length;
  Color color;
  bool selected;

  bool operator==(const TabUnderline&) const = default;
};

class TabUnderline::Extension final : public NodeExtension {
public:
  Extension(ViewNode& node, const TabUnderline& value) { Update(node, value); }

  void Update(ViewNode&, const TabUnderline& value) {
    // Keep the clock on the keyed tab, independent of hover, text and drag offsets.
    if (value == style_) return;
    if (value.selected && !style_.selected) {
      if (plumora::ReduceMotion()) motion_.Set(1);
      else motion_.AnimateTo(1.0F, TweenSpec{0.18, Easing::EaseInOut});
    } else if (!value.selected && style_.selected) {
      motion_.Set(0);
    }
    style_ = value;
    InvalidatePaint();
  }

  FrameResult OnFrame(ViewNode&, const FrameInfo& frame) override {
    if (!motion_.IsRunning()) return {};
    const auto result = motion_.Advance(frame);
    if (result.changed) InvalidatePaint();
    return {result.needs_frame, result.wake_after};
  }

  void PaintAboveContent(const ViewNode& node, PaintContext& paint) const override {
    const float length = style_.length * motion_.Value();
    if (length < 0.5F) return;
    const float x = label_inset;
    const float y = node.Bounds().height - 8;
    const float end = x + length;
    const float tip = std::min(9.0F, length * 0.22F);
    Path stroke;
    stroke.MoveTo({x, y + 0.6F})
        .CubicTo({x + length * 0.25F, y + 0.4F}, {end - tip, y - 0.4F}, {end, y + 0.6F})
        .LineTo({end - tip * 0.6F, y + 1.3F}).LineTo({end, y + 1.6F})
        .QuadraticTo({end - tip, y + 2.6F}, {x + std::min(3.0F, length * 0.3F), y + 2.8F})
        .QuadraticTo({x, y + 2.7F}, {x, y + 0.6F}).Close();
    paint.FillPath(std::move(stroke), style_.color);
  }

private:
  TabUnderline style_{};
  MotionController motion_;
};
} // namespace

// Keep the original drag source mounted until the platform ends its pointer
// sequence. The document itself has exactly one owner, even before mouse-up.
struct LiveDrag {
  TabHost owner;
  Book::Ptr page;
  Book::Ptr originally_active;
  std::size_t original_index;
  std::optional<TabHost> floating;
  Book::Ptr previous;
  bool failed = false;
  std::size_t motion = 0;
  bool single = false;
  bool maximized = false;
  std::optional<Point> original_position;
  Point grab{};
  float grab_in_tab = 0;
  float original_inset = 0;

  Point Position(Point origin, Point pointer) const {
    return {origin.x + pointer.x - grab.x, origin.y + pointer.y - grab.y};
  }

  bool Move(const TabHost& target, std::size_t slot) {
    if (!target.window.IsOpen() || !owner.window.IsOpen()) return false;
    auto from = owner.book.Get();
    if (owner.window == target.window) {
      if (!from.MoveTo(page, from, slot)) return false;
      owner.book = std::move(from);
      return true;
    }
    auto to = target.book.Get();
    const auto selected = to.Current();
    if (!from.MoveTo(page, to, slot)) return false;
    from.SelectPage(previous);
    previous = selected;
    page->CaptureView();
    owner.book = std::move(from);
    if (floating && owner.window == floating->window) owner.window.Hide();
    target.book = std::move(to);
    owner = target;
    return true;
  }
};

struct TabDrag {
  Workspace source;
  Book::Ptr page;
  float inset;

  std::shared_ptr<LiveDrag> Live() const {
    auto drag = source.session->drag;
    return drag && drag->page == page ? drag : nullptr;
  }

  bool Ready() const {
    return source.window.IsOpen() && !source.busy && !source.confirming &&
           (Live() || std::ranges::find(source.book->pages, page) != source.book->pages.end());
  }

  void Over(const Workspace& target, std::size_t slot, float pointer) const {
    if (!Ready() || !target.window.IsOpen() || target.busy || target.confirming ||
        target.focus_mode || target.settings) return;
    auto drag = Live();
    if (!drag) return;
    ++drag->motion;
    if (drag->floating && target.window == drag->floating->window) return;
    page->floating_inset = 0.0F;
    page->held_x = pointer - drag->grab_in_tab;
    const bool same = drag->owner.window == target.window;
    if (same && target.Active() == page &&
        (slot == target.book->active || slot == target.book->active + 1)) return;
    target.DismissPanel();
    if (!same && source.Active() == page) source.DismissPanel();
    if (drag->Move({target.window, target.book}, slot) && !same && source.book->pages.empty())
      source.window.Hide();
  }

  void Start(const DragEvent& event) const {
    if (!Ready() || source.session->drag) return;
    auto& tabs = source.book->pages;
    const auto index = static_cast<std::size_t>(std::ranges::find(tabs, page) - tabs.begin());
    auto drag = std::make_shared<LiveDrag>(LiveDrag{
        {source.window, source.book}, page, source.Active(), index, {}, source.Active()});
    source.session->drag = drag;
    source.lifted = page;
    drag->single = tabs.size() == 1;
    // Keep the original grab point in window coordinates even after reordering.
    drag->grab = {event.window_position.x - event.translation.x,
                  event.window_position.y - event.translation.y};
    drag->grab_in_tab = event.origin.x;
    drag->original_inset = std::max(0.0F, inset);
    drag->original_position = source.window.Position();
    drag->maximized = source.window.IsMaximized();
#if defined(_WIN32) || defined(__APPLE__)
    if (drag->single && drag->maximized) source.window.Restore();
    // Native drag transports stop sending target events over the desktop.
    // The detached window passes pointer input through to underlying strips.
    source.tasks.Launch([self = *this, drag]() -> Task<void> {
      bool first = true;
      while (self.Live() == drag) {
        co_await Delay(std::chrono::milliseconds(16));
        if (self.Live() != drag) break;
        // A single-tab window is itself the transport source. Wait until the
        // native drag owns pointer capture before exposing the windows below.
        if (first && drag->single) self.source.window.SetPointerPassThrough(true);
        first = false;
        Point local;
        const auto window = drag->owner.window;
        if (!plumora::DragPointer(window, local)) continue;
        const auto pos = window.Position();
        if (!pos) continue;
        const auto size = window.ClientSize();
        if ((drag->single && window == self.source.window) ||
            (drag->floating && window == drag->floating->window)) {
          const auto next = drag->Position(*pos, local);
          if (*pos != next) window.SetPosition(next);
        } else if (local.x < 0 || local.y < 0 || local.x >= size.width || local.y >= size.height) {
          self.Detach(local);
        }
      }
    });
#endif
  }

  void Detach(Point point) const {
    auto drag = Live();
    if (!drag || drag->failed || !source.app.SupportsMultipleWindows() ||
        drag->owner.book->pages.size() < 2) return;
    auto options = window_options;
    const auto size = source.window.ClientSize();
    options.initial_size = size;
    if (auto pos = drag->owner.window.Position())
      options.initial_position = drag->Position(*pos, point);
    if (drag->single) {
      if (drag->owner.window == source.window || !drag->Move({source.window, source.book}, 0)) return;
      page->held_x = 0.0F;
      if (options.initial_position) source.window.SetPosition(*options.initial_position);
      source.window.Show();
      return;
    }
    if (!drag->floating) {
      State<Book> book{Book{}};
      try {
        auto opened = source.app.OpenWindow([book] { return WindowContent(book); }, options);
        opened.SetPointerPassThrough(true);
        drag->floating = TabHost{opened, book};
      } catch (const std::runtime_error&) {
        drag->failed = true;
        source.toast.Show(msg::detach_failed);
        return;
      }
    }
    if (source.Active() == page) source.DismissPanel();
    if (!drag->Move(*drag->floating, 0)) return;
    page->held_x = 0.0F;
    page->floating_inset = drag->original_inset;
    if (options.initial_position) drag->owner.window.SetPosition(*options.initial_position);
    drag->owner.window.Show();
  }

  void Outside(const Workspace& host, Point point) const {
    auto drag = Live();
    if (!drag || drag->owner.window != host.window) return;
#if defined(_WIN32) || defined(__APPLE__)
    // Horizontal movement into the native caption buttons is not a split.
    // Native pointer tracking handles movement beyond actual window edges.
    if (point.y < 72) return;
#endif
    const auto motion = ++drag->motion;
    source.tasks.Post([self = *this, drag, motion, point] {
      if (self.Live() == drag && drag->motion == motion) self.Detach(point);
    });
  }

  void Finish(bool canceled) const {
    auto drag = Live();
    if (!drag) return;
    source.session->drag.reset();
    if (drag->single) source.window.SetPointerPassThrough(false);
    if (canceled && source.window.IsOpen()) {
      const auto slot = source.book->RestoreSlot(page, drag->original_index);
      drag->Move({source.window, source.book}, slot);
      source.book.Update([drag](Book& tabs) { tabs.SelectPage(drag->originally_active); });
      if (drag->single && drag->original_position) source.window.SetPosition(*drag->original_position);
      if (drag->single && drag->maximized) source.window.Maximize();
      source.window.Show();
    }
    page->held_x = std::nullopt;
    page->floating_inset = 0.0F;
    source.lifted = Book::Ptr{};
    source.tasks.Post([source = source, drag] {
      if (drag->floating) {
        if (drag->floating->book->pages.empty()) drag->floating->window.Close();
        else drag->floating->window.SetPointerPassThrough(false);
      }
      // Releasing settles the tab, never the window. Respect partial off-screen placement.
      if (drag->owner.window.IsOpen()) {
        drag->owner.window.Activate();
        if (auto tab = drag->owner.book->Current()) tab->Focus();
      }
      if (source.book->pages.empty() && source.window != drag->owner.window) source.Exit();
    });
  }
};

constexpr auto drag_scope = DragDropScope::Application;
using TabDrop = DropEvents<TabDrag>;

View DraggableLabel(View label, TabDrag drag) {
  if (drag.source.busy || drag.source.confirming) return label;
  auto scope = drag_scope;
#if defined(__linux__)
  // With no merge target, keep Wayland's implicit pointer grab. A system
  // drag can be canceled by the compositor when it crosses the last surface.
  if (plumora::IsWayland() && drag.source.session->window_count.Get() == 1)
    scope = DragDropScope::Window;
#endif
  DragGesture gesture;
  gesture.minimum_distance = 6.0F;
  return std::move(label).With(DragSource(drag, gesture).Scope(scope))
      .On<DragSourceEvents::Started>([drag](const DragEvent& event) { drag.Start(event); })
#if defined(__linux__)
      .On<DragSourceEvents::Changed>([drag](const DragEvent& event) {
        const auto p = event.window_position;
        const auto size = drag.source.window.ClientSize();
        if (p.x < 0 || p.y < 0 || p.x >= size.width || p.y >= size.height)
          drag.Outside(drag.source, p);
      })
#endif
      .On<DragSourceEvents::Canceled>([drag](const DragEvent&) { drag.Finish(true); })
      .On<DragSourceEvents::Ended>([drag, scope](const DragDropResult& end) {
        bool outside = end.released_outside_application;
#ifdef __linux__
        // GTK delivers NO_TARGET as a normal end without an outside flag.
        // Explicit cancellation takes the separate Canceled path above.
        const auto p = end.drag.window_position;
        const auto size = drag.source.window.ClientSize();
        if (!end.dropped && (scope == DragDropScope::Application ||
            p.x < 0 || p.y < 0 || p.x >= size.width || p.y >= size.height)) outside = true;
#endif
        if (outside) drag.Detach(end.drag.window_position);
        drag.Finish(false);
      });
}

[[huxerui::composable]]
View TabStrip(Workspace w) {
  const auto& theme = UseTheme();
  const auto& c = theme.colors;
  auto hovered = UseState<std::size_t>(0);
  std::vector<float> centers;
  auto scroll = UseScrollController();
  auto& measure = UseTextMeasurer();
  const auto center = CrossAlign(CrossAxisAlignment::Center);
  const auto& tabs = w.book.Get();
  const auto font = Font::System(14);
  const auto active_font = font.WithWeight(FontWeight::SemiBold);
  auto close_style = UseEnvironment<IconButtonStyle>();
  close_style.icon_size = 16.0F;
  close_style.minimum_interactive_size = close_size;
  close_style.state_layer_size = close_size;
  close_style.normal.corner_radii = CornerRadii{close_size * 0.5F};
  std::vector<View> items;
  float offset = 0, left = 0, right = 0;
  std::optional<View> moving;
  float moving_x = 0, moving_width = 0;
  const auto slide = [reduced = theme.motion.reduced_motion](float x, bool immediate) {
    return Offset(immediate || reduced ? AnimateTo(Point{x, 0}, SnapSpec{})
                                      : AnimateTo(Point{x, 0}, TweenSpec{0.16, Easing::EaseOut}));
  };
  const auto lifted = w.lifted.Get();
  // The drag transport is bound to the original keyed label. Keep it at
  // zero width, outside the insertion geometry, until Ended or Canceled.
  const bool keep_source = lifted && std::ranges::find(tabs.pages, lifted) == tabs.pages.end();
  for (std::size_t i = 0; i < tabs.pages.size() + keep_source; ++i) {
    const bool hidden = i == tabs.pages.size();
    const auto tab = hidden ? lifted : tabs.pages[i];
    const bool selected = !hidden && i == tabs.active;
    const bool hot = hovered.Get() == tab->id;
    const auto name = w.tr.Name(*tab);
    const bool show_close = hot;
    const auto& label = name;
    // Reserve the selected weight for every label so changing tabs never moves its neighbours.
    const float label_width = measure.MeasureText(label, TextStyle{.font = active_font}).size.width;
    const auto width = std::clamp(label_width + label_inset + close_slot + 6, 100.0F, 212.0F);
    const auto available = width - label_inset - close_slot;
    const float base = offset;
    const auto held = tab->held_x.Get();
    if (selected) {
      left = offset;
      right = left + width;
    }
    if (!hidden) {
      centers.push_back(offset + width / 2);
      offset += width;
    }
    // Blend the trailing edge into the visible background even when the tab is transparent.
    const auto backdrop = hot ? c.surface_container_high : c.background;
    const bool fade = label_width > available;
    auto clear = backdrop;
    clear.alpha = 0;
    auto middle = backdrop;
    middle.alpha *= 0.45F;
    auto title = Stack {
      Text(label).Style({selected ? active_font : font, selected ? c.on_surface : c.on_surface_variant})
          .VerticalAlign(TextVerticalAlign::Center)
          .LineLimit(1).Overflow(TextOverflow::Clip)
          .With(Frame{.width = width - close_slot, .height = 44.0F}, Padding(EdgeInsets{.left = label_inset})),
      fade ? View(Row{}.With(Frame{.width = 32.0F, .height = 32.0F},
          Background(LinearGradient{.stops = {{0, clear}, {0.52F, middle}, {1, backdrop}}}))) : View{},
    }.With(Align(HorizontalAlignment::End, VerticalAlignment::Center), Grow(),
           Frame{.height = 44.0F}, ClipChildren(), Indication{});
    // With no possible merge target, let the compositor move the actual
    // window, including native snap, restore and multi-display behavior.
    const bool native_move = tabs.pages.size() == 1 && w.session->window_count.Get() == 1 && !lifted;
    auto content = Row {
      native_move ? View(std::move(title).With(WindowDragRegion{})) :
          DraggableLabel(std::move(title).OnClick([w, i] { w.Select(i); }),
                         {w, tab, base - scroll.Offset()}),
      show_close ? ProvideEnvironment(close_style,
                      Tool(ink::icons::close, w.tr(msg::close_named, name), [w, tab] { w.Close(tab); }))
                 : View(Text(tab->dirty ? "●" : "").Style({Font::System(12), c.secondary})
                      .Align(TextAlign::Center).VerticalAlign(TextVerticalAlign::Center)
                      .With(Frame{.width = close_size, .height = close_size}, Indication{}).OnClick([w, i] { w.Select(i); })),
    }.With(center, Padding(EdgeInsets{.right = close_margin}));
    auto item = Stack {
      Row{}.With(Frame{.width = width, .height = 32.0F},
                 Background(hot || held ? backdrop : Color::Transparent()), CornerRadius(tab_radius)),
      std::move(content).With(Align(HorizontalAlignment::Stretch, VerticalAlignment::Center)),
    }.With(Align(HorizontalAlignment::Start, VerticalAlignment::Center),
           Frame{.width = hidden ? 0.0F : width, .height = 44.0F}, Opacity(hidden ? 0.0F : 1.0F),
           TabUnderline{std::min(label_width, available), c.secondary, selected},
           PointerCursor(held ? PointerCursorKind::Grabbing : PointerCursorKind::Grab))
      .On<ViewEvents::Hover>([hovered, id = tab->id](const HoverEvent& event) {
        if (event.type == HoverEventType::Enter) hovered = id;
        if (event.type == HoverEventType::Leave && hovered.Get() == id) hovered = 0;
      }).Key(tab->id);
    if (held && !hidden) {
      moving = std::move(item);
      moving_x = *held;
      moving_width = width;
    } else {
      items.push_back(std::move(item).With(slide(base, hidden)));
    }
  }
  if (moving) {
    const float x = plumora::HeldTabLeft(moving_x, moving_width, offset);
    items.push_back(std::move(*moving).With(slide(x, true)));
  }
  Lifecycle([scroll, left, right] {
    const float width = scroll.ViewportExtent();
    if (width <= 0) return;
    if (left < scroll.Offset()) scroll.ScrollTo(left);
    else if (right > scroll.Offset() + width) scroll.ScrollTo(std::min(left, right - width));
  }, left, right, scroll.ViewportExtent(), scroll.ContentExtent());
  // Animate absolute positions within a keyed stack so siblings slide into the
  // vacated gap while the pointer drives the held tab without tweening.
  const auto shift = tabs.pages.size() == 1 ? tabs.pages.front()->floating_inset.Get() : 0.0F;
  // Reserve the button outside the scrolling, animated tab content.
  auto strip = Row {
    ScrollView(Stack(std::move(items)).With(
      Align(HorizontalAlignment::Start, VerticalAlignment::Center),
      Frame{.width = offset, .height = 44.0F})).ScrollAxis(Axis::Horizontal)
      .Controller(scroll).With(Grow(), Frame{.height = 44.0F}),
    Tool(ink::icons::add, msg::new_tab, [w] { w.New(); }).With(Frame{.width = 40.0F, .height = 40.0F}),
  }.With(center, Frame{.width = offset + 40.0F, .height = 44.0F}, slide(shift, shift > 0));
  auto slot = [scroll, centers = std::move(centers)](const DropEvent& event) {
    return plumora::TabSlot(centers, event.position.x, scroll.Offset());
  };
  auto mark = [w, slot, scroll](const TabDrag& drag, const DropEvent& event) {
    if (scroll.ContentExtent() > scroll.ViewportExtent()) {
      if (event.position.x < 24) scroll.ScrollBy(-12);
      else if (event.position.x > scroll.ViewportExtent() - 24) scroll.ScrollBy(12);
    }
    drag.Over(w, slot(event), event.position.x + scroll.Offset());
  };
  auto target = Row {
    w.settings ? View{} : View(std::move(strip)),
    // A DropTarget claims pointer hits on its entire row. A child drag region
    // wins the native hit test while letting tab drops reach the parent.
    Row{}.With(Grow(), Frame{.height = 44.0F}, WindowDragRegion{}),
  }
      .With(DropTarget::Accepts<TabDrag>([w](const TabDrag& drag) {
        return drag.Ready() && !w.settings && !w.confirming && !w.busy;
      }).Scope(drag_scope))
      .On<TabDrop::Entered>(mark).On<TabDrop::Moved>(mark)
      .On<TabDrop::Exited>([w](const TabDrag& drag, const DropEvent& event) {
        drag.Outside(w, event.window_position);
      })
      .On<TabDrop::Dropped>([slot, w, scroll](const TabDrag& drag, const DropEvent& event) {
        drag.Over(w, slot(event), event.position.x + scroll.Offset());
      });
  return target;
}

View WithTabDrop(View body, Workspace w) {
  const auto window = w.window;
  // Crossing from the tab strip to the toolbar generates an exit and an
  // enter together. Invalidate the deferred exit until the drag clears it.
  const auto leave_strip = [w](const TabDrag& drag, const DropEvent& e) {
    const auto live = drag.Live();
    if (!live || live->owner.window != w.window) return;
    ++live->motion;
    if (e.window_position.y >= 72) drag.Outside(w, e.window_position);
  };
  body = std::move(body).With(DropTarget::Accepts<TabDrag>([window](const TabDrag& drag) {
    const auto live = drag.Live();
    return live && live->owner.window == window;
  }).Scope(drag_scope))
    .On<TabDrop::Entered>(leave_strip)
    .On<TabDrop::Moved>(leave_strip)
    .On<TabDrop::Exited>([w](const TabDrag& drag, const DropEvent& e) { drag.Outside(w, e.window_position); })
    .On<TabDrop::Dropped>([w](const TabDrag& drag, const DropEvent& e) {
      const auto live = drag.Live();
      if (live && live->owner.window == w.window && e.window_position.y >= 72) drag.Detach(e.window_position);
    });
  return body;
}

} // namespace plumora::ui
#endif
