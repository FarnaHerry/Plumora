#include "text_file.h"

int main() {
  using plumora::Decode;
  for (const auto* sample : {"", "\xEF\xBB\xBF", "\xEF\xBB\xBF中文\t🪶\r\n\n", "a\nb\r\nc\rd", "x  "}) {
    auto result = Decode(sample);
    if (!result || result->Encode() != sample) return 1;
  }
  for (const auto* invalid : {"\xFF\xFE", "\xC0\x80", "\xE0\x80\x80", "\xED\xA0\x80", "\xF4\x90\x80\x80", "\xF0\x9F"}) {
    if (Decode(invalid)) return 2;
  }
  if (Decode(std::string_view("a\0b", 3))) return 3;
  using plumora::TextStats;
  using E = TextStats::Endings;
  TextStats stats("羽🪶\r\nhello");
  if (stats.characters != 7 || stats.LineEndings(1) != E::CRLF) return 4;
  if (!stats.Replace("羽", "abc\n") || stats.LineEndings(2) != E::Mixed) return 5;
  if (stats != TextStats("abc\n🪶\r\nhello")) return 6;
  if (!stats.Replace("\r", "") || stats.LineEndings(2) != E::LF) return 7;
  if (stats.Replace("\r", "x")) return 8;
  if (TextStats("a\rb").LineEndings(1) != E::CR || TextStats().LineEndings(0) != E::None) return 9;
  return 0;
}
