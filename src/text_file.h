#pragma once

#include <array>
#include <optional>
#include <string>
#include <string_view>

namespace plumora {

// Values are stored in version 2 session backups. Append new encodings at the end.
enum class Encoding {
  Utf8, Utf8Bom, Utf16LE, Utf16BE, Utf32LE, Utf32BE,
  Utf16LEBom, Utf16BEBom, Utf32LEBom, Utf32BEBom, Gb18030,
};

inline constexpr std::array writable_encodings{
    Encoding::Utf8, Encoding::Utf8Bom, Encoding::Gb18030,
    Encoding::Utf16LEBom, Encoding::Utf16BEBom, Encoding::Utf16LE, Encoding::Utf16BE,
    Encoding::Utf32LEBom, Encoding::Utf32BEBom, Encoding::Utf32LE, Encoding::Utf32BE};

std::string_view EncodingName(Encoding encoding);
Encoding WithoutBom(Encoding encoding);
bool ValidUtf8(std::string_view text);

struct TextFile {
  std::string text; // Always UTF-8 in the editor, without the file signature.
  Encoding encoding = Encoding::Utf8;

  std::optional<std::string> Encode() const;
};

// Explicit decoding skips detection heuristics and preserves a matching BOM.
std::optional<TextFile> Decode(std::string_view bytes, std::optional<Encoding> requested = {});

// Count Unicode scalar values. Treat a CRLF pair as one line break, including
// when an edit joins two pieces of text at a CR/LF boundary.
struct TextStats {
  std::size_t characters = 0, cr = 0, lf = 0, bytes = 0;

  explicit TextStats(std::string_view text = {}) : bytes(text.size()) {
    for (unsigned char ch : text) {
      if (ch == '\r') ++cr;
      else if (ch == '\n') ++lf;
      else if ((ch & 0xC0) != 0x80) ++characters;
    }
  }

  bool Replace(std::string_view removed, std::string_view inserted) {
    const TextStats before(removed), after(inserted);
    if (before.bytes > bytes || before.characters > characters || before.cr > cr || before.lf > lf)
      return false;
    characters = characters - before.characters + after.characters;
    cr = cr - before.cr + after.cr;
    lf = lf - before.lf + after.lf;
    bytes = bytes - before.bytes + after.bytes;
    return true;
  }

  enum class Endings { None, LF, CR, CRLF, Mixed, Platform };

  Endings LineEndings(std::size_t breaks) const {
    if (!breaks) return Endings::None;
    if (!cr) return Endings::LF;
    if (!lf) return Endings::CR;
    return cr == breaks && lf == breaks ? Endings::CRLF : Endings::Mixed;
  }

  bool operator==(const TextStats&) const = default;
};

using LineEnding = TextStats::Endings;

inline constexpr std::array line_endings{
    LineEnding::CRLF, LineEnding::LF, LineEnding::CR, LineEnding::Platform};

constexpr std::string_view EndingName(LineEnding ending) {
  switch (ending) {
    case LineEnding::CRLF: return "CRLF";
    case LineEnding::LF: return "LF";
    case LineEnding::CR: return "CR";
    case LineEnding::Platform: return "platform";
    default: return {};
  }
}

constexpr LineEnding ResolveEnding(LineEnding ending) {
  if (ending != LineEnding::Platform) return ending;
#ifdef _WIN32
  return LineEnding::CRLF;
#else
  return LineEnding::LF;
#endif
}

// The document is authoritative after undo/redo. Keep the user's choice
// for an empty document and when it agrees with the current text.
constexpr LineEnding CurrentEnding(LineEnding detected, LineEnding preferred) {
  if (detected != LineEnding::None && detected != ResolveEnding(preferred)) return detected;
  return preferred;
}

// Rewrite only line separators, preserving empty lines and the final newline.
void NormalizeEndings(std::string& text, LineEnding ending);

} // namespace plumora
