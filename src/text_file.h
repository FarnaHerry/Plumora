#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace plumora {

inline constexpr std::string_view bom = "\xEF\xBB\xBF";

struct TextFile {
  std::string text;
  bool has_bom = false;

  std::string Encode() const {
    return has_bom ? std::string(bom) + text : text;
  }
};

// Reject malformed UTF-8 and binary inputs instead of saving replacement characters.
inline std::optional<TextFile> Decode(std::string_view bytes) {
  const bool marked = bytes.starts_with(bom);
  if (marked) bytes.remove_prefix(bom.size());
  for (std::size_t i = 0; i < bytes.size();) {
    const auto lead = static_cast<unsigned char>(bytes[i++]);
    if (!lead) return std::nullopt;
    if (lead < 0x80) continue;
    if (lead < 0xC2 || lead > 0xF4) return std::nullopt;
    const int count = lead < 0xE0 ? 1 : lead < 0xF0 ? 2 : 3;
    if (bytes.size() - i < static_cast<std::size_t>(count)) return std::nullopt;
    const auto second = static_cast<unsigned char>(bytes[i]);
    if ((lead == 0xE0 && second < 0xA0) || (lead == 0xED && second >= 0xA0) ||
        (lead == 0xF0 && second < 0x90) || (lead == 0xF4 && second >= 0x90)) return std::nullopt;
    for (int j = 0; j < count; ++j) {
      if ((bytes[i++] & 0xC0) != 0x80) return std::nullopt;
    }
  }
  return TextFile{std::string(bytes), marked};
}

} // namespace plumora
