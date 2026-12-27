#include "markdown_view.h"
#include <iostream>

using namespace plumora::markdown;

int main() {
  int failures = 0;
  auto check = [&](bool ok, const char* name) {
    if (!ok) {
      ++failures;
      std::cerr << "Failed: " << name << '\n';
    }
  };
  const Document doc("  ## 你好😀\r\n\r\n- two\r\n#tag");
  check(ReadPrefix(doc, 0).style == Style::H2 && ReadPrefix(doc, 3).style == Style::Body,
        "recognize headings but leave hashtags alone");
  check(ReadPrefix(Document("####### seven"), 0).style == Style::Body, "heading limit");
  check(ReadPrefix(Document("    # code"), 0).style == Style::Body, "indented code");
  check(Plan(doc, {{0, 9}, {0, 9}}, Style::H2).edits.empty(), "heading is idempotent");
  const auto h6 = Plan(doc, {{0, 9}, {0, 9}}, Style::H6);
  check(h6.edits == std::vector<TextEdit>{{{{0, 2}, {0, 5}}, "###### "}} &&
        h6.selection == TextRange{{0, 13}, {0, 13}}, "indentation and UTF-16 caret");
  const auto body = Plan(doc, {{0, 3}, {0, 9}}, Style::Body);
  check(body.edits == std::vector<TextEdit>{{{{0, 2}, {0, 5}}, ""}} &&
        body.selection == TextRange{{0, 2}, {0, 6}}, "restore body with start inside marker");
  const auto list = Plan(doc, {{3, 0}, {0, 0}}, Style::Numbers);
  check(list.edits == std::vector<TextEdit>{{{{0, 2}, {0, 5}}, "1. "}, {{{2, 0}, {2, 2}}, "2. "}} &&
        list.selection == TextRange{{0, 0}, {3, 0}}, "reverse selection, skip blank line and end boundary");
  check(Plan(Document("1) one\n23. two"), {{0, 0}, {1, 7}}, Style::Numbers).edits ==
        std::vector<TextEdit>{{{{0, 0}, {0, 3}}, ""}, {{{1, 0}, {1, 4}}, ""}}, "toggle numbered list");
  check(Plan(Document("> x\n>y"), {{0, 0}, {1, 2}}, Style::Quote).edits ==
        std::vector<TextEdit>{{{{0, 0}, {0, 2}}, ""}, {{{1, 0}, {1, 1}}, ""}}, "toggle quotes");
  check(Plan(Document(""), {}, Style::Bullets).edits ==
        std::vector<TextEdit>{{{}, "- "}}, "start list in empty document");
  const auto bold = Plan(doc, {{0, 7}, {0, 9}}, Style::Bold);
  const auto full = Plan(doc, {{0, 0}, {1, 0}}, Style::Bold);
  check(full.edits == std::vector<TextEdit>{{{{0, 5}, {0, 5}}, "**"}, {{{0, 9}, {0, 9}}, "**"}},
        "whole-line bold preserves heading and CRLF");
  check(bold.edits == std::vector<TextEdit>{{{{0, 7}, {0, 7}}, "**"}, {{{0, 9}, {0, 9}}, "**"}} &&
        bold.selection == TextRange{{0, 9}, {0, 11}}, "wrap emoji");
  const Document marked("**😀**");
  const auto remove = Plan(marked, {{0, 2}, {0, 4}}, Style::Bold);
  check(remove.edits == std::vector<TextEdit>{{{{0, 0}, {0, 2}}, ""}, {{{0, 4}, {0, 6}}, ""}} &&
        remove.selection == TextRange{{0, 0}, {0, 2}} &&
        remove.edits == Plan(marked, {{0, 0}, {0, 6}}, Style::Bold).edits, "unwrap inside or outside");
  const auto italic = Plan(Document(""), {}, Style::Italic);
  check(italic.edits == std::vector<TextEdit>{{{}, "__"}} &&
        italic.selection == TextRange{{0, 1}, {0, 1}} &&
        Plan(Document("__"), italic.selection, Style::Italic).edits ==
        std::vector<TextEdit>{{{{0, 0}, {0, 2}}, ""}}, "empty inline toggle");
  const auto strike = Plan(doc, {{0, 5}, {2, 5}}, Style::Strike);
  check(strike.selection == TextRange{{0, 7}, {2, 5}} && strike.edits.size() == 2 &&
        strike.edits.back().new_text == "~~", "multiline selection");
  const auto rendered = Presentation("## 中文😀\r\n\r\n**粗** _斜_ ~~删~~ `*x*`\n\n"
                                     "- [x] done\n- [ ] todo\n\n> quote\n\n[文](https://example.org)").Render(2);
  const auto style = [&](std::size_t line, unsigned column) {
    const auto it = rendered.find(line);
    if (it != rendered.end())
      for (auto span : it->second)
        if (column >= span.column && column < span.column + span.length) return span.style_id - style_base;
    return 0U;
  };
  check(style(2, 0) == Concealed && style(2, 6) == 2 * Heading + ce::FONT_STYLE_BOLD &&
        style(2, 7) == Plain, "heading and UTF-16 emoji columns");
  check(style(4, 0) == Concealed && style(4, 2) == ce::FONT_STYLE_BOLD && style(4, 4) == Concealed &&
        style(4, 7) == ce::FONT_STYLE_ITALIC && style(4, 12) == ce::FONT_STYLE_STRIKETHROUGH,
        "inline formatting");
  check(style(4, 16) == Concealed && style(4, 17) == Code, "literal stars inside code");
  check(style(6, 0) == Concealed && style(6, 3) == CheckedBox && style(7, 3) == TaskBox, "task lists");
  check(Presentation("- item").Render().at(0).front().style_id == style_base + Bullet, "normal bullet");
  check(style(9, 0) == Bar && style(9, 2) == Quoted, "quotation");
  check(style(11, 0) == Concealed && style(11, 1) == Link && style(11, 8) == Concealed, "link label");
  check(Presentation("**not closed").Render().empty() && Presentation(R"(\*escaped\*)").Render().empty(),
        "keep unmatched and escaped punctuation");
  const auto fenced = Presentation("```cpp\n# **raw**\n```").Render();
  check(fenced.at(0).front().style_id == style_base + Concealed &&
        fenced.at(0).back().style_id == style_base + Marker &&
        fenced.at(1).front().style_id == style_base + Code &&
        fenced.at(2).front().style_id == style_base + Concealed, "literal block and language label");
  check(Presentation("#").Render().empty(), "keep a lone hash visible while typing");
  return failures ? 1 : 0;
}
