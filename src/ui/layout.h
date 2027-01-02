#pragma once

namespace plumora::ui {

enum class LayoutMode { Desktop, Compact, Mobile };
enum class Preview { Automatic, Desktop, Mobile };

struct Layout {
  static constexpr float desktop_min = 600;
  static constexpr float phone_min = 320;
  static constexpr float min_height = 360;
  static constexpr float expanded_width = 840;

  float width;
  LayoutMode mode;

  constexpr bool Phone() const { return mode == LayoutMode::Mobile; }
  constexpr bool CompactTools() const { return Phone() ? width < 820 : mode == LayoutMode::Compact; }
  constexpr bool ShowHistoryTools() const { return width >= (Phone() ? 460 : 360); }
  constexpr bool ShowOpen() const { return width >= (Phone() ? 560 : 280); }
  constexpr bool ShowSearch() const { return !Phone() || width >= 300; }
  constexpr bool ShowMarkdown() const { return !Phone() || width >= 260; }
  constexpr bool StackedStart() const { return width < 540; }
  constexpr bool StackedSettings() const { return width < 420; }
  constexpr float EditorInset() const { return Phone() ? 12 : width < 720 ? 10 : 24; }
  constexpr bool ShowMode() const { return width >= 740; }
  constexpr bool ShowUnsavedLabel() const { return width >= 420; }
  constexpr bool ShowZoom() const { return width >= 360; }
  constexpr bool ShowEndings() const { return width >= 310; }
  constexpr bool ShowEncoding() const { return width >= 310; }
};

constexpr Layout ResolveLayout(float width, bool mobile, bool debug, Preview preview = Preview::Automatic) {
  if (mobile || (debug && (preview == Preview::Mobile ||
                          (preview == Preview::Automatic && width < Layout::desktop_min))))
    return {width, LayoutMode::Mobile};
  return {width, width < Layout::expanded_width ? LayoutMode::Compact : LayoutMode::Desktop};
}

constexpr Layout WindowLayout(float width, Preview preview = Preview::Automatic) {
#if defined(PLUMORA_MOBILE)
  return ResolveLayout(width, true, false);
#elif defined(PLUMORA_DEBUG_PREVIEW)
  return ResolveLayout(width, false, true, preview);
#else
  return ResolveLayout(width, false, false);
#endif
}

} // namespace plumora::ui
