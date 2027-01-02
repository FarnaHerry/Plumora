#include "preferences.h"

int main() {
  using namespace plumora;
  const Preferences defaults;
  auto custom = defaults;
  if (defaults.auto_save) return 19;
  constexpr auto mobile = Preferences::Device::Mobile;
  if (defaults.default_encoding != Encoding::Utf8 || defaults.default_ending != LineEnding::Platform ||
      Preferences::Decode("default_encoding=auto\ndefault_ending=mixed\n") != defaults) return 26;
  auto legacy = Preferences::Decode("startup=blank\r\n", mobile);
  if (legacy.default_encoding != Encoding::Utf8 || legacy.default_ending != LineEnding::Platform) return 27;
  for (auto encoding : writable_encodings) {
    for (auto ending : line_endings) {
      auto next = legacy;
      next.default_encoding = encoding;
      next.default_ending = ending;
      if (Preferences::Decode(next.Encode(), mobile) != next || Preferences::Decode(next.Encode()) != next)
        return 28;
    }
  }
  const auto saved = Preferences::Decode("default_encoding=UTF-16 BE BOM\r\ndefault_ending=CR\r\n");
  if (saved.default_encoding != Encoding::Utf16BEBom || saved.default_ending != LineEnding::CR) return 29;
  if (!Preferences::Decode({}, mobile).auto_save || !Preferences::Decode("language=zh", mobile).auto_save ||
      Preferences::Decode("language=zh").auto_save) return 24;
  if (Preferences::Decode("auto_save=0\r\n", mobile).auto_save ||
      !Preferences::Decode("auto_save=1\n", mobile).auto_save ||
      Preferences::Decode(defaults.Encode(), mobile).auto_save) return 25;
  if (!defaults.wysiwyg || !Preferences::Decode("startup=restore").wysiwyg ||
      !Preferences::Decode("wysiwyg=invalid").wysiwyg) return 22;
  custom.wysiwyg = false;
  if (!Preferences::Decode(custom.Encode() + "wysiwyg=1\r\n").wysiwyg) return 23;
  if (!defaults.check_updates_on_startup ||
      !Preferences::Decode("startup=blank\nauto_save=1").check_updates_on_startup ||
      !Preferences::Decode("check_updates_on_startup=invalid").check_updates_on_startup) return 20;
  custom.check_updates_on_startup = false;
  if (!Preferences::Decode(custom.Encode() + "check_updates_on_startup=1\r\n").check_updates_on_startup)
    return 21;
  custom.startup = Startup::Restore;
  custom.auto_save = true;
  custom.font_family = "Cascadia Mono";
  if (!custom.shortcuts.Unique() || custom.shortcuts.Assign(Command::Save, custom.shortcuts[Command::Open]) ||
      custom.shortcuts.Assign(Command::Open, {Key::J, {}})) return 14;
  if (!custom.shortcuts.Assign(Command::Save, {Key::K, ShortcutMap::primary}) ||
      !custom.shortcuts.Assign(Command::Open, defaults.shortcuts[Command::Save])) return 15;
  if (Preferences::Decode(custom.Encode()) != custom) return 16;
  if (Preferences::Decode("key.Open=F1\nkey.New=invalid").shortcuts != defaults.shortcuts) return 17;
  for (auto chord : defaults.shortcuts.keys)
    if (Chord::Parse(chord.Label()) != chord) return 18;
  if (defaults.startup != Startup::Home || Preferences::Decode("startup=other") != defaults) return 12;
  const auto blank = Preferences::Decode("startup=blank\r\n");
  if (blank.startup != Startup::Blank || Preferences::Decode(blank.Encode()) != blank) return 13;
  if (!defaults.Chinese("zh") || !defaults.Chinese("zh-Hans-CN") || !defaults.Chinese("zh-TW") ||
      defaults.Chinese("en-US") || defaults.Chinese("fr") || defaults.Chinese("zho")) return 1;
  if (!defaults.Dark(true) || defaults.Dark(false)) return 2;
  if (Preferences::Decode("unknown=1\nlanguage=xx\ntheme=broken") != defaults) return 3;
  if (Preferences::Decode("language=en\r\ntheme=light") !=
      Preferences{Language::English, Appearance::Light}) return 4;
  for (const auto invalid : {"12px", "11", "37", "", "-1", "42949672960"}) {
    if (Preferences::Decode(std::string("wrap=bad\nfont_size=") + invalid) != defaults) return 10;
  }
  if (Preferences::Decode("font_size=12\r\nwrap=0").font_size != 12) return 11;
  for (const auto lang : {Language::System, Language::Chinese, Language::English}) {
    for (const auto mode : {Appearance::System, Appearance::Light, Appearance::Dark}) {
      const Preferences prefs{lang, mode, false, 36, false};
      if (Preferences::Decode(prefs.Encode()) != prefs) return 5;
      if (lang != Language::System && prefs.Chinese("en") != prefs.Chinese("zh")) return 6;
      if (mode != Appearance::System && prefs.Dark(false) != prefs.Dark(true)) return 7;
      if (prefs.Chinese("en") != (lang == Language::Chinese)) return 8;
      if (prefs.Dark(false) != (mode == Appearance::Dark)) return 9;
    }
  }
}
