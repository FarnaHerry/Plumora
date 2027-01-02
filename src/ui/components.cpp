#include "ui/components.h"

namespace plumora::ui {

std::string CommandLabel(const Strings& tr, Cmd command) {
#ifdef PLUMORA_MOBILE
  if (command == Cmd::New) return tr(msg::start_new);
  if (command == Cmd::NewAlt) return tr(msg::new_doc_alt);
  if (command == Cmd::Close) return tr(msg::close_doc);
#endif
  if (command >= Cmd::Tab1 && command < Cmd::Tab9)
    return tr(msg::numbered_tab, static_cast<int>(command) - static_cast<int>(Cmd::Tab1) + 1);
  static const StringResource labels[] = {
    msg::new_tab, msg::new_alt, msg::open_file, msg::save, msg::save_as,
    msg::close_tab, msg::undo, msg::redo, msg::cut, msg::copy,
    msg::paste, msg::select_all, msg::find, msg::find_replace, msg::go_to_line,
    msg::zoom_in, msg::zoom_alt, msg::zoom_out, msg::zoom_reset, msg::focus_mode,
    msg::fullscreen, msg::settings, msg::shortcuts, msg::next_tab, msg::previous_tab,
    msg::numbered_tab, msg::numbered_tab, msg::numbered_tab, msg::numbered_tab, msg::numbered_tab,
    msg::numbered_tab, msg::numbered_tab, msg::numbered_tab, msg::last_page,
  };
  static_assert(std::size(labels) == plumora::ShortcutMap::count);
  return tr(labels[static_cast<std::size_t>(command)]);
}

View Tool(ImageVariant image, StringVariant label, std::function<void()> action) {
  return IconButton(image, label).OnClick(std::move(action))
      .With(Background(Color::Transparent()), Tooltip(label));
}

FontFamily EditorFont(const std::string& name) {
  if (name.empty()) return FontFamily::System();
  if (name == ":mono") return FontFamily::Monospace();
  return FontFamily::Named(name);
}

View Rule(Color color, float height) {
  color.alpha *= 0.32F;
  return Row{}.With(Frame{.width = 1.0F, .height = height}, Background(color));
}

// HuxerUI aligns trailing checks across the menu. Only actual toggles
// should expose a checked state to native menus and accessibility tools.
MenuItem CheckColumnItem(StringVariant label, std::function<void()> action,
                         std::optional<bool> checked) {
  auto item = MenuItem(std::move(label), std::move(action));
  if (checked.has_value()) return std::move(item).Checked(*checked);
  return item;
}

std::string EndingLabel(const Strings& tr, LineEnding ending) {
  if (ending == LineEnding::Mixed) return tr(msg::mixed);
  const auto name = std::string(EndingName(ResolveEnding(ending)));
  return ending == LineEnding::Platform ? tr(msg::platform_ending, name) : name;
}

std::vector<MenuEntry> ReadEncodingItems(std::function<void(Encoding)> choose, std::optional<Encoding> current) {
  std::vector<MenuEntry> items;
  for (auto encoding : {Encoding::Utf8, Encoding::Gb18030, Encoding::Utf16LE, Encoding::Utf16BE,
                        Encoding::Utf32LE, Encoding::Utf32BE}) {
    if (encoding == Encoding::Utf16LE) items.emplace_back(MenuSection{});
    const auto label = encoding == Encoding::Gb18030 ? "GB18030 (GBK)" : std::string(EncodingName(encoding));
    const auto action = [choose, encoding] { choose(encoding); };
    items.emplace_back(current ? CheckColumnItem(label, action, WithoutBom(*current) == encoding)
                               : MenuItem(label, action));
  }
  return items;
}

} // namespace plumora::ui
