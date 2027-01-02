#pragma once

#include "shortcuts.h"
#include "text_file.h"

#include <charconv>
#include <string>
#include <string_view>

namespace plumora {

enum class Language { System, Chinese, English };
enum class Appearance { System, Light, Dark };
enum class Startup { Home, Blank, Restore };

struct Preferences {
  Language language = Language::System;
  Appearance theme = Appearance::System;

  bool wrap = true;
  int font_size = 18;
  bool status_bar = true;
  Startup startup = Startup::Home;
  Encoding default_encoding = Encoding::Utf8;
  LineEnding default_ending = LineEnding::Platform;
  bool auto_save = false;
  bool wysiwyg = true;
  bool check_updates_on_startup = true;
  std::string font_family;
  ShortcutMap shortcuts;
  static constexpr int min_size = 12, max_size = 36;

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
    return std::string("language=") + lang + "\ntheme=" + mode +
        "\nwrap=" + (wrap ? "1" : "0") + "\nfont_size=" + std::to_string(font_size) +
        "\nstatus_bar=" + (status_bar ? "1" : "0") +
        "\nstartup=" + (startup == Startup::Restore ? "restore" : startup == Startup::Blank ? "blank" : "home") +
        "\ndefault_encoding=" + std::string(EncodingName(default_encoding)) +
        "\ndefault_ending=" + std::string(EndingName(default_ending)) +
        "\nauto_save=" + (auto_save ? "1" : "0") +
        "\nwysiwyg=" + (wysiwyg ? "1" : "0") +
        "\ncheck_updates_on_startup=" + (check_updates_on_startup ? "1" : "0") +
        "\nfont_family=" + font_family + "\n" + shortcuts.Encode();
  }

  enum class Device { Desktop, Mobile };

  static Preferences Decode(std::string_view data, Device device = Device::Desktop) {
    Preferences prefs;
    // Apply platform defaults before parsing so stored opt-outs always win.
    prefs.auto_save = device == Device::Mobile;
    while (!data.empty()) {
      const auto end = data.find_first_of("\r\n");
      const auto line = data.substr(0, end);
      if (line == "language=zh") prefs.language = Language::Chinese;
      if (line == "language=en") prefs.language = Language::English;
      if (line == "theme=light") prefs.theme = Appearance::Light;
      if (line == "theme=dark") prefs.theme = Appearance::Dark;
      if (line == "auto_save=1") prefs.auto_save = true;
      if (line == "auto_save=0") prefs.auto_save = false;
      if (line == "wysiwyg=1") prefs.wysiwyg = true;
      if (line == "wysiwyg=0") prefs.wysiwyg = false;
      if (line == "check_updates_on_startup=1") prefs.check_updates_on_startup = true;
      if (line == "check_updates_on_startup=0") prefs.check_updates_on_startup = false;
      if (line == "startup=restore") prefs.startup = Startup::Restore;
      if (line == "startup=blank") prefs.startup = Startup::Blank;
      if (line == "startup=home") prefs.startup = Startup::Home;
      if (line.starts_with("default_encoding=")) {
        const auto value = line.substr(sizeof("default_encoding=") - 1);
        for (auto encoding : writable_encodings)
          if (value == EncodingName(encoding)) prefs.default_encoding = encoding;
      }
      if (line.starts_with("default_ending=")) {
        const auto value = line.substr(sizeof("default_ending=") - 1);
        for (auto ending : line_endings)
          if (value == EndingName(ending)) prefs.default_ending = ending;
      }
      if (line.starts_with("font_family=") && line.size() <= 524 && line.find('\0') == line.npos)
        prefs.font_family = line.substr(12);
      if (line.starts_with("key.")) prefs.shortcuts.Read(line.substr(4));
      if (line == "status_bar=0") prefs.status_bar = false;
      if (line == "status_bar=1") prefs.status_bar = true;
      if (line == "wrap=0") prefs.wrap = false;
      if (line == "wrap=1") prefs.wrap = true;
      if (line.starts_with("font_size=")) {
        const auto value = line.substr(10);
        int size{};
        const auto last = value.data() + value.size();
        const auto result = std::from_chars(value.data(), last, size);
        if (result.ec == std::errc{} && result.ptr == last && size >= min_size && size <= max_size)
          prefs.font_size = size;
      }
      if (end == std::string_view::npos) break;
      data.remove_prefix(end + 1);
    }
    if (!prefs.shortcuts.Unique()) prefs.shortcuts = {};
    return prefs;
  }
};
} // namespace plumora
