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
  std::size_t next_id = 1;

  Ptr Current() const { return pages.at(active); }

  template<class... Args>
  void Add(Args&&... args) {
    pages.push_back(std::make_shared<Page>(next_id++, std::forward<Args>(args)...));
    active = pages.size() - 1;
  }

  void Select(std::size_t index) {
    if (index < pages.size()) active = index;
  }

  void Cycle(bool backwards) {
    if (!pages.empty()) active = (active + (backwards ? pages.size() - 1 : 1)) % pages.size();
  }

  void Close(const Ptr& page) {
    const auto it = std::find(pages.begin(), pages.end(), page);
    // The window owns last-tab confirmation. Keep its document alive until the host closes.
    if (it == pages.end() || pages.size() == 1) return;
    if (static_cast<std::size_t>(it - pages.begin()) < active) --active;
    pages.erase(it);
    active = std::min(active, pages.size() - 1);
  }
};

} // namespace plumora
