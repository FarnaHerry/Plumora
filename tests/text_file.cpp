#include "text_file.h"
#include "recovery.h"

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
  using namespace plumora;
  Recovery session{1, {{3, 0, 0, 100, false},
                       {8, 2, 5, 125, true, "笔记.txt", "/a\tb", "78", "\xEF\xBB\xBF内容\r\n🪶", "before"},
                       {1, 1, 0, 100, true, "", "", "", "draft\n\n"}}};
  const auto encoded = session.Encode();
  if (Recovery::Parse(encoded) != session) return 10;
  auto mobile = session;
  auto drafts = mobile.TakeInactiveDrafts();
  if (mobile.active != 0 || mobile.tabs.size() != 1 || mobile.tabs.front() != session.tabs[1] ||
      drafts.size() != 1 || drafts.front() != session.tabs[2]) return 16;
  mobile = session;
  mobile.active = 0;
  drafts = mobile.TakeInactiveDrafts();
  if (drafts.size() != 2 || drafts[0].bytes != session.tabs[1].bytes || !drafts[0].dirty ||
      !drafts[0].key.empty() || !drafts[0].path.empty() || !drafts[0].original.empty() ||
      !mobile.TakeInactiveDrafts().empty()) return 17;
  for (std::size_t i = 0; i < encoded.size(); ++i)
    if (Recovery::Parse(std::string_view(encoded).substr(0, i))) return 11;
  if (Recovery::Parse(encoded + "junk") || Recovery::Parse("Plumora/1\n0\n18446744073709551616\n")) return 12;
  auto& file = session.tabs[1];
  if (Resolve(file, "before") != RestoreSource::Draft || Resolve(file, "changed") != RestoreSource::Copy ||
      Resolve(file, {}) != RestoreSource::Copy || Resolve(file, file.bytes) != RestoreSource::Disk ||
      Resolve(session.tabs[2], {}) != RestoreSource::Draft) return 13;
  file.dirty = false;
  if (Resolve(file, "changed") != RestoreSource::Disk) return 14;
  file.id = 3;
  if (Recovery::Parse(session.Encode())) return 15;
  return 0;
}
