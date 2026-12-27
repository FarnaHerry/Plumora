#pragma once

#include <algorithm>
#include <cstddef>
#include <memory>
#include <utility>
#include <vector>

namespace plumora {

// A page's identity is independent of its position. Erasing a tab never copies
// the remaining text buffers, controller bindings, or histories.
template<class Page>
struct TabBook {
  using Ptr = std::shared_ptr<Page>;
  std::vector<Ptr> pages;
  std::size_t active = 0;
  // All books in a UI session share one identity space, including detached windows.
  inline static std::size_t next_id = 1;

  Ptr Current() const { return pages.empty() ? nullptr : pages.at(active); }

  template<class... Args>
  void Add(Args&&... args) {
    pages.push_back(std::make_shared<Page>(next_id++, std::forward<Args>(args)...));
    active = pages.size() - 1;
  }

  // Construct the new document before releasing the current one.
  template<class... Args>
  void Replace(Args&&... args) {
    auto page = std::make_shared<Page>(next_id++, std::forward<Args>(args)...);
    pages.assign(1, std::move(page));
    active = 0;
  }

  void Select(std::size_t index) {
    if (index < pages.size()) active = index;
  }

  void SelectPage(const Ptr& page) {
    const auto it = std::find(pages.begin(), pages.end(), page);
    if (it != pages.end()) active = static_cast<std::size_t>(it - pages.begin());
  }

  // A canceled drag returns to a page index, while MoveTo expects the
  // insertion gap before removing a page already in this strip.
  std::size_t RestoreSlot(const Ptr& page, std::size_t index) const {
    const auto it = std::find(pages.begin(), pages.end(), page);
    if (it != pages.end() && static_cast<std::size_t>(it - pages.begin()) < index) ++index;
    return std::min(index, pages.size());
  }

  void Cycle(bool backwards) {
    if (!pages.empty()) active = (active + (backwards ? pages.size() - 1 : 1)) % pages.size();
  }

  // slot is a gap in the original strip, before removing the source page.
  bool MoveTo(Ptr page, TabBook& target, std::size_t slot) {
    const auto it = std::find(pages.begin(), pages.end(), page);
    if (it == pages.end() || slot > target.pages.size()) return false;
    const auto from = static_cast<std::size_t>(it - pages.begin());
    if (this == &target) {
      if (slot > from) --slot;
      if (from < slot) std::rotate(it, it + 1, pages.begin() + slot + 1);
      if (from > slot) std::rotate(pages.begin() + slot, it, it + 1);
    } else {
      if (std::find(target.pages.begin(), target.pages.end(), page) != target.pages.end()) return false;
      target.pages.insert(target.pages.begin() + slot, page);
      Erase(from);
    }
    target.active = slot;
    return true;
  }

  void Close(const Ptr& page) {
    const auto it = std::find(pages.begin(), pages.end(), page);
    if (it == pages.end()) return;
    Erase(static_cast<std::size_t>(it - pages.begin()));
  }

 private:
  void Erase(std::size_t index) {
    if (index < active) --active;
    pages.erase(pages.begin() + index);
    if (active && active == pages.size()) --active;
  }
};

// Midpoints and scroll offset are in logical pixels, independent of display scale.
inline std::size_t TabSlot(const std::vector<float>& centers, float x, float scroll) {
  return std::upper_bound(centers.begin(), centers.end(), x + scroll) - centers.begin();
}

// The trailing new-tab button is outside the range of draggable tabs.
inline float HeldTabLeft(float requested, float width, float tabs_width) {
  return std::clamp(requested, 0.0F, std::max(0.0F, tabs_width - width));
}

} // namespace plumora
