#pragma once

#include <huxerui/event.h>
#include <array>
#include <optional>
#include <string>
#include <string_view>

namespace plumora {
using huxerui::Key;
using huxerui::KeyModifiers;

enum class Command {
  New, NewAlt, Open, Save, SaveAs, Close, Undo, Redo, Cut, Copy, Paste, All, Find, Replace, Jump,
  ZoomIn, ZoomPlus, ZoomOut, ZoomReset, Focus, Fullscreen, Settings, Shortcuts, Next, Previous,
  Tab1, Tab2, Tab3, Tab4, Tab5, Tab6, Tab7, Tab8, Tab9, Count
};

struct Chord {
  Key key;
  KeyModifiers modifiers;
  bool operator==(const Chord&) const = default;

  std::string Label() const {
    std::string name;
    if (modifiers.meta) name += "Cmd+";
    if (modifiers.control) name += "Ctrl+";
    if (modifiers.alt) name += "Alt+";
    if (modifiers.shift) name += "Shift+";
    return name + KeyName(key);
  }

  static std::string KeyName(Key k) {
    const auto offset = [k](Key first) { return static_cast<int>(k) - static_cast<int>(first); };
    if (k >= Key::A && k <= Key::Z) return std::string(1, static_cast<char>('A' + offset(Key::A)));
    if (k >= Key::Digit0 && k <= Key::Digit9) return std::to_string(offset(Key::Digit0));
    if (k >= Key::F1 && k <= Key::F24) return "F" + std::to_string(1 + offset(Key::F1));
    if (k >= Key::Backquote && k <= Key::Slash)
      return std::string(1, "`-=[]\\;',./"[offset(Key::Backquote)]);
    if (k == Key::Tab) return "Tab";
    if (k == Key::Space) return "Space";
    if (k == Key::Enter) return "Enter";
    return {};
  }

  bool Valid() const {
    if (KeyName(key).empty()) return false;
    if ((modifiers.alt && (key == Key::F4 || key == Key::Tab)) ||
        (modifiers.meta && (key == Key::Q || key == Key::Tab))) return false;
#ifndef __APPLE__
    if (modifiers.meta) return false;
#endif
    return modifiers.control || modifiers.meta || modifiers.alt || (key >= Key::F1 && key <= Key::F24);
  }

  static std::optional<Chord> Parse(std::string_view text) {
    KeyModifiers mods;
    const auto take = [&](std::string_view prefix) {
      if (!text.starts_with(prefix)) return false;
      text.remove_prefix(prefix.size());
      return true;
    };
    mods.meta = take("Cmd+");
    mods.control = take("Ctrl+");
    mods.alt = take("Alt+");
    mods.shift = take("Shift+");
    for (int i = 1; i <= static_cast<int>(Key::F24); ++i) {
      Chord chord{static_cast<Key>(i), mods};
      if (KeyName(chord.key) == text && chord.Valid()) return chord;
    }
    return {};
  }
};

struct ShortcutMap {
  static constexpr KeyModifiers ctrl{.control = true};
  static constexpr KeyModifiers ctrl_shift{.shift = true, .control = true};
#ifdef __APPLE__
  static constexpr KeyModifiers primary{.meta = true};
  static constexpr KeyModifiers shifted{.shift = true, .meta = true};
#else
  static constexpr auto primary = ctrl;
  static constexpr auto shifted = ctrl_shift;
#endif
  struct Default { std::string_view id; Chord chord; };
  static constexpr Default defaults[] = {
    {"New", {Key::N, primary}},
    {"NewAlt", {Key::T, primary}},
    {"Open", {Key::O, primary}},
    {"Save", {Key::S, primary}},
    {"SaveAs", {Key::S, shifted}},
    {"Close", {Key::W, primary}},
    {"Undo", {Key::Z, primary}},
#ifdef __APPLE__
    {"Redo", {Key::Z, shifted}},
#else
    {"Redo", {Key::Y, primary}},
#endif
    {"Cut", {Key::X, primary}},
    {"Copy", {Key::C, primary}},
    {"Paste", {Key::V, primary}},
    {"All", {Key::A, primary}},
    {"Find", {Key::F, primary}},
    {"Replace", {Key::H, primary}},
    {"Jump", {Key::G, primary}},
    {"ZoomIn", {Key::Equal, primary}},
    {"ZoomPlus", {Key::Equal, shifted}},
    {"ZoomOut", {Key::Minus, primary}},
    {"ZoomReset", {Key::Digit0, primary}},
    {"Focus", {Key::F8, {}}},
    {"Fullscreen", {Key::F11, {}}},
    {"Settings", {Key::Comma, primary}},
    {"Shortcuts", {Key::F1, {}}},
    {"Next", {Key::Tab, ctrl}},
    {"Previous", {Key::Tab, ctrl_shift}},
    {"Tab1", {Key::Digit1, primary}},
    {"Tab2", {Key::Digit2, primary}},
    {"Tab3", {Key::Digit3, primary}},
    {"Tab4", {Key::Digit4, primary}},
    {"Tab5", {Key::Digit5, primary}},
    {"Tab6", {Key::Digit6, primary}},
    {"Tab7", {Key::Digit7, primary}},
    {"Tab8", {Key::Digit8, primary}},
    {"Tab9", {Key::Digit9, primary}},
  };
  static constexpr auto count = static_cast<std::size_t>(Command::Count);
  static_assert(std::size(defaults) == count);
  std::array<Chord, count> keys{};

  ShortcutMap() {
    for (std::size_t i = 0; i < count; ++i) keys[i] = defaults[i].chord;
  }
  bool operator==(const ShortcutMap&) const = default;
  Chord operator[](Command action) const { return keys[static_cast<std::size_t>(action)]; }

  Command Find(Chord chord, Command except = Command::Count) const {
    for (std::size_t i = 0; i < count; ++i)
      if (keys[i] == chord && static_cast<Command>(i) != except) return static_cast<Command>(i);
    return Command::Count;
  }

  bool Assign(Command action, Chord chord) {
    if (action == Command::Count || !chord.Valid() || Find(chord, action) != Command::Count) return false;
    keys[static_cast<std::size_t>(action)] = chord;
    return true;
  }

  std::string Encode() const {
    std::string result;
    for (std::size_t i = 0; i < count; ++i) {
      if (keys[i] != defaults[i].chord)
        result += "key." + std::string(defaults[i].id) + "=" + keys[i].Label() + "\n";
    }
    return result;
  }

  // Validate the final map, since a saved remapping may reuse another command's old key.
  void Read(std::string_view entry) {
    const auto split = entry.find('=');
    if (split == entry.npos) return;
    for (std::size_t i = 0; i < count; ++i)
      if (entry.substr(0, split) == defaults[i].id)
        if (auto chord = Chord::Parse(entry.substr(split + 1))) keys[i] = *chord;
  }

  bool Unique() const {
    for (std::size_t i = 0; i < count; ++i)
      if (Find(keys[i], static_cast<Command>(i)) != Command::Count) return false;
    return true;
  }
};
} // namespace plumora
