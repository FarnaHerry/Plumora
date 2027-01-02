#include "text_file.h"
#include "recovery.h"
#include <tuple>

namespace {
using namespace plumora;
using namespace std::string_view_literals;
using F = Encoding;

bool RoundTrip(std::string_view bytes, F encoding, std::string_view text) {
  auto file = Decode(bytes);
  return file && file->encoding == encoding && file->text == text && file->Encode() == bytes &&
         !EncodingName(encoding).empty();
}

bool WideText() {
  constexpr auto le16 = "A\0\x2d\x4e\x3e\xd8\xb6\xde\r\0\n\0"sv;
  constexpr auto be16 = "\0A\x4e\x2d\xd8\x3e\xde\xb6\0\r\0\n"sv;
  constexpr auto le32 = "A\0\0\0\x2d\x4e\0\0\xb6\xfa\x01\0\r\0\0\0\n\0\0\0"sv;
  constexpr auto be32 = "\0\0\0A\0\0\x4e\x2d\0\x01\xfa\xb6\0\0\0\r\0\0\0\n"sv;
  for (const auto& [bytes, signature, bare, marked] : {
           std::tuple{le16, "\xff\xfe"sv, F::Utf16LE, F::Utf16LEBom},
           std::tuple{be16, "\xfe\xff"sv, F::Utf16BE, F::Utf16BEBom},
           std::tuple{le32, "\xff\xfe\0\0"sv, F::Utf32LE, F::Utf32LEBom},
           std::tuple{be32, "\0\0\xfe\xff"sv, F::Utf32BE, F::Utf32BEBom}}) {
    if (!RoundTrip(signature, marked, "") ||
        !RoundTrip(bytes, bare, "A中🪶\r\n") ||
        !RoundTrip(std::string(signature) + std::string(bytes), marked, "A中🪶\r\n")) return false;
  }
  return RoundTrip("\x2d\x4e\0\0\x87\x65\0\0"sv, F::Utf32LE, "中文") &&
         RoundTrip("A\0\r\0B\0\n\0"sv, F::Utf16LE, "A\rB\n");
}

bool ChineseText() {
  if (!RoundTrip("\xd6\xd0\xce\xc4\xb2\xe2\xca\xd4", F::Gb18030, "中文测试") ||
      !RoundTrip("\x81\x40\x81\x41", F::Gb18030, "丂丄") ||
      !RoundTrip("\x81\x39\xee\x39\x81\x39\xef\x30", F::Gb18030, "㐀㐁") ||
      !RoundTrip("\x90\x30\x81\x30\xe3\x32\x9a\x35", F::Gb18030, "\U00010000\U0010ffff") ||
      !RoundTrip("\xc3\xa9", F::Utf8, "é")) return false;
  auto file = Decode("\xd6\xd0\xce\xc4");
  if (!file) return false;
  file->text += "🪶\r\n";
  return file->Encode() == "\xd6\xd0\xce\xc4\x95\x30\xf7\x32\r\n";
}

bool ManualEncoding() {
  // The same two bytes are valid in both encodings. A manual choice must
  // override detection without changing the underlying bytes.
  constexpr auto ambiguous = "\xc3\xa9"sv;
  auto chinese = Decode(ambiguous, F::Gb18030);
  if (!chinese || chinese->text != "茅" || chinese->encoding != F::Gb18030 ||
      chinese->Encode() != ambiguous || Decode("\xd6\xd0", F::Utf8)) return false;
  auto short_pair = Decode("\x81\x40", F::Gb18030);
  if (!short_pair || short_pair->text != "丂") return false;
  for (auto encoding : {F::Utf8, F::Utf8Bom, F::Utf16LE, F::Utf16BE, F::Utf32LE, F::Utf32BE,
                        F::Utf16LEBom, F::Utf16BEBom, F::Utf32LEBom, F::Utf32BEBom, F::Gb18030}) {
    for (const auto* text : {"", "A", "中文", "🪶\r\n文"}) {
      auto bytes = TextFile{text, encoding}.Encode();
      if (!bytes) return false;
      auto reopened = Decode(*bytes, WithoutBom(encoding));
      if (!reopened || reopened->encoding != encoding || reopened->text != text ||
          reopened->Encode() != bytes) return false;
    }
  }
  return !Decode("\xff\xfe\x41\0"sv, F::Utf16BE) && !Decode("abc", F::Utf16LE) &&
         !Decode("\0\xd8"sv, F::Utf16LE) && !Decode("\0\0\x11\0"sv, F::Utf32LE) &&
         !Decode("a\0b"sv, F::Gb18030) && !Decode("\xc0\x80", F::Utf8);
}

bool RejectMalformed() {
  for (auto bytes : {"\xef\xbb\xbf\xd6\xd0"sv, "\xff\xfe\x41"sv, "\xfe\xff\xdc\0"sv,
                     "\xff\xfe\0\xd8"sv, "\xff\xfe\0\xd8\x41\0"sv, "\xfe\xff\0\0"sv,
                     "\xff\xfe\0\0\x41\0"sv, "\0\0\xfe\xff\0\0\xd8\0"sv,
                     "\xff\xfe\0\0\0\0\x11\0"sv, "\0\0\0\0"sv, "\x89PNG\r\n\x1a\n"sv,
                     "\x81\x30\x81"sv, "\x81\x7f"sv, "\xe3\x32\x9a\x36"sv,
                     "\x84\x31\xa5\x30"sv, "\xd6\xd0\0\xce\xc4"sv}) {
    if (Decode(bytes)) return false;
  }
  return !TextFile{"\xc0\x80", F::Utf16LE}.Encode() && !TextFile{"\xed\xa0\x80", F::Gb18030}.Encode();
}

bool LegacySession() {
  auto short_file = DecodeForRestore("A\0"sv, {"A", F::Utf16LE});
  auto changed = DecodeForRestore("A", {"A", F::Utf16LE});
  if (!short_file || short_file->encoding != F::Utf16LE || !changed || changed->encoding != F::Utf8) return false;
  auto old = Recovery::Parse("Plumora/1\n0\n1\n1\n0\n0\n100\n1\n1\nx0\n0\n4\n\xef\xbb\xbf" "a4\n\xef\xbb\xbf" "b");
  return old && old->tabs[0].encoding == F::Utf8Bom && old->tabs[0].text == "a" &&
         old->tabs[0].original == "b" && Recovery::Parse(old->Encode()) == old &&
         !Recovery::Parse("Plumora/2\n0\n1\n1\n0\n0\n100\n1\n999\n0\n0\n0\n0\n0\n") &&
         !Recovery::Parse("Plumora/1\n0\n1\n1\n0\n0\n100\n1\n0\n0\n0\n2\n\xd6\xd0" "0\n");
}
bool LineEndingChanges() {
  using E = LineEnding;
#ifdef _WIN32
  constexpr auto native = E::CRLF;
#else
  constexpr auto native = E::LF;
#endif
  static_assert(ResolveEnding(E::Platform) == native);
  static_assert(CurrentEnding(native, E::Platform) == E::Platform);
  static_assert(CurrentEnding(native, native) == native);
  static_assert(CurrentEnding(E::None, E::CR) == E::CR);
  static_assert(CurrentEnding(E::Mixed, E::CR) == E::Mixed);
  static_assert(CurrentEnding(E::LF, E::CR) == E::LF);
  constexpr auto mixed = "羽🪶\r\n\r两\n\r\n尾"sv;
  for (auto ending : {E::LF, E::CRLF, E::CR, E::Platform}) {
    const auto target = ResolveEnding(ending);
    const std::string sep = target == E::CRLF ? "\r\n" : target == E::CR ? "\r" : "\n";
    for (auto suffix : {""sv, "\n"sv, "\r\n"sv, "\r"sv}) {
      auto text = std::string(mixed) + std::string(suffix);
      auto expected = "羽🪶" + sep + sep + "两" + sep + sep + "尾" + (suffix.empty() ? "" : sep);
      NormalizeEndings(text, ending);
      if (text != expected || TextStats(text).LineEndings(suffix.empty() ? 4 : 5) != target) return false;
      NormalizeEndings(text, ending);
      if (text != expected) return false;
    }
    for (auto sample : {""sv, "single"sv}) {
      std::string text(sample);
      NormalizeEndings(text, ending);
      if (text != sample) return false;
    }
  }
  std::string original(mixed);
  NormalizeEndings(original, E::Mixed);
  NormalizeEndings(original, E::None);
  return original == mixed;
}
} // namespace

