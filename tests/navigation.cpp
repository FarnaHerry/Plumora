#include "navigation.h"
#include "zoom.h"
#include "ui/layout.h"

namespace {
using namespace plumora::ui;

// All desktop builds retain the tab model, even when previewing a phone.
static_assert(ResolveLayout(599.9F, false, true).Phone());
static_assert(ResolveLayout(600, false, true).mode == LayoutMode::Compact);
static_assert(ResolveLayout(839, false, false).CompactTools());
static_assert(ResolveLayout(840, false, false).mode == LayoutMode::Desktop);
static_assert(!ResolveLayout(320, false, false, Preview::Mobile).Phone());
static_assert(!ResolveLayout(390, false, true, Preview::Desktop).Phone());
static_assert(ResolveLayout(768, false, true, Preview::Mobile).Phone());
static_assert(ResolveLayout(1024, true, false, Preview::Desktop).Phone());
static_assert(ResolveLayout(320, true, true).StackedSettings());
static_assert(ResolveLayout(320, true, false).ShowEndings());
static_assert(ResolveLayout(360, true, false).ShowZoom());
static_assert(!ResolveLayout(390, true, false).ShowUnsavedLabel());
static_assert(!ResolveLayout(320, true, false).ShowZoom());
static_assert(!ResolveLayout(390, false, true).ShowHistoryTools());
static_assert(ResolveLayout(460, false, true).ShowHistoryTools());
static_assert(!ResolveLayout(559, true, false).ShowOpen());
static_assert(ResolveLayout(560, true, false).ShowOpen());
static_assert(ResolveLayout(768, true, false).CompactTools());
static_assert(!ResolveLayout(820, true, false).CompactTools());
static_assert(Layout::desktop_min == 600 && Layout::phone_min == 320 && Layout::min_height == 360);
} // namespace

int main() {
  using namespace plumora;
  for (auto preset : zoom_presets) {
    if (ParseZoom(std::to_string(preset) + "%") != preset || ZoomPercent(preset / 100.0F) != preset)
      return 8;
  }
  if (ParseZoom("75") != 75 || ParseZoom(" 137 % ") != 137 || ParseZoom("500％") != 500 ||
      ZoomPercent(1.376F) != 138 || ZoomPercent(0.5F) != 75 || ZoomPercent(6.0F) != 500) return 9;
  for (auto invalid : {"", " ", "%", "-100", "74", "501%", "100%%", "1 20", "125.5", "150x", "9999999999999"})
    if (ParseZoom(invalid)) return 10;
  if (LineIndex("1", 1) != 0 || LineIndex("009", 9) != 8) return 1;
  for (auto invalid : {"", "0", "-1", "2.5", "1x", "10", "9999999999999999999999999"})
    if (LineIndex(invalid, 9)) return 2;
  RecentFiles list;
  for (int i = 1; i <= 8; ++i) list.Touch({std::to_string(i), "/dir/" + std::to_string(i)});
  list.Touch({"1", "/dir/1"});
  if (list.entries.size() != 8 || list.entries.front().key != "1") return 3;
  const auto evicted = list.Touch({"9", "/other/1"});
  if (!evicted || evicted->key != "2" || list.entries[0].Name() != list.entries[1].Name()) return 4;
  if (RecentFiles::Decode(list.Encode()) != list) return 5;
  list.Remove("1");
  list.Touch({"22", "temporary", false});
  if (RecentFiles::Decode(list.Encode()).entries.size() != 7) return 6;
  auto parsed = RecentFiles::Decode("invalid\n\tname\n34\tpath with spaces\r\n34\tdup\nbad\tkey\n");
  if (parsed.entries.size() != 1 || parsed.entries.front().Name() != "path with spaces") return 7;
}
