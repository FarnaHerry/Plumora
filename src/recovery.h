#pragma once

#include "text_file.h"
#include "zoom.h"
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
  std::string text, original; // UTF-8 snapshots, independent of the on-disk encoding.
  Encoding encoding = Encoding::Utf8;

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
    std::string out = "Plumora/2\n";
    auto number = [&](std::size_t value) { out += std::to_string(value) + "\n"; };
    auto field = [&](const std::string& value) { number(value.size()); out += value; };
    number(active);
    number(tabs.size());
    for (const auto& t : tabs) {
      number(t.id); number(t.line); number(t.column); number(t.zoom); number(t.dirty);
      number(static_cast<std::size_t>(t.encoding));
      field(t.name); field(t.path); field(t.key); field(t.text); field(t.original);
    }
    return out;
  }

  static std::optional<Recovery> Parse(std::string_view data) {
    constexpr std::string_view header = "Plumora/2\n";
    const bool legacy = data.starts_with("Plumora/1\n");
    if ((!legacy && !data.starts_with(header)) || data.find('\0') != data.npos) return {};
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
      std::size_t dirty, encoding = 0;
      if (!number(t.id) || !t.id || t.id >= std::numeric_limits<std::size_t>::max() / 2 ||
          !ids.insert(t.id).second || !number(t.line) || !number(t.column) ||
          !number(t.zoom) || t.zoom < min_zoom || t.zoom > max_zoom || !number(dirty) || dirty > 1 ||
          (!legacy && (!number(encoding) || encoding > static_cast<std::size_t>(Encoding::Gb18030))) ||
          !field(t.name) || !field(t.path) || !field(t.key) || t.key.size() > 20 ||
          t.key.find_first_not_of("0123456789") != t.key.npos ||
          !field(t.text) || !field(t.original) || !ValidUtf8(t.text) || !ValidUtf8(t.original)) return {};
      t.encoding = static_cast<Encoding>(encoding);
      if (legacy) {
        constexpr std::string_view bom = "\xef\xbb\xbf";
        if (t.text.starts_with(bom)) {
          t.encoding = Encoding::Utf8Bom;
          t.text.erase(0, bom.size());
        }
        if (t.original.starts_with(bom)) t.original.erase(0, bom.size());
      }
      t.dirty = dirty != 0;
      result.tabs.push_back(std::move(t));
    }
    if (!data.empty()) return {};
    return result;
  }
};

enum class RestoreSource { Draft, Disk, Copy };

// Edits can remove the clues that identified a BOM-less file, for example
// leaving only ASCII in a GB18030 document. Trust the saved encoding only
// when it reproduces the exact bytes on disk.
inline std::optional<TextFile> DecodeForRestore(std::string_view bytes, TextFile baseline) {
  if (baseline.encoding != Encoding::Utf8 && baseline.Encode() == bytes) return baseline;
  return Decode(bytes);
}

inline RestoreSource Resolve(const RecoveryTab& tab, const std::optional<TextFile>& disk) {
  if (tab.name.empty()) return RestoreSource::Draft;
  if (!disk) return RestoreSource::Copy;
  if (!tab.dirty) return RestoreSource::Disk;
  if (disk->encoding != tab.encoding) return RestoreSource::Copy;
  if (disk->text == tab.text) return RestoreSource::Disk;
  return disk->text == tab.original ? RestoreSource::Draft : RestoreSource::Copy;
}

} // namespace plumora
