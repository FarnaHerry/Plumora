#pragma once

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <optional>
#include <string_view>

namespace plumora {

inline constexpr int min_zoom = 75, max_zoom = 500;
inline constexpr std::array zoom_presets{min_zoom, 90, 100, 110, 125, 150, 175, 200, 250, 300, 400, max_zoom};

inline int ZoomPercent(float scale) {
  return std::clamp(static_cast<int>(std::lround(scale * 100)), min_zoom, max_zoom);
}

inline std::optional<int> ParseZoom(std::string_view text) {
  constexpr std::string_view spaces = " \t\r\n";
  const auto first = text.find_first_not_of(spaces);
  if (first == text.npos) return {};
  text = text.substr(first, text.find_last_not_of(spaces) - first + 1);
  if (text.ends_with('%')) text.remove_suffix(1);
  else if (text.ends_with("％")) text.remove_suffix(sizeof("％") - 1);
  while (!text.empty() && spaces.find(text.back()) != spaces.npos) text.remove_suffix(1);
  if (text.empty()) return {};
  int value{};
  const auto end = text.data() + text.size();
  const auto parsed = std::from_chars(text.data(), end, value);
  if (parsed.ec != std::errc{} || parsed.ptr != end || value < min_zoom || value > max_zoom) return {};
  return value;
}

} // namespace plumora
