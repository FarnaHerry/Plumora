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
  if (tabs.pages.size() != 1 || tabs.Current() != last || last->text != "preserve") return 5;
  tabs.Close(middle);
  if (tabs.Current() != last) return 6;
}
