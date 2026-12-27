#pragma once

#include "text_file.h"
#include <charconv>
#include <cstddef>
#include <limits>
#include <set>
#include <utility>
#include <vector>

namespace plumora {

struct RecoveryTab {
  std::size_t id = 0, line = 0, column = 0, zoom = 100;
  bool dirty = false;
  std::string name, path, key;
  std::string bytes;    // UTF-8, including any original BOM.
  std::string original; // Base revision for a modified file, never a write destination.

  bool operator==(const RecoveryTab&) const = default;
};

struct Recovery {
  std::size_t active = 0;
  std::vector<RecoveryTab> tabs;
  bool operator==(const Recovery&) const = default;

  // Older mobile sessions may have several unsaved documents. Only mount the
  // active one. Keep the others as recoverable copies without write access.
  std::vector<RecoveryTab> TakeInactiveDrafts() {
    std::vector<RecoveryTab> drafts;
    if (tabs.size() < 2) return drafts;
    auto current = std::move(tabs.at(active));
    for (std::size_t i = 0; i < tabs.size(); ++i) {
      auto& tab = tabs[i];
      if (i == active || !tab.dirty) continue;
      tab.path.clear();
      tab.key.clear();
      tab.original.clear();
      drafts.push_back(std::move(tab));
    }
    tabs.clear();
    tabs.push_back(std::move(current));
    active = 0;
    return drafts;
  }

  // Length-prefix each field so paths, empty drafts, CRLF and multiline text
  // round-trip without escaping. Never allocate from an unchecked length.
  std::string Encode() const {
    std::string out = "Plumora/1\n";
    auto number = [&](std::size_t value) { out += std::to_string(value) + "\n"; };
    auto field = [&](const std::string& value) { number(value.size()); out += value; };
    number(active);
    number(tabs.size());
    for (const auto& t : tabs) {
      number(t.id); number(t.line); number(t.column); number(t.zoom); number(t.dirty);
      field(t.name); field(t.path); field(t.key); field(t.bytes); field(t.original);
    }
    return out;
  }

  static std::optional<Recovery> Parse(std::string_view data) {
    constexpr std::string_view header = "Plumora/1\n";
    if (!data.starts_with(header) || data.find('\0') != data.npos) return {};
    data.remove_prefix(header.size());
    auto number = [&](std::size_t& n) {
      auto end = data.find('\n');
      if (end == data.npos || end == 0) return false;
      auto last = data.data() + end;
      const auto result = std::from_chars(data.data(), last, n);
      if (result.ec != std::errc{} || result.ptr != last) return false;
      data.remove_prefix(end + 1);
      return true;
    };
    auto field = [&](std::string& value) {
      std::size_t size;
      if (!number(size) || size > data.size()) return false;
      value.assign(data.substr(0, size));
      data.remove_prefix(size);
      return true;
    };
    Recovery result;
    std::set<std::size_t> ids;
    std::size_t count;
    if (!number(result.active) || !number(count) || result.active >= count) return {};
    while (count--) {
      RecoveryTab t;
      std::size_t dirty;
      if (!number(t.id) || !t.id || t.id >= std::numeric_limits<std::size_t>::max() / 2 ||
          !ids.insert(t.id).second || !number(t.line) || !number(t.column) ||
          !number(t.zoom) || t.zoom < 75 || t.zoom > 500 || !number(dirty) || dirty > 1 ||
          !field(t.name) || !field(t.path) || !field(t.key) || t.key.size() > 20 ||
          t.key.find_first_not_of("0123456789") != t.key.npos ||
          !field(t.bytes) || !field(t.original) || !Decode(t.bytes) || !Decode(t.original)) return {};
      t.dirty = dirty != 0;
      result.tabs.push_back(std::move(t));
    }
    if (!data.empty()) return {};
    return result;
  }
};

enum class RestoreSource { Draft, Disk, Copy };

inline RestoreSource Resolve(const RecoveryTab& tab, std::optional<std::string_view> disk) {
  if (tab.name.empty()) return RestoreSource::Draft;
  if (!disk) return RestoreSource::Copy;
  if (!tab.dirty || *disk == tab.bytes) return RestoreSource::Disk;
  return *disk == tab.original ? RestoreSource::Draft : RestoreSource::Copy;
}

} // namespace plumora
