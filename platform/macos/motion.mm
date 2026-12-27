#import <AppKit/AppKit.h>

#include "desktop.h"

bool plumora::ReduceMotion() {
  return [[NSWorkspace sharedWorkspace] accessibilityDisplayShouldReduceMotion];
}