int main() {
  if (!WideText()) return 18;
  if (!ChineseText()) return 19;
  if (!RejectMalformed()) return 20;
  if (!LegacySession()) return 21;
  if (!ManualEncoding()) return 22;
  if (!LineEndingChanges()) return 23;
  using plumora::Decode;
  for (const auto* sample : {"", "\xEF\xBB\xBF", "\xEF\xBB\xBF中文\t🪶\r\n\n", "a\nb\r\nc\rd", "x  "}) {
    auto result = Decode(sample);
    if (!result || result->Encode() != sample) return 1;
  }
  for (const auto* invalid : {"\xC0\x80", "\xE0\x80\x80", "\xED\xA0\x80", "\xF4\x90\x80\x80", "\xF0\x9F"}) {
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
                       {8, 2, 5, 125, true, "笔记.txt", "/a\tb", "78", "\xEF\xBB\xBF内容\r\n🪶", "before", F::Utf16BEBom},
                       {1, 1, 0, 100, true, "", "", "", "draft\n\n", "", F::Gb18030}}};
  const auto encoded = session.Encode();
  if (Recovery::Parse(encoded) != session) return 10;
  auto mobile = session;
  auto drafts = mobile.TakeInactiveDrafts();
  if (mobile.active != 0 || mobile.tabs.size() != 1 || mobile.tabs.front() != session.tabs[1] ||
      drafts.size() != 1 || drafts.front() != session.tabs[2]) return 16;
  mobile = session;
  mobile.active = 0;
  drafts = mobile.TakeInactiveDrafts();
  if (drafts.size() != 2 || drafts[0].text != session.tabs[1].text || !drafts[0].dirty ||
      drafts[0].encoding != F::Utf16BEBom ||
      !drafts[0].key.empty() || !drafts[0].path.empty() || !drafts[0].original.empty() ||
      !mobile.TakeInactiveDrafts().empty()) return 17;
  for (std::size_t i = 0; i < encoded.size(); ++i)
    if (Recovery::Parse(std::string_view(encoded).substr(0, i))) return 11;
  if (Recovery::Parse(encoded + "junk") || Recovery::Parse("Plumora/1\n0\n18446744073709551616\n")) return 12;
  auto& file = session.tabs[1];
  if (Resolve(file, TextFile{"before", file.encoding}) != RestoreSource::Draft ||
      Resolve(file, TextFile{"changed", file.encoding}) != RestoreSource::Copy ||
      Resolve(file, TextFile{"before"}) != RestoreSource::Copy ||
      Resolve(file, {}) != RestoreSource::Copy || Resolve(file, TextFile{file.text, file.encoding}) != RestoreSource::Disk ||
      Resolve(session.tabs[2], {}) != RestoreSource::Draft) return 13;
  file.dirty = false;
  if (Resolve(file, TextFile{"changed"}) != RestoreSource::Disk) return 14;
  file.id = 3;
  if (Recovery::Parse(session.Encode())) return 15;
  return 0;
}
