#include "tab_book.h"
#include <string>

struct Page {
  explicit Page(std::size_t number) : id(number) {}
  std::size_t id;
  std::string text;
};

int main() {
  plumora::TabBook<Page> tabs;
  tabs.Add();
  auto first = tabs.Current();
  first->text = "one";
  tabs.Add();
  auto middle = tabs.Current();
  tabs.Add();
  auto last = tabs.Current();
  tabs.Cycle(false);
  if (tabs.Current() != first || first->text != "one") return 1;
  tabs.Cycle(true);
  if (tabs.Current() != last) return 2;
  tabs.Close(first);
  if (tabs.Current() != last || tabs.active != 1) return 3;
  tabs.Select(0);
  tabs.Close(middle);
  if (tabs.Current() != last || tabs.pages.size() != 1) return 4;
  last->text = "preserve";
  tabs.Close(last);
  tabs.Select(9);
  tabs.Cycle(true);
  if (!tabs.pages.empty() || tabs.Current() || tabs.active != 0) return 5;
  tabs.Add();
  if (tabs.Current() == last || tabs.active != 0) return 17;
  last = tabs.Current();
  last->text = "preserve";
  tabs.Close(middle);
  if (tabs.Current() != last) return 6;

  tabs.Add();
  auto second = tabs.Current();
  tabs.Add();
  auto third = tabs.Current();
  if (!tabs.MoveTo(last, tabs, 3) || tabs.pages[2] != last || tabs.Current() != last) return 7;
  if (!tabs.MoveTo(last, tabs, 0) || tabs.pages[1] != second || tabs.pages[2] != third) return 8;
  if (!tabs.MoveTo(second, tabs, 2) || tabs.active != 1 || tabs.Current() != second) return 9;
  plumora::TabBook<Page> other;
  if (!tabs.MoveTo(last, other, 0) || tabs.Current() != second || other.Current() != last) return 10;
  other.Add();
  auto detached = other.Current();
  if (detached->id == second->id || detached->id == third->id) return 11;
  if (tabs.MoveTo(last, other, 0) || other.MoveTo(last, tabs, 99)) return 12;
  if (!other.MoveTo(last, tabs, 1) || other.Current() != detached || tabs.Current() != last ||
      tabs.active != 1 || last->text != "preserve") return 13;
  if (!other.MoveTo(detached, tabs, 0) || !other.pages.empty() || other.active || tabs.Current() != detached) return 14;
  if (!tabs.MoveTo(third, other, 0) || tabs.Current() != detached || other.Current() != third) return 15;
  if (plumora::TabSlot({64, 232}, 63, 0) != 0 || plumora::TabSlot({64, 232}, 64, 0) != 1 ||
      plumora::TabSlot({64, 232}, 160, 80) != 2 || plumora::TabSlot({}, 12, 0)) return 16;

  // Leave, re-enter the same strip at another position, then press Escape.
  auto original = tabs;
  const auto moving = tabs.pages.back();
  const auto index = tabs.pages.size() - 1;
  plumora::TabBook<Page> floating;
  if (!tabs.MoveTo(moving, floating, 0) || !floating.MoveTo(moving, tabs, 0)) return 18;
  if (!tabs.MoveTo(moving, tabs, tabs.RestoreSlot(moving, index))) return 19;
  tabs.SelectPage(original.Current());
  if (tabs.pages != original.pages || tabs.active != original.active) return 20;
  if (!tabs.MoveTo(moving, other, 1) || !other.MoveTo(moving, tabs, tabs.RestoreSlot(moving, index))) return 21;
  if (tabs.pages != original.pages || other.Current() != third) return 22;
  if (plumora::HeldTabLeft(-12, 128, 350) != 0 ||
      plumora::HeldTabLeft(64, 222, 350) != 64 ||
      plumora::HeldTabLeft(340, 222, 350) != 128 ||
      plumora::HeldTabLeft(20, 128, 128) != 0) return 23;
  tabs.Replace();
  auto single = tabs.Current();
  if (!single || tabs.pages.size() != 1 || tabs.active != 0) return 24;
  tabs.Replace();
  if (tabs.pages.size() != 1 || tabs.Current() == single) return 25;
  tabs.Close(tabs.Current());
  if (tabs.Current()) return 26;
  tabs.Replace();
  if (!tabs.Current() || tabs.pages.size() != 1) return 27;

  // Merge a single-tab window into an empty start-page window, pull back out, or cancel.
  auto lone = tabs.Current();
  lone->text = "unsaved";
  plumora::TabBook<Page> empty_host;
  if (!tabs.MoveTo(lone, empty_host, 0) || !tabs.pages.empty() || empty_host.Current() != lone) return 28;
  if (!empty_host.MoveTo(lone, tabs, tabs.RestoreSlot(lone, 0)) || !empty_host.pages.empty() ||
      tabs.Current() != lone || lone->text != "unsaved") return 29;

  // Detach a tab into a floating window, merge into another window, re-detach, and roll back.
  tabs.Add();
  auto extra = tabs.Current();
  extra->text = "detached";
  tabs.Select(0);
  const auto active_before = tabs.Current();
  plumora::TabBook<Page> tearoff;
  if (!tabs.MoveTo(extra, tearoff, 0) || tabs.Current() != active_before || tearoff.Current() != extra) return 30;
  if (!tearoff.MoveTo(extra, empty_host, 0) || !tearoff.pages.empty() || empty_host.Current() != extra) return 31;
  if (!empty_host.MoveTo(extra, tearoff, 0) || !empty_host.pages.empty() || tearoff.Current() != extra) return 32;
  if (!tearoff.MoveTo(extra, tabs, tabs.RestoreSlot(extra, 1)) || !tearoff.pages.empty()) return 33;
  tabs.SelectPage(active_before);
  if (tabs.pages.size() != 2 || tabs.Current() != lone || tabs.pages[1] != extra || extra->text != "detached")
    return 34;
}
