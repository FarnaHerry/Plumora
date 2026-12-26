#include "navigation.h"

int main() {
  using namespace plumora;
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
