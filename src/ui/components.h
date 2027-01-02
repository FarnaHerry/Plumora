#pragma once

#include "workspace.h"
#include "ui/theme.h"
#include "ui/layout.h"
#include <ink/ink.h>

namespace plumora::ui {
inline const WindowOptions window_options{
    .title = "Plumora",
#ifdef PLUMORA_SIMULATE_MOBILE
    .initial_size = {390, 844},
    .minimum_size = Size{Layout::phone_min, Layout::min_height},
#elif !defined(PLUMORA_MOBILE)
    .initial_size = {1040, 680},
#ifdef PLUMORA_DEBUG_PREVIEW
    .minimum_size = Size{Layout::phone_min, Layout::min_height},
#else
    .minimum_size = Size{Layout::desktop_min, Layout::min_height},
#endif
    .chrome_mode = WindowChromeMode::Custom,
    .title_bar_height = 44.0F,
#endif
};

View WindowContent(State<Book> book);
View Tool(ImageVariant image, StringVariant label, std::function<void()> action);
View Rule(Color color, float height);
std::string CommandLabel(const Strings& tr, Cmd command);
std::string EndingLabel(const Strings& tr, LineEnding ending);
MenuItem CheckColumnItem(StringVariant label, std::function<void()> action,
                         std::optional<bool> checked = std::nullopt);
std::vector<MenuEntry> ReadEncodingItems(std::function<void(Encoding)> choose,
                                         std::optional<Encoding> current = {});
FontFamily EditorFont(const std::string& name);
View EditorPage(Book::Ptr tab, bool selected, bool searching, bool wrap, bool wysiwyg,
                float font_size, std::string family);
View FloatingPanel(Workspace w);
View Toolbar(Workspace w, Options options, Layout layout);
View StatusBar(Workspace w, Options options, Layout layout);
View StartPage(Workspace w, Layout layout);
View SettingsPage(Workspace w, Options options, std::function<void()> help, Layout layout);
View ShortcutsPage(Workspace w, Options options);
bool RecordShortcut(const Workspace& w, const Options& options, const KeyEvent& event);

#ifndef PLUMORA_MOBILE
View TabStrip(Workspace w);
View WithTabDrop(View body, Workspace w);
View TitleBar(Workspace w, Layout layout);
#endif

#ifdef PLUMORA_WINDOWS_UPDATER
void CheckUpdates(Workspace w, std::shared_ptr<desktopupdater::DesktopUpdater> updater, bool automatic);
View WindowsUpdate(Workspace w, bool banner = false);
#endif

#ifdef PLUMORA_DEBUG_PREVIEW
void BindPreviewShortcuts(const Workspace& w, const Options& options);
View PreviewMenu(Workspace w);
#endif
} // namespace plumora::ui
