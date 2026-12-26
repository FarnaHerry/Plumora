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
  return 0;
}
