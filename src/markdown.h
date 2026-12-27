#pragma once

#include <huxerui/codeeditor/model.h>
#include <algorithm>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace plumora::markdown {
using huxerui::codeeditor::Document;
using huxerui::codeeditor::TextEdit;
using huxerui::codeeditor::TextPosition;
using huxerui::codeeditor::TextRange;

enum class Style { Body, H1, H2, H3, H4, H5, H6, Bullets, Numbers, Quote, Bold, Italic, Strike };

inline bool IsListOrQuote(Style style) {
  return style == Style::Bullets || style == Style::Numbers || style == Style::Quote;
}

struct Prefix {
  Style style = Style::Body;
  std::size_t indent = 0;
  std::size_t length = 0;
};

// Only ASCII markers are edited. Their byte lengths equal their UTF-16 column
// counts. Inspect a bounded prefix even on very long, unwrapped lines.
inline Prefix ReadPrefix(std::string_view text) {
  text = text.substr(0, 16);
  Prefix prefix;
  while (prefix.indent < text.size() && text[prefix.indent] == ' ') ++prefix.indent;
  const auto i = prefix.indent;
  if (i >= 4 || i == text.size()) return {};
  const auto separated = [&](std::size_t end) {
    return end == text.size() || text[end] == ' ' || text[end] == '\t';
  };
  std::size_t end = i + 1;
  if (text[i] == '#') {
    while (end < text.size() && text[end] == '#') ++end;
    if (end - i > 6 || !separated(end)) return prefix;
    prefix.style = static_cast<Style>(end - i);
  } else if (text[i] == '>') {
    prefix.style = Style::Quote;
  } else if ((text[i] == '-' || text[i] == '+' || text[i] == '*') && separated(end)) {
    prefix.style = Style::Bullets;
  } else if (text[i] >= '0' && text[i] <= '9') {
    while (end < text.size() && text[end] >= '0' && text[end] <= '9') ++end;
    if (end - i > 9 || end == text.size() || (text[end] != '.' && text[end] != ')')
        || !separated(end + 1)) return prefix;
    ++end;
    prefix.style = Style::Numbers;
  } else return prefix;
  prefix.length = end - i + (end < text.size() && separated(end));
  return prefix;
}

inline Prefix ReadPrefix(const Document& doc, std::size_t line) {
  return ReadPrefix(doc.GetLineSlice(line, 0, 16));
}

struct Format {
  TextRange selection;
  std::vector<TextEdit> edits;
};

inline Format Block(const Document& doc, TextRange range, Style style) {
  // An end at column zero does not include that next line.
  const auto last = range.end.line - (range.end.line > range.start.line && range.end.column == 0);
  const bool multiple = last != range.start.line;
  const auto skip = [&](std::size_t i) { return multiple && doc.GetLineColumns(i) == 0; };
  if (IsListOrQuote(style)) {
    bool all = true;
    for (auto i = range.start.line; i <= last && all; ++i)
      if (!skip(i)) all = ReadPrefix(doc, i).style == style;
    if (all) style = Style::Body;
  }
  Format result{range, {}};
  std::size_t number = 1;
  for (auto i = range.start.line; i <= last; ++i) {
    if (skip(i)) continue;
    const auto old = ReadPrefix(doc, i);
    if (old.style == style && style != Style::Numbers) continue;
    std::string marker;
    if (style >= Style::H1 && style <= Style::H6)
      marker = std::string(static_cast<std::size_t>(style), '#') + " ";
    else if (style == Style::Bullets) marker = "- ";
    else if (style == Style::Numbers) marker = std::to_string(number++) + ". ";
    else if (style == Style::Quote) marker = "> ";
    const auto end = old.indent + old.length;
    if (old.style == style && doc.GetLineSlice(i, old.indent, old.length) == marker) continue;
    auto shift = [&](TextPosition& pos) {
      if (pos.line != i || pos.column < old.indent) return;
      pos.column = old.indent + marker.size() + std::max(pos.column, end) - end;
    };
    if (range.isCollapsed() || range.start.column != 0) shift(result.selection.start);
    shift(result.selection.end);
    result.edits.push_back({{{i, old.indent}, {i, end}}, std::move(marker)});
  }
  return result;
}

// Insert/remove only the delimiters. Leave the selected bytes (including line
// endings) untouched, and keep the content selected for a second toggle.
inline Format Inline(const Document& doc, TextRange range, std::string_view marker) {
  auto [a, b] = range;
  // Selecting a whole heading/list item should not hide its block marker
  // inside emphasis. Keep a selected final line break outside the delimiters.
  if (b.line > a.line && b.column == 0) {
    --b.line;
    b.column = doc.GetLineColumns(b.line);
  }
  if (a.column == 0 && a != b) {
    const auto prefix = ReadPrefix(doc, a.line);
    const TextPosition content{a.line, prefix.indent + prefix.length};
    if (content <= b) a = content;
  }
  const auto n = marker.size();
  const bool same = a.line == b.line;
  const auto match = [&](std::size_t line, std::size_t column) {
    return doc.GetLineSlice(line, column, n) == marker;
  };
  const bool outside = a.column >= n && match(a.line, a.column - n) && match(b.line, b.column);
  if (outside) {
    a.column -= n;
    b.column += n;
  }
  if (outside || ((!same || b.column >= a.column + 2 * n) && b.column >= n &&
                  match(a.line, a.column) && match(b.line, b.column - n))) {
    const TextPosition left{a.line, a.column + n}, right{b.line, b.column - n};
    if (left == right) return {{a, a}, {{{a, b}, ""}}};
    return {{a, {b.line, right.column - (same ? n : 0)}}, {{{a, left}, ""}, {{right, b}, ""}}};
  }
  const TextPosition start{a.line, a.column + n};
  const std::string token(marker);
  if (a == b) return {{start, start}, {{{a, a}, token + token}}};
  return {{start, {b.line, b.column + (same ? n : 0)}}, {{{a, a}, token}, {{b, b}, token}}};
}

inline Format Plan(const Document& doc, TextRange range, Style style) {
  range = range.normalized();
  switch (style) {
    case Style::Bold: return Inline(doc, range, "**");
    case Style::Italic: return Inline(doc, range, "_");
    case Style::Strike: return Inline(doc, range, "~~");
    default: return Block(doc, range, style);
  }
}

} // namespace plumora::markdown
