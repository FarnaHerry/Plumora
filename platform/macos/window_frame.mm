#import <AppKit/AppKit.h>
#import <QuartzCore/CALayer.h>

#include "window_frame.h"
#include <huxerui/macos/platform_registry.h>

void plumora::SetWindowCorners(const huxerui::WindowHandle& window, bool rounded) {
  NSWindow* native = huxerui::macos::GetPlatformWindow(window);
  if (!native) return;
  native.opaque = NO;
  native.backgroundColor = NSColor.clearColor;
  NSView* content = native.contentView;
  content.wantsLayer = YES;
  content.layer.cornerRadius = rounded ? window_corner_radius : 0;
  content.layer.masksToBounds = rounded;
  [native invalidateShadow];
}
