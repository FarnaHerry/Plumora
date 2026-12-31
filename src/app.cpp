#include "ui/components.h"
#ifndef PLUMORA_MOBILE
#include "window_frame.h"
#endif

namespace plumora::ui {

File DataDirectory(const ApplicationHandle& app) {
  auto data = app.Directories().data_directory;
#ifdef PLUMORA_SIMULATE_MOBILE
  return data.Child("mobile-simulation");
#elif defined(PLUMORA_WINDOWS_STORE)
  // MSIX reads can see existing unpackaged files. Never share recovery state.
  return data.Child("store");
#else
  return data;
#endif
}

#ifndef PLUMORA_MOBILE
static void OpenLaunchWindow(const ApplicationHandle& app, Session& session) {
  // Only the first window may restore drafts and reserve their tab IDs.
  if (session.restoring) {
    ++session.deferred_launches;
    return;
  }
  if (app.SupportsMultipleWindows()) {
    try {
      Book tabs;
      if (session.preferences->startup == Startup::Blank) tabs.Add();
      app.OpenWindow([book = State<Book>{std::move(tabs)}] { return WindowContent(book); }, window_options);
      return;
    } catch (const std::runtime_error&) {
      // Fall back to the last window if the native host cannot create another.
    }
  }
  if (!session.windows.empty()) session.windows.back().Activate();
}
#endif

[[huxerui::composable]]
View Notebook(State<Book> book) {
  const auto& theme = UseTheme();
  const auto& c = theme.colors;
  const auto app = UseApplication();
  const auto window = UseWindow();
#ifndef PLUMORA_MOBILE
  plumora::UseWindowCorners(window);
#endif
  const auto inbox = UseService<Session>();
  const Strings tr{UseService<Resources>(), UseEnvironment<Locale>()};
  Workspace w{book, UseState(Book::Ptr{}), UseState(false), UseState(false), UseState(Panel::None),
              UseState(std::size_t{0}), UseState(false), UseState(false), window, app, inbox->history,
              UseState(false), UseState(false), UseState(false), UseState(Cmd::Count),
              UseTaskScope(), UseService<FilePicker>(), app.Directories().temporary_directory,
              UseDialog(), UseToast(), tr, inbox,
#ifdef PLUMORA_DEBUG_PREVIEW
              UseState(Preview::Automatic),
#endif
  };
#ifdef PLUMORA_DEBUG_PREVIEW
  const auto layout = WindowLayout(window.ClientSize().width, w.preview.Get());
#else
  const auto layout = WindowLayout(window.ClientSize().width);
#endif
  const Options options{inbox->preferences, DataDirectory(app), w.toast};
  const auto active = w.Active();
  const auto title = w.settings ? tr(msg::settings) + " — Plumora" :
      active ? (active->dirty ? "● " : "") + tr.Name(*active) + " — Plumora" : "Plumora";
  Lifecycle([window, title] { window.SetTitle(title); }, title);
  Lifecycle([window, inbox, book] {
    plumora::SetWindowIcon(window);
    inbox->hosts.push_back({window, book});
    inbox->windows.push_back(window);
    inbox->window_count = inbox->windows.size();
    return [window, inbox] {
#ifdef PLUMORA_WINDOWS_UPDATER
      if (inbox->update_owner == window) {
        inbox->update_owner.reset();
        inbox->update = plumora::UpdateStatus{};
      }
#endif
      std::erase_if(inbox->hosts, [window](const auto& host) { return host.window == window; });
      if (inbox->closing == window) inbox->closing.reset();
      std::erase(inbox->windows, window);
      inbox->window_count = inbox->windows.size();
    };
  });
#ifdef PLUMORA_WINDOWS_UPDATER
  Lifecycle([w, updater = UseService<desktopupdater::DesktopUpdater>()] {
    if (!std::exchange(w.session->startup_check_done, true)) CheckUpdates(w, updater, true);
  });
#endif
  Lifecycle([w, inbox] {
    if (inbox->restoring) w.busy = true;
    w.tasks.Launch([w, inbox]() -> Task<void> {
      if (inbox->restoring) {
        co_await w.Restore();
#ifndef PLUMORA_MOBILE
        for (auto n = std::exchange(inbox->deferred_launches, 0); n > 0; --n)
          OpenLaunchWindow(w.app, *inbox);
#endif
      }
      while (w.window.IsOpen()) {
        co_await Delay(std::chrono::seconds(1));
        if (inbox->closing || !w.window.IsOpen()) continue;
        w.AutoSave();
        if (!inbox->hosts.empty() && inbox->hosts.front().window == w.window)
          co_await inbox->Checkpoint(w.toast);
      }
    });
  });
  window.OnLifecycleChanged([window, inbox, w](WindowLifecycleState state) {
    if (state != WindowLifecycleState::Active && !inbox->restoring && !inbox->drag &&
        !inbox->closing && !inbox->Flush()) w.toast.Show(msg::recovery_failed);
#ifdef PLUMORA_MOBILE
    // The OS can suspend an asynchronous write. Keep the local snapshot first.
    if (state == WindowLifecycleState::Background && !inbox->restoring && !inbox->closing)
      w.AutoSave(true);
#endif
    if (state == WindowLifecycleState::Active) {
      std::erase(inbox->windows, window);
      inbox->windows.push_back(window);
    }
  });
  Lifecycle([w, inbox, window] {
    if (inbox->restoring || inbox->files.empty() || w.busy || w.confirming ||
        (!inbox->windows.empty() && inbox->windows.back() != window)) return;
    window.Activate();
    inbox->pending = 0;
    w.Open(std::exchange(inbox->files, {}));
  }, inbox->pending.Get(), w.busy.Get(), w.confirming.Get(), tr.locale);

  const auto help = [w] { w.SetSettings(true, true); };
  window.OnCloseRequest([w] {
    if (w.allow_close) return false;
    if (w.confirming || w.busy || w.session->drag) return true;
    const auto& pages = w.book->pages;
    auto count = std::count_if(pages.begin(), pages.end(), [](const auto& page) { return page->dirty.Get(); });
    const bool resume = w.session->hosts.size() == 1 &&
                        w.session->preferences->startup == plumora::Startup::Restore;
    auto prepare = [w](bool discard) {
      if (discard) w.session->closing = w.window;
      if (w.session->Flush()) return true;
      w.session->closing.reset();
      w.toast.Show(msg::recovery_failed);
      return false;
    };
    if (!count || resume) return !prepare(!resume);
#ifdef PLUMORA_MOBILE
    w.BeforeReplace([w, prepare] { if (prepare(true)) w.Exit(); });
#else
    w.Confirm(count == 1 ? w.tr(msg::unsaved_one) : w.tr(msg::unsaved_many, count), [w, prepare] {
      if (prepare(true)) w.Exit();
    });
#endif
    return true;
  }, tr.locale);
#ifdef PLUMORA_DEBUG_PREVIEW
  BindPreviewShortcuts(w, options);
#endif
  const auto& keys = options.values->shortcuts;
  // Desktop menus own their bindings, including native AppKit equivalents.
  // Aliases, tab navigation and mobile bindings use window shortcuts.
  for (std::size_t i = 0; i < keys.count; ++i) {
    const auto cmd = static_cast<Cmd>(i);
#ifndef PLUMORA_MOBILE
    if (!layout.Phone() && cmd < Cmd::Next && cmd != Cmd::NewAlt && cmd != Cmd::ZoomPlus) continue;
#else
    if (cmd == Cmd::Fullscreen || cmd >= Cmd::Next) continue;
#endif
    const auto chord = keys[cmd];
    window.OnShortcut(chord.key, chord.modifiers, [w, cmd] {
      w.Run(cmd);
      return true;
    }, tr.locale);
  }
  const auto intercept = [w, options](const KeyEvent& event) {
    if (RecordShortcut(w, options, event)) return true;
    if (event.type != KeyEventType::Down || w.confirming || w.settings || w.panel.Get() != Panel::None)
      return false;
    const plumora::Chord chord{event.key, event.modifiers};
    const auto& current = options.values->shortcuts;
    const auto cmd = current.Find(chord);
#ifdef PLUMORA_MOBILE
    if (cmd == Cmd::Fullscreen || (cmd >= Cmd::Next && cmd != Cmd::Count)) return false;
#endif
    // Intercept overrides before the editor consumes a built-in editing chord.
    if (cmd != Cmd::Count) {
      if (!event.repeat) w.Run(cmd);
      return true;
    }
    static const plumora::ShortcutMap defaults;
    const auto old = defaults.Find(chord);
    return old >= Cmd::Undo && old <= Cmd::All;
  };
  const auto back = [w] {
    if (w.confirming) return false;
    if (w.recording.Get() != Cmd::Count) w.recording = Cmd::Count;
    else if (w.settings) w.SetSettings(w.shortcuts_page.Get());
    else if (w.panel.Get() != Panel::None) w.DismissPanel();
    else if (w.focus_mode) w.FocusMode();
#ifdef PLUMORA_MOBILE
    else if (auto tab = w.Active()) w.Close(tab);
#endif
    else return false;
    return true;
  };
  window.OnShortcut(Key::Escape, {}, back);
  const auto stretch = CrossAlign(CrossAxisAlignment::Stretch);
  const auto prefs = options.values.Get();
#ifdef PLUMORA_MOBILE
  auto page = active ? EditorPage(active, !w.settings, w.panel.Get() != Panel::None, prefs.wrap, prefs.wysiwyg,
      static_cast<float>(prefs.font_size), prefs.font_family).Key(active->id)
      .With(Padding(EdgeInsets::Symmetric(12, 0))) : StartPage(w, layout);
#else
  std::vector<View> pages;
  for (const auto& tab : book->pages) {
    pages.push_back(EditorPage(tab, tab == active && !w.settings, w.panel.Get() != Panel::None, prefs.wrap, prefs.wysiwyg,
                               static_cast<float>(prefs.font_size), prefs.font_family).Key(tab->id));
  }
  const auto inset = w.focus_mode ? std::max(12.0F, (window.ClientSize().width - 860) / 2)
                                  : layout.EditorInset();
  auto page = active ? IndexedPages(std::move(pages), book->active).With(Padding(EdgeInsets::Symmetric(inset, 0)))
                     : StartPage(w, layout);
#endif
  const bool overlay = w.panel.Get() != Panel::None;
  // Only the second layer changes. Keep the editor and its controller mounted.
  auto editor = Stack {
    std::move(page),
    overlay ? FloatingPanel(w) : View{},
  }.With(Grow(), Align(HorizontalAlignment::Stretch, VerticalAlignment::Stretch));
  View body = Column {
    Toolbar(w, options, layout),
    w.focus_mode ? View(Row{}) : View(Row{}.With(Frame{.height = 1.0F}, Background(Separator(c.on_surface)))),
#ifdef PLUMORA_WINDOWS_UPDATER
    inbox->update->notify && !w.focus_mode && !w.settings && !w.confirming && !w.busy
        ? WindowsUpdate(w, true) : View{},
#endif
    std::move(editor),
    active && prefs.status_bar && !w.focus_mode ? StatusBar(w, options, layout) : View{},
  }.With(stretch);
#ifndef PLUMORA_MOBILE
  if (overlay || w.focus_mode) body = std::move(body).On<ViewEvents::BackRequested>([back] { back(); });
#else
  if (active) body = std::move(body).On<ViewEvents::BackRequested>([back] { back(); });
#endif
  // IconButton derives its hover and press clip from the theme's normal surface.
  auto buttons = UseEnvironment<IconButtonStyle>();
  buttons.normal.corner_radii = CornerRadii{buttons.state_layer_size * 0.5F};
  auto settings = !w.settings ? View(Row{}) : w.shortcuts_page ? ShortcutsPage(w, options) : SettingsPage(w, options, help, layout);
  View root = Column {
#ifndef PLUMORA_MOBILE
    TitleBar(w, layout),
#endif
    IndexedPages({std::move(body), std::move(settings)}, w.settings ? 1 : 0).With(Grow()),
  }.With(stretch, Background(c.background)).On<ViewEvents::KeyIntercept>(intercept);
#ifndef PLUMORA_MOBILE
  root = WithTabDrop(std::move(root), w);
#endif
  return ProvideEnvironment(std::move(buttons), std::move(root));
}

void InstallActivationHandler(ApplicationContext& context) {
#ifdef PLUMORA_WINDOWS_UPDATER
  desktopupdater::MakeInstallHook(plumora::WindowsUpdates())(context);
#endif
  const auto inbox = std::make_shared<Session>();
  context.Provide(inbox);
  const auto app = UseApplication();
  const auto data = DataDirectory(app);
#if defined(PLUMORA_SIMULATE_MOBILE) || defined(PLUMORA_WINDOWS_STORE)
  data.CreateDirectories();
#endif
  inbox->history = std::make_shared<History>(data);
  inbox->recovery = std::make_shared<RecoveryFile>(data);
  inbox->restoring = inbox->recovery->file.Exists();
  auto saved = data.Child("preferences.ini").ReadString();
#ifndef PLUMORA_MOBILE
#ifndef PLUMORA_WINDOWS_STORE
  // Read the old desktop preferences only until a Plumora preference file exists.
  if (!saved.Succeeded() && !data.Child("preferences.ini").Exists()) {
    if (auto parent = data.Parent()) {
#if defined(_WIN32)
      if (auto root = parent->Parent()) saved = root->Child("Pluma").Child("data").Child("preferences.ini").ReadString();
#elif defined(__APPLE__)
      saved = parent->Child("dev.farna.pluma").Child("preferences.ini").ReadString();
#else
      saved = parent->Child("Pluma").Child("preferences.ini").ReadString();
#endif
    }
  }
#endif
  if (saved.Succeeded()) inbox->preferences = Preferences::Decode(saved.Value());
#else
  if (saved.Succeeded()) inbox->preferences = Preferences::Decode(saved.Value(), Preferences::Device::Mobile);
  else if (!data.Child("preferences.ini").Exists())
    inbox->preferences = Preferences::Decode({}, Preferences::Device::Mobile);
#endif
  if (const auto& startup = app.StartupActivation()) inbox->Receive(*startup);
  if (!inbox->restoring && inbox->files.empty() && inbox->preferences->startup == plumora::Startup::Blank)
    inbox->book.Update([](Book& tabs) { tabs.Add(); });
  context.OnActivation([inbox, app](ApplicationActivation activation) {
#ifndef PLUMORA_MOBILE
    if (std::holds_alternative<LaunchActivation>(activation)) {
      OpenLaunchWindow(app, *inbox);
      return;
    }
#endif
    inbox->Receive(activation);
  });
}

[[huxerui::composable]]
View WindowContent(State<Book> book) {
  const auto prefs = UseService<Session>()->preferences.Get();
  const bool dark = prefs.Dark(UseSystemThemeBrightness() == ThemeBrightness::Dark);
  const bool chinese = prefs.Chinese(UseEnvironment<Locale>().LanguageTag());
  const auto locale = Locale::FromLanguageTag(chinese ? "zh-Hans" : "en");
  return ProvideEnvironment(locale, ink::InkTheme(Notebook(book), dark ? ThemeBrightness::Dark : ThemeBrightness::Light));
}

View App() {
  const auto inbox = UseService<Session>();
#ifdef PLUMORA_WINDOWS_UPDATER
  Lifecycle([tasks = UseTaskScope(), updater = UseService<desktopupdater::DesktopUpdater>()] {
    if (updater->LastUpdateReport().status == desktopupdater::PostUpdateStatus::Succeeded) {
      tasks.Launch([updater]() -> Task<void> { co_await updater->ConfirmUpdateHealthAsync(); });
    }
  });
#endif
#ifndef PLUMORA_MOBILE
  Lifecycle([inbox] {
    // Closing the first desktop window should release its documents even if others stay open.
    return [inbox] { inbox->book = State<Book>{}; };
  });
#endif
  return WindowContent(inbox->book);
}

} // namespace plumora::ui

const huxerui::Application application{
    plumora::ui::App,
    {.window = plumora::ui::window_options, .show_debug_overlay = false,
#ifndef PLUMORA_MOBILE
     // Route launches to one session so windows share recovery storage and tab transfers.
     .single_instance = true,
#endif
     .application_hooks = {plumora::ui::InstallActivationHandler}}
};
