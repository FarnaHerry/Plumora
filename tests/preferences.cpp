#include "preferences.h"

int main() {
  using namespace pluma;
  const Preferences defaults;
  if (!defaults.Chinese("zh") || !defaults.Chinese("zh-Hans-CN") || !defaults.Chinese("zh-TW") ||
      defaults.Chinese("en-US") || defaults.Chinese("fr") || defaults.Chinese("zho")) return 1;
  if (!defaults.Dark(true) || defaults.Dark(false)) return 2;
  if (Preferences::Decode("unknown=1\nlanguage=xx\ntheme=broken") != defaults) return 3;
  if (Preferences::Decode("language=en\r\ntheme=light") !=
      Preferences{Language::English, Appearance::Light}) return 4;
  for (const auto lang : {Language::System, Language::Chinese, Language::English}) {
    for (const auto mode : {Appearance::System, Appearance::Light, Appearance::Dark}) {
      const Preferences prefs{lang, mode};
      if (Preferences::Decode(prefs.Encode()) != prefs) return 5;
      if (lang != Language::System && prefs.Chinese("en") != prefs.Chinese("zh")) return 6;
      if (mode != Appearance::System && prefs.Dark(false) != prefs.Dark(true)) return 7;
      if (prefs.Chinese("en") != (lang == Language::Chinese)) return 8;
      if (prefs.Dark(false) != (mode == Appearance::Dark)) return 9;
    }
  }
}
