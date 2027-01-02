#include "text_file.h"

#include <cstdint>
#include <iterator>
#include <utility>

namespace plumora {
namespace {

using namespace std::string_view_literals;
using E = Encoding;
struct Format {
  E encoding;
  std::string_view name, signature;
  unsigned width;
  bool little;
};

// Longest signatures first: UTF-32LE starts with the UTF-16LE signature.
constexpr Format formats[] = {
    {E::Utf32LEBom, "UTF-32 LE BOM", "\xff\xfe\0\0"sv, 4, true},
    {E::Utf32BEBom, "UTF-32 BE BOM", "\0\0\xfe\xff"sv, 4, false},
    {E::Utf8Bom, "UTF-8 BOM", "\xef\xbb\xbf", 1, false},
    {E::Utf16LEBom, "UTF-16 LE BOM", "\xff\xfe", 2, true},
    {E::Utf16BEBom, "UTF-16 BE BOM", "\xfe\xff", 2, false},
    {E::Utf16LE, "UTF-16 LE", {}, 2, true},
    {E::Utf16BE, "UTF-16 BE", {}, 2, false},
    {E::Utf32LE, "UTF-32 LE", {}, 4, true},
    {E::Utf32BE, "UTF-32 BE", {}, 4, false},
    {E::Utf8, "UTF-8", {}, 1, false},
    {E::Gb18030, "GB18030", {}, 1, false},
};

bool Scalar(unsigned cp) {
  return cp && cp <= 0x10ffff && (cp < 0xd800 || cp > 0xdfff);
}

unsigned Take(std::string_view& bytes) {
  const auto value = static_cast<unsigned char>(bytes.front());
  bytes.remove_prefix(1);
  return value;
}

// Zero also signals an error: NUL is not accepted in text documents.
unsigned NextUtf8(std::string_view& bytes) {
  const unsigned lead = Take(bytes);
  if (lead < 0x80) return lead;
  if (lead < 0xc2 || lead > 0xf4) return 0;
  const unsigned count = lead < 0xe0 ? 1 : lead < 0xf0 ? 2 : 3;
  if (bytes.size() < count) return 0;
  unsigned cp = lead & (0x3f >> count);
  for (unsigned i = 0; i < count; ++i) {
    const auto next = Take(bytes);
    if ((next & 0xc0) != 0x80) return 0;
    cp = (cp << 6) | (next & 0x3f);
  }
  if ((count == 2 && cp < 0x800) || (count == 3 && cp < 0x10000)) return 0;
  return Scalar(cp) ? cp : 0;
}

void AppendUtf8(std::string& text, unsigned cp) {
  if (cp < 0x80) {
    text += static_cast<char>(cp);
    return;
  }
  const unsigned count = cp < 0x800 ? 1 : cp < 0x10000 ? 2 : 3;
  const unsigned lead = count == 1 ? 0xc0 : count == 2 ? 0xe0 : 0xf0;
  text += static_cast<char>(lead | (cp >> (6 * count)));
  for (unsigned i = count; i > 0; --i)
    text += static_cast<char>(0x80 | ((cp >> (6 * (i - 1))) & 0x3f));
}

bool TextControl(unsigned cp) {
  return (cp < 32 && cp != '\t' && cp != '\r' && cp != '\n') || (cp >= 0x7f && cp <= 0x9f);
}

std::optional<TextFile> DecodeWide(std::string_view bytes, const Format& fmt, bool detect) {
  if (bytes.size() % fmt.width) return {};
  auto unit = [&] {
    unsigned value = 0;
    for (unsigned i = 0; i < fmt.width; ++i)
      value |= Take(bytes) << (8 * (fmt.little ? i : fmt.width - 1 - i));
    return value;
  };
  TextFile file{{}, fmt.encoding};
  std::size_t ascii = 0, total = 0;
  while (!bytes.empty()) {
    auto cp = unit();
    if (fmt.width == 2 && cp >= 0xd800 && cp <= 0xdbff) {
      if (bytes.empty()) return {};
      const auto low = unit();
      if (low < 0xdc00 || low > 0xdfff) return {};
      cp = 0x10000 + ((cp - 0xd800) << 10) + low - 0xdc00;
    }
    if (!Scalar(cp) || (detect && TextControl(cp))) return {};
    ++total;
    if (cp < 0x80) ++ascii;
    AppendUtf8(file.text, cp);
  }
  // Without a BOM, require repeated zero padding on the same side. Valid
  // UTF-32 already has a zero high byte, even for non-ASCII characters.
  if (detect && (total < 2 || (fmt.width == 2 && (ascii < 2 || ascii * 2 < total)))) return {};
  return file;
}

#include "gb18030.inc"

constexpr unsigned pairs = 126 * 190;
constexpr unsigned supplementary = 189000;

std::optional<TextFile> DecodeGb(std::string_view bytes, bool detect) {
  TextFile file{{}, E::Gb18030};
  unsigned evidence = 0;
  while (!bytes.empty()) {
    const auto a = Take(bytes);
    if (a < 0x80) {
      if (!a || (detect && TextControl(a))) return {};
      file.text += static_cast<char>(a);
      continue;
    }
    if (a < 0x81 || a > 0xfe || bytes.empty()) return {};
    const auto b = Take(bytes);
    unsigned cp;
    if (b >= 0x30 && b <= 0x39) {
      if (bytes.size() < 2) return {};
      const auto c = Take(bytes), d = Take(bytes);
      if (c < 0x81 || c > 0xfe || d < 0x30 || d > 0x39) return {};
      const auto index = (((a - 0x81) * 10 + b - 0x30) * 126 + c - 0x81) * 10 + d - 0x30;
      if (index >= supplementary) cp = 0x10000 + index - supplementary;
      else if (pairs + index < std::size(gb_decode)) cp = gb_decode[pairs + index];
      else return {};
      evidence += 2;
    } else {
      if (b < 0x40 || b == 0x7f || b > 0xfe) return {};
      cp = gb_decode[(a - 0x81) * 190 + b - 0x40 - (b > 0x7f)];
      // A lone extension pair can also be a broken UTF-8 sequence.
      evidence += a >= 0xa1 && a <= 0xf7 && b >= 0xa1 ? 2 : 1;
    }
    if (!Scalar(cp) || (detect && TextControl(cp))) return {};
    AppendUtf8(file.text, cp);
  }
  if (detect && evidence < 2) return {};
  return file;
}

void AppendGb(std::string& out, unsigned cp) {
  if (cp < 0x80) {
    out += static_cast<char>(cp);
    return;
  }
  unsigned index = cp < 0x10000 ? gb_encode[cp] : pairs + supplementary + cp - 0x10000;
  if (index < pairs) {
    out += static_cast<char>(0x81 + index / 190);
    out += static_cast<char>(0x40 + index % 190 + (index % 190 >= 0x3f));
    return;
  }
  index -= pairs;
  out += static_cast<char>(0x81 + index / 12600);
  out += static_cast<char>(0x30 + index / 1260 % 10);
  out += static_cast<char>(0x81 + index / 10 % 126);
  out += static_cast<char>(0x30 + index % 10);
}

} // namespace

std::string_view EncodingName(Encoding encoding) {
  for (const auto& fmt : formats)
    if (fmt.encoding == encoding) return fmt.name;
  return {};
}

Encoding WithoutBom(Encoding encoding) {
  switch (encoding) {
    case E::Utf8Bom: return E::Utf8;
    case E::Utf16LEBom: return E::Utf16LE;
    case E::Utf16BEBom: return E::Utf16BE;
    case E::Utf32LEBom: return E::Utf32LE;
    case E::Utf32BEBom: return E::Utf32BE;
    default: return encoding;
  }
}

bool ValidUtf8(std::string_view text) {
  while (!text.empty())
    if (!NextUtf8(text)) return false;
  return true;
}

std::optional<TextFile> Decode(std::string_view bytes, std::optional<Encoding> requested) {
  if (requested) requested = WithoutBom(*requested);
  for (const auto& fmt : formats) {
    if (fmt.signature.empty() || !bytes.starts_with(fmt.signature)) continue;
    if (requested && *requested != WithoutBom(fmt.encoding)) return {};
    bytes.remove_prefix(fmt.signature.size());
    if (fmt.width > 1) return DecodeWide(bytes, fmt, false);
    if (ValidUtf8(bytes)) return TextFile{std::string(bytes), fmt.encoding};
    return {};
  }
  if (requested) {
    if (*requested == E::Gb18030) return DecodeGb(bytes, false);
    if (*requested == E::Utf8) {
      if (!ValidUtf8(bytes)) return {};
      return TextFile{std::string(bytes)};
    }
    for (const auto& fmt : formats)
      if (fmt.encoding == *requested) return DecodeWide(bytes, fmt, false);
    return {};
  }
  if (ValidUtf8(bytes)) return TextFile{std::string(bytes)};
  if (bytes.find('\0') == bytes.npos) return DecodeGb(bytes, true);
  for (const auto& fmt : formats)
    if (fmt.signature.empty() && fmt.width > 1)
      if (auto file = DecodeWide(bytes, fmt, true)) return file;
  return {};
}

std::optional<std::string> TextFile::Encode() const {
  for (const auto& fmt : formats) {
    if (encoding != fmt.encoding) continue;
    std::string out(fmt.signature);
    if (encoding == E::Utf8 || encoding == E::Utf8Bom) {
      if (!ValidUtf8(text)) return {};
      out += text;
      return out;
    }
    auto unit = [&](unsigned value) {
      for (unsigned i = 0; i < fmt.width; ++i)
        out += static_cast<char>(value >> (8 * (fmt.little ? i : fmt.width - 1 - i)));
    };
    std::string_view rest(text);
    while (!rest.empty()) {
      auto cp = NextUtf8(rest);
      if (!cp) return {};
      if (encoding == E::Gb18030) AppendGb(out, cp);
      else if (fmt.width == 2 && cp > 0xffff) {
        cp -= 0x10000;
        unit(0xd800 + (cp >> 10));
        unit(0xdc00 + (cp & 0x3ff));
      } else unit(cp);
    }
    return out;
  }
  return {};
}

void NormalizeEndings(std::string& text, LineEnding ending) {
  const auto target = ResolveEnding(ending);
  if (target == LineEnding::Mixed || target == LineEnding::None) return;
  const std::string_view separator = target == LineEnding::CRLF ? "\r\n" :
                                     target == LineEnding::CR ? "\r" : "\n";
  std::string result;
  std::size_t start = 0;
  for (std::size_t i = 0; i < text.size(); ++i) {
    if (text[i] != '\r' && text[i] != '\n') continue;
    const bool pair = text[i] == '\r' && i + 1 < text.size() && text[i + 1] == '\n';
    if (std::string_view(text).substr(i, pair ? 2 : 1) != separator) {
      if (!start) result.reserve(text.size());
      result.append(text, start, i - start);
      result += separator;
      start = i + 1 + pair;
    }
    if (pair) ++i;
  }
  if (start) {
    result.append(text, start);
    text = std::move(result);
  }
}

} // namespace plumora
