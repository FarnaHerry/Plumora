#include "ui/components.h"

#ifdef PLUMORA_WINDOWS_UPDATER
namespace plumora::ui {

using plumora::UpdateStatus;
using UpdatePhase = UpdateStatus::Phase;

void CheckUpdates(Workspace w, std::shared_ptr<desktopupdater::DesktopUpdater> updater, bool automatic) {
  auto state = w.session->update;
  if (state->Running() || !updater->Capabilities().can_install ||
      (automatic && !w.session->preferences->check_updates_on_startup)) return;
  w.session->update_owner = w.window;
  state = UpdateStatus{UpdatePhase::Checking};
  w.tasks.Launch([w, updater, state, automatic]() -> Task<void> {
    auto result = co_await updater->CheckForUpdateAsync();
    if (w.session->update_owner != w.window) co_return;
    w.session->update_owner.reset();
    if (automatic && !w.session->preferences->check_updates_on_startup) {
      state = UpdateStatus{};
      co_return;
    }
    state = result.Succeeded() ? UpdateStatus::Checked(result.Value(), automatic) : UpdateStatus{};
    if (!automatic && state->phase == UpdatePhase::Idle) w.toast.Show(msg::update_failed);
  });
}

bool ReadyForSetup(const Workspace& w) {
  return w.window.IsOpen() && (w.settings || w.session->update->notify) && !w.busy && !w.confirming &&
         !w.session->drag && !w.session->restoring && w.session->files.empty() &&
         w.session->hosts.size() == 1 &&
         std::ranges::none_of(w.book->pages, [](const auto& page) { return page->dirty.Get(); });
}

[[huxerui::composable]]
View WindowsUpdate(Workspace w, bool banner) {
  const auto updater = UseService<desktopupdater::DesktopUpdater>();
  if (!updater->Capabilities().can_install) return {};
  const auto state = w.session->update;
  const bool available = state->release.has_value();
  const auto action = [w, updater, state] {
    if (state->Running()) return;
    if (!state->release) {
      CheckUpdates(w, updater, false);
      return;
    }
    if (!ReadyForSetup(w)) {
      w.toast.Show(msg::update_blocked);
      return;
    }
    w.session->update_owner = w.window;
    state.Update([](auto& update) { update.phase = UpdatePhase::Downloading; });
    w.tasks.Launch([w, updater, state]() -> Task<void> {
      auto staged = co_await updater->DownloadAndVerifyAsync(*state->release);
      if (staged.Succeeded()) {
        desktopupdater::InstallOptions options;
        options.relaunch_after_install = false;
        options.quit_application = false;
        options.before_quit = [w]() -> Task<bool> {
          co_return ReadyForSetup(w) && w.session->Flush();
        };
        auto result = co_await updater->InstallAndRestartAsync(staged.Value(), std::move(options));
        if (result.Succeeded()) {
          // Use the normal close handler, including any edits during handoff.
          w.session->update_owner.reset();
          const bool close = ReadyForSetup(w);
          state = UpdateStatus{};
          if (close) w.window.Close();
          co_return;
        }
      }
      w.toast.Show(ReadyForSetup(w) ? msg::update_failed : msg::update_blocked);
      w.session->update_owner.reset();
      state = UpdateStatus{};
    });
  };
  std::string status;
  if (state->Running()) status = w.tr(available ? msg::update_downloading : msg::update_checking);
  else if (available) status = w.tr(msg::update_available, state->release->version.ToString());
  else if (state->phase == UpdatePhase::Current) status = w.tr(msg::update_current);
  const auto& c = UseTheme().colors;
  auto button = Button(available ? msg::update_install : msg::update_check).OnClick(action)
      .With(ink::Outlined{}, Enabled(!state->Running()));
  if (banner) {
    return Row {
      Text(status).Style({Font::System(14), c.on_surface}).With(Grow()),
      std::move(button),
      Button(msg::update_later).OnClick([state] {
        state.Update([](auto& update) { update.notify = false; });
      }).With(ink::Outlined{}, Enabled(!state->Running())),
    }.With(Spacing(12), CrossAlign(CrossAxisAlignment::Center), Padding(EdgeInsets::Symmetric(16, 6)),
           Background(c.surface_container_high));
  }
  return Row {
    std::move(button),
    Text(status).Style({Font::System(14), c.on_surface_variant}).With(Grow()),
  }.With(Spacing(12), CrossAlign(CrossAxisAlignment::Center));
}

} // namespace plumora::ui
#endif
