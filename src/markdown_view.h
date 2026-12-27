#pragma once

#include "markdown.h"
#include <huxerui/codeeditor/providers.h>
#include <huxerui/codeeditor/theme.h>
#include <md4c.h>
#include <cstdint>
#include <optional>

namespace plumora::markdown {
namespace ce = huxerui::codeeditor;

// The low three bits match CodeEditor's bold, italic and strike flags.
enum Ink : std::uint8_t {
  Plain = 0, Heading = 8, Code = 56, Quoted = 64, Link = 72,
  Concealed = 80, Marker, Bullet, Bar, TaskBox, CheckedBox
};
constexpr std::uint32_t style_base = 512;
using Spans = ce::LineDecorations<ce::StyleSpan>;

inline void RegisterStyles(ce::EditorTheme& theme, huxerui::Color text, huxerui::Color muted,
                           huxerui::Color accent, huxerui::Color code_background) {
  const auto clear = huxerui::Color::Transparent();
  auto& styles = theme.text_styles;
  for (int id = 1; id < Concealed; ++id) {
    const int tone = id & ~7;
    int flags = id & 7;
    if (tone >= Heading && tone < Code) flags |= (tone / Heading) * ce::FONT_STYLE_HEADING_UNIT;
    if (tone == Code) flags |= ce::FONT_STYLE_MONOSPACE;
    const auto foreground = tone == Link ? accent : tone == Quoted ? muted : text;
    styles[style_base + id] = {foreground, tone == Code ? code_background : clear, flags};
  }
  styles[style_base + Concealed] = {text, clear, ce::FONT_STYLE_CONCEALED};
  styles[style_base + Marker] = {muted};
  styles[style_base + Bullet] = {accent, clear, ce::FONT_STYLE_BULLET};
  styles[style_base + Bar] = {accent, clear, ce::FONT_STYLE_QUOTE_BAR};
  styles[style_base + TaskBox] = {muted, clear, ce::FONT_STYLE_TASK};
  styles[style_base + CheckedBox] = {accent, clear, ce::FONT_STYLE_CHECKED};
}

// MD4C reports byte offsets. Keep a parallel style buffer and convert just
// the styled runs to the editor's UTF-16 columns, never rewriting the text.
class Presentation {
  std::string_view source;
  std::vector<std::uint8_t> ink;
  int bold = 0, italic = 0, strike = 0, links = 0, quotes = 0;
  unsigned level = 0;

  void Paint(std::size_t first, std::size_t end, std::uint8_t value) {
    if (first < end && end <= ink.size())
      std::fill(ink.begin() + first, ink.begin() + end, value);
  }

  void Block(MD_BLOCKTYPE type, void* detail, bool enter) {
    if (type == MD_BLOCK_H)
      level = enter ? static_cast<MD_BLOCK_H_DETAIL*>(detail)->level : 0;
    if (type == MD_BLOCK_QUOTE) quotes += enter ? 1 : -1;
    if (type == MD_BLOCK_LI && enter) {
      const auto& item = *static_cast<MD_BLOCK_LI_DETAIL*>(detail);
      if (!item.is_task) return;
      const auto at = item.task_mark_offset;
      if (at > 0 && at + 1 < ink.size()) {
        ink[at - 1] = ink[at + 1] = Concealed;
        ink[at] = item.task_mark == ' ' ? TaskBox : CheckedBox;
      }
    }
  }

  void InlineMark(MD_SPANTYPE type, int direction) {
    if (type == MD_SPAN_STRONG) bold += direction;
    if (type == MD_SPAN_EM) italic += direction;
    if (type == MD_SPAN_DEL) strike += direction;
    if (type == MD_SPAN_A || type == MD_SPAN_IMG) links += direction;
  }

  void Text(MD_TEXTTYPE type, const char* data, std::size_t size) {
    // Synthetic line breaks and expanded whitespace need not point into source.
    const auto pos = reinterpret_cast<std::uintptr_t>(data) - reinterpret_cast<std::uintptr_t>(source.data());
    if (pos >= source.size() || size > source.size() - pos) return;
    const unsigned tone = type == MD_TEXT_CODE ? Code : links ? Link :
        level ? Heading * level : quotes ? Quoted : Plain;
    const auto value = tone | ce::packFontStyle(bold || level, italic, strike);
    if (value) Paint(pos, pos + size, static_cast<std::uint8_t>(value));
  }

  bool Parse() {
    MD_PARSER parser{};
    parser.flags = MD_FLAG_STRIKETHROUGH | MD_FLAG_TASKLISTS | MD_FLAG_NOHTML;
    parser.enter_block = [](MD_BLOCKTYPE type, void* arg, void* self) {
      static_cast<Presentation*>(self)->Block(type, arg, true);
      return 0;
    };
    parser.leave_block = [](MD_BLOCKTYPE type, void* arg, void* self) {
      static_cast<Presentation*>(self)->Block(type, arg, false);
      return 0;
    };
    parser.enter_span = [](MD_SPANTYPE type, void*, void* self) {
      static_cast<Presentation*>(self)->InlineMark(type, 1);
      return 0;
    };
    parser.leave_span = [](MD_SPANTYPE type, void*, void* self) {
      static_cast<Presentation*>(self)->InlineMark(type, -1);
      return 0;
    };
    parser.text = [](MD_TEXTTYPE type, const char* data, MD_SIZE size, void* self) {
      static_cast<Presentation*>(self)->Text(type, data, size);
      return 0;
    };
    parser.delimiter = [](char ch, MD_OFFSET begin, MD_OFFSET end, void* self) {
      if (std::string_view("*_~`[!]").find(ch) != std::string_view::npos)
        static_cast<Presentation*>(self)->Paint(begin, end, Concealed);
    };
    return md_parse(source.data(), static_cast<MD_SIZE>(source.size()), &parser, this) == 0;
  }

