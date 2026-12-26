#pragma once

#include <string>
#include <string_view>

namespace pluma {

enum class Language { System, Chinese, English };
enum class Appearance { System, Light, Dark };

struct Preferences {
  Language language = Language::System;
  Appearance theme = Appearance::System;

  bool operator==(const Preferences&) const = default;

  // HuxerUI supplies normalized BCP 47 language tags.
  bool Chinese(std::string_view system_tag) const {
    return language == Language::Chinese ||
        (language == Language::System && (system_tag == "zh" || system_tag.starts_with("zh-")));
  }

  bool Dark(bool system_dark) const {
    return theme == Appearance::Dark || (theme == Appearance::System && system_dark);
  }

  std::string Encode() const {
    const auto lang = language == Language::Chinese ? "zh" : language == Language::English ? "en" : "system";
    const auto mode = theme == Appearance::Light ? "light" : theme == Appearance::Dark ? "dark" : "system";
    return std::string("language=") + lang + "\ntheme=" + mode + "\n";
  }

  static Preferences Decode(std::string_view data) {
    Preferences prefs;
    while (!data.empty()) {
      const auto end = data.find_first_of("\r\n");
      const auto line = data.substr(0, end);
      if (line == "language=zh") prefs.language = Language::Chinese;
      if (line == "language=en") prefs.language = Language::English;
      if (line == "theme=light") prefs.theme = Appearance::Light;
      if (line == "theme=dark") prefs.theme = Appearance::Dark;
      if (end == std::string_view::npos) break;
      data.remove_prefix(end + 1);
    }
    return prefs;
  }
};
} // namespace pluma
