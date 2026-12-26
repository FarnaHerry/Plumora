#pragma once

#include <algorithm>
#include <charconv>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace plumora {

// User-facing line numbers start at one. Editor coordinates start at zero.
inline std::optional<std::size_t> LineIndex(std::string_view input, std::size_t lines) {
  if (input.empty()) return {};
  std::size_t number = 0;
  const auto end = input.data() + input.size();
  const auto result = std::from_chars(input.data(), end, number);
  if (result.ec != std::errc{} || result.ptr != end || !number || number > lines) return {};
  return number - 1;
}

struct RecentFile {
  std::string key;
  std::string location; // absolute path, or a provider display name for an opaque grant
  bool persistent = true;
  bool operator==(const RecentFile&) const = default;

  std::string Name() const { return location.substr(location.find_last_of('/') + 1); }
};

struct RecentFiles {
  static constexpr std::size_t limit = 8;
  std::vector<RecentFile> entries;
  bool operator==(const RecentFiles&) const = default;

  void Remove(const std::string& key) {
    std::erase_if(entries, [&](const auto& item) { return item.key == key; });
  }

  std::optional<RecentFile> Touch(RecentFile item) {
    Remove(item.key);
    entries.insert(entries.begin(), std::move(item));
    if (entries.size() <= limit) return {};
    auto oldest = std::move(entries.back());
    entries.pop_back();
    return oldest;
  }

  std::string Encode() const {
    std::string result;
    for (const auto& item : entries) {
      if (item.persistent && item.location.find_first_of("\r\n") == std::string::npos)
        result += item.key + "\t" + item.location + "\n";
    }
    return result;
  }

  static RecentFiles Decode(std::string_view text) {
    RecentFiles list;
    while (!text.empty() && list.entries.size() < limit) {
      const auto end = text.find('\n');
      auto row = text.substr(0, end);
      text.remove_prefix(row.size() + (end != text.npos));
      if (row.ends_with('\r')) row.remove_suffix(1);
      const auto tab = row.find('\t');
      if (!tab || tab > 20 || tab + 1 >= row.size() || row.find('\0') != row.npos) continue;
      const auto id = row.substr(0, tab);
      if (id.find_first_not_of("0123456789") != id.npos) continue;
      if (std::ranges::any_of(list.entries, [&](const auto& e) { return e.key == id; })) continue;
      list.entries.push_back({std::string(id), std::string(row.substr(tab + 1))});
    }
    return list;
  }
};

} // namespace plumora
