// Adapted from HuxerUI's Windows installer template (see THIRD_PARTY.md).
// Copyright (c) 2026 HuxerUI. MIT license, see THIRD_PARTY.md.
#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

#include <windows.h>

namespace plumora::setup {

inline std::string InstallPathText(const std::filesystem::path& path) {
  const std::u8string value = path.u8string();
  return {value.begin(), value.end()};
}

inline std::optional<std::filesystem::path> ParseInstallPath(std::string_view value) {
  if (value.empty()) {
    return std::nullopt;
  }
  try {
    std::filesystem::path path(std::u8string(value.begin(), value.end()));
    return path.is_absolute() ? std::optional<std::filesystem::path>{path.lexically_normal()} : std::nullopt;
  } catch (const std::filesystem::filesystem_error&) {
    return std::nullopt;
  }
}

// Only the folder picker may suggest a child directory. Typed paths are already final destinations.
inline std::filesystem::path BrowsedDestination(std::filesystem::path folder) {
  folder = folder.lexically_normal();
  if (!folder.has_filename() && folder.has_relative_path()) {
    folder = folder.parent_path();
  }
  const std::filesystem::path product(u8"Plumora");
  // On Windows the share name in a UNC path is the first component after root_path().
  if (!folder.has_relative_path() ||
      (folder.native().starts_with(L"\\\\") && folder.parent_path() == folder.root_path())) {
    return folder / product;
  }
  if (CompareStringOrdinal(folder.filename().c_str(), -1, product.c_str(), -1, TRUE) == CSTR_EQUAL) {
    return folder;
  }
  std::error_code error;
  return std::filesystem::is_empty(folder, error) && !error ? folder : folder / product;
}

} // namespace plumora::setup