  void Line(Spans& result, std::size_t line, std::size_t start, std::size_t end) {
    const auto text = source.substr(start, end - start);
    const auto prefix = ReadPrefix(text);
    const auto at = start + prefix.indent;
    // MD4C emits code contents but omits fence lines. Leave literal runs in
    // code and inline backtick spans alone, and retain the language label.
    if (at < end && ink[at] == Plain && (source[at] == '`' || source[at] == '~')) {
      auto after = at;
      while (after < end && source[after] == source[at]) ++after;
      if (after - at >= 3 && (source[at] == '~' || source.find('`', after) >= end)) {
        Paint(at, after, Concealed);
        Paint(after, end, Marker);
      }
    }
    if (prefix.length && at < end && (ink[at] & ~7) != Code) {
      if (prefix.style >= Style::H1 && prefix.style <= Style::H6) {
        if (source[at + prefix.length - 1] != '#') Paint(at, at + prefix.length, Concealed);
      } else if (prefix.style == Style::Quote) {
        ink[at] = Bar;
      } else if (prefix.style == Style::Bullets) {
        auto box = at + 1;
        while (box < end && (source[box] == ' ' || source[box] == '\t')) ++box;
        if (box + 1 < end && (ink[box + 1] == TaskBox || ink[box + 1] == CheckedBox))
          Paint(at, box, Concealed);
        else
          ink[at] = Bullet;
      } else if (prefix.style == Style::Numbers) {
        Paint(at, at + prefix.length, Marker);
      }
    }
    std::uint32_t column = 0;
    for (auto i = start; i < end;) {
      const auto value = ink[i];
      const auto first = column;
      do {
        const auto ch = static_cast<unsigned char>(source[i++]);
        if ((ch & 0xc0) != 0x80) column += ch >= 0xf0 ? 2 : 1;
      } while (i < end && ink[i] == value);
      if (value && column > first)
        result[line].push_back({first, column - first, style_base + value});
    }
  }

 public:
  explicit Presentation(std::string_view text) : source(text), ink(text.size()) {}

  Spans Render(std::size_t first_line = 0) {
    Spans result;
    if (source.empty() || !Parse()) return result;
    for (std::size_t start = 0; start < source.size(); ++first_line) {
      auto end = source.find_first_of("\r\n", start);
      if (end == source.npos) end = source.size();
      Line(result, first_line, start, end);
      start = end + 1;
      if (start < source.size() && source[end] == '\r' && source[start] == '\n') ++start;
    }
    return result;
  }
};

class LiveMarkdown final : public ce::DecorationProvider {
  Spans spans;
  std::optional<std::uint64_t> revision;
  std::uint64_t generation = 0;
  std::size_t first = 0, last = 0;

 public:
  std::set<ce::DecorationType> GetCapabilities() const override {
    return {ce::DecorationType::SyntaxHighlight};
  }
  ce::DecorationTrigger GetTriggers() const override {
    return ce::DecorationTrigger::TextChange | ce::DecorationTrigger::ViewportChange |
           ce::DecorationTrigger::CursorChange;
  }

  huxerui::Task<void> ProvideDecorations(ce::DecorationContext ctx, ce::DecorationReceiver receiver) override {
    if (receiver.IsCancelled() || !ctx.total_line_count || ctx.requested_line_range.isEmpty()) co_return;
    const auto begin = static_cast<std::size_t>(ctx.requested_line_range.start);
    const auto end = static_cast<std::size_t>(ctx.requested_line_range.end);
    if (revision != ctx.text_revision || generation != ctx.document_generation || begin < first || end > last) {
      revision = ctx.text_revision;
      generation = ctx.document_generation;
      // Keep work bounded for logs and large plain-text files. Never style a
      // partial long line as if it were a complete Markdown paragraph.
      constexpr std::size_t budget = 256 * 1024;
      const bool large = ctx.document.GetByteLength() > budget;
      first = large && begin > 64 ? begin - 64 : 0;
      last = large ? std::min(end + 32, ctx.total_line_count - 1) : ctx.total_line_count - 1;
      std::string text;
      if (!large) text = ctx.document.GetText();
      else {
        for (auto n = first; n <= last; ++n) {
          if (ctx.document.GetLineColumns(n) <= 16384) text += ctx.document.GetLineText(n);
          text += '\n';
          if (text.size() > budget) { text.clear(); break; }
        }
      }
      spans = Presentation(text).Render(first);
    }
    ce::DecorationResult result;
    result.syntax_spans.mode = ce::ApplyMode::ReplaceRange;
    for (auto it = spans.lower_bound(begin); it != spans.end() && it->first <= end; ++it) {
      auto& line = result.syntax_spans.values[it->first] = it->second;
      // Expose a delimiter while the caret is inside it so keyboard editing
      // never leaves a multi-character token completely invisible.
      if (it->first == ctx.cursor_position.line) {
        for (auto& span : line)
          if (span.style_id == style_base + Concealed && span.column < ctx.cursor_position.column &&
              ctx.cursor_position.column < span.column + span.length)
            span.style_id = style_base + Marker;
      }
    }
    receiver.Accept(std::move(result));
    co_return;
  }
};
} // namespace plumora::markdown
