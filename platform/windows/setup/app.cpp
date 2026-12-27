// Adapted from HuxerUI's Windows installer template (v0.9.7).
// Copyright (c) 2026 HuxerUI. MIT license, see THIRD_PARTY.md.
#include <algorithm>
#include <filesystem>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <installer_resources.h>
#include <ink/ink.h>
#include "brand.h"
#include <huxerui/huxerui.h>
#include <huxerui/windows/installer.h>

using namespace huxerui;
using namespace huxerui::windows;
namespace installer_strings = installer::strings;

std::string InstallPathText(const std::filesystem::path& path) {
  const std::u8string value = path.u8string();
  return {value.begin(), value.end()};
}

std::optional<std::filesystem::path> ParseInstallPath(std::string_view value) {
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

View SecondaryAction(View action) {
  return std::move(action).With(ink::Outlined{});
}

std::vector<View> PromptActions(const InstallerHandle& installer, const InstallerPrompt& prompt) {
  std::vector<View> actions;
  for (const InstallerPromptChoice choice : prompt.choices) {
    StringVariant label = installer_strings::continue_action;
    switch (choice) {
    case InstallerPromptChoice::Ok:
      label = prompt.kind == InstallerPromptKind::FilesInUse ? installer_strings::close_apps : installer_strings::ok;
      break;
    case InstallerPromptChoice::Cancel:
      label = installer_strings::cancel;
      break;
    case InstallerPromptChoice::Abort:
      label = installer_strings::abort;
      break;
    case InstallerPromptChoice::Retry:
      label = installer_strings::retry;
      break;
    case InstallerPromptChoice::TryAgain:
      label = installer_strings::try_again;
      break;
    case InstallerPromptChoice::Ignore:
      label = installer_strings::ignore;
      break;
    case InstallerPromptChoice::Yes:
      if (prompt.kind == InstallerPromptKind::CloseApplications) {
        label = installer_strings::close_apps;
      } else if (prompt.kind == InstallerPromptKind::ForceCloseApplications) {
        label = installer_strings::force_close_apps;
      } else {
        label = prompt.kind == InstallerPromptKind::Restart ? installer_strings::restart_now : installer_strings::yes;
      }
      break;
    case InstallerPromptChoice::No:
      label = prompt.kind == InstallerPromptKind::Restart ? installer_strings::restart_later : installer_strings::no;
      break;
    case InstallerPromptChoice::Continue:
      label = installer_strings::continue_action;
      break;
    }
    View action = Button(std::move(label)).OnClick([installer, id = prompt.id, choice] {
      installer.Respond(id, choice);
    });
    if (!prompt.recommended || choice != *prompt.recommended) {
      action = SecondaryAction(std::move(action));
    }
    actions.push_back(std::move(action));
  }
  return actions;
}

[[huxerui::composable]]
View RestartDialog(const InstallerHandle& installer, const InstallerPrompt& prompt) {
  const ThemeSpec& theme = UseTheme();
  return Column {
    Text(installer_strings::restart_title, TextRole::Title),
    Text(installer_strings::restart_confirmation).With(Foreground(theme.colors.on_surface_variant)),
    Row(PromptActions(installer, prompt)).With(Spacing(10.0F), MainAlign(MainAxisAlignment::End)),
  }.With(
      Frame{.width = 420.0F},
      Padding(24.0F),
      Spacing(16.0F),
      Background(theme.colors.surface_container_high),
      CornerRadius(theme.shapes.large)
  );
}

[[huxerui::composable]]
View InstallerContent() {
  const InstallerHandle installer = UseInstaller();
  const WindowHandle window = UseWindow();
  const TaskScope tasks = UseTaskScope();
  const ThemeSpec& theme = UseTheme();
  const InstallerStatus status = installer.Status();
  auto destination = UseState<std::optional<TextEditingValue>>(std::nullopt);
  auto desktop_shortcut = UseState<std::optional<bool>>(std::nullopt);
  StringVariant eyebrow;
  StringVariant heading;
  std::vector<View> details;
  std::vector<View> leading_actions;
  std::vector<View> actions;
  bool is_completed = false;
  bool is_error_stage = false;

  const bool restart_prompt = status.prompt && status.prompt->kind == InstallerPromptKind::Restart;
  if (status.prompt && !restart_prompt) {
    eyebrow = installer_strings::action_required;
    heading = installer_strings::setup_needs_attention;
    if (status.prompt->kind == InstallerPromptKind::CloseApplications) {
      details.push_back(Text(installer_strings::apps_running));
    } else if (status.prompt->kind == InstallerPromptKind::ForceCloseApplications) {
      details.push_back(Text(installer_strings::force_close_warning).With(Foreground(theme.colors.error)));
    } else if (status.prompt->kind == InstallerPromptKind::FilesInUse) {
      details.push_back(Text(installer_strings::files_in_use));
    }
    if (!status.prompt->message.empty()) {
      details.push_back(ScrollView {
        Text(status.prompt->message).With(Foreground(theme.colors.on_surface_variant)),
      }.With(Grow()));
    }
    actions = PromptActions(installer, *status.prompt);
  } else if (status.phase == InstallerPhase::Detecting) {
    eyebrow = installer_strings::welcome;
    heading = installer_strings::preparing_setup;
    details.push_back(
        Text(installer_strings::checking_installed_version).With(Foreground(theme.colors.on_surface_variant))
    );
    details.push_back(ink::BrushProgress(status.progress));
  } else if (status.phase == InstallerPhase::Ready &&
             status.product == InstallerProductState::NewerVersion) {
    eyebrow = installer_strings::version_check;
    heading = installer_strings::newer_version_installed;
    details.push_back(Text(installer_strings::remove_newer_version)
                          .With(Foreground(theme.colors.on_surface_variant)));
    actions.push_back(
        Button(installer_strings::close).OnClick([window] { window.Close(); }).With(Frame{.min_width = 104.0F})
    );
  } else if (status.phase == InstallerPhase::Ready && status.product == InstallerProductState::SameVersion) {
    eyebrow = installer_strings::maintenance;
    heading = installer_strings::manage_installation;
    details.push_back(
        Text(installer_strings::already_installed).With(Foreground(theme.colors.on_surface_variant))
    );
    leading_actions.push_back(SecondaryAction(
        Button(installer_strings::uninstall).OnClick([installer] { installer.Uninstall(); })
    ));
    actions.push_back(
        SecondaryAction(Button(installer_strings::cancel).OnClick([window] { window.Close(); }))
    );
    actions.push_back(
        Button(installer_strings::repair)
            .OnClick([installer] { installer.Repair(); })
            .With(Frame{.min_width = 104.0F})
    );
  } else if (status.phase == InstallerPhase::Ready &&
             (status.product == InstallerProductState::Absent || status.product == InstallerProductState::Present)) {
    const bool is_update = status.product == InstallerProductState::Present;
    const TextEditingValue destination_value = destination->value_or(
        TextEditingValue::FromText(InstallPathText(status.default_destination))
    );
    const std::optional<std::filesystem::path> destination_path = ParseInstallPath(destination_value.text);
    const std::filesystem::path browse_initial = destination_path.value_or(status.default_destination);
    const bool create_desktop_shortcut =
        desktop_shortcut->value_or(status.default_create_desktop_shortcut);
    eyebrow = is_update ? installer_strings::update_stage : installer_strings::installation;
    heading = is_update ? installer_strings::ready_to_update : installer_strings::ready_to_install;
    details.push_back(
        Text(is_update ? installer_strings::update_options : installer_strings::installation_options)
            .With(Foreground(theme.colors.on_surface_variant))
    );
    if (is_update) {
      // Burn resolves the registered MSI location during detection. Don't
      // redirect an in-place upgrade or change the preflight process scope.
      details.push_back(Text(destination_value.text));
    } else {
      details.push_back(Row {
        TextField(destination_value)
            .Label(installer_strings::installation_folder)
            .LeadingIcon(ink::icons::folder)
            .Variant(TextFieldVariant::Outlined)
            .Validation(
                destination_path ? ValidationResult::None()
                                 : ValidationResult::Invalid(installer_strings::invalid_installation_folder)
            )
            .OnChanged([destination](const TextEditingValue& value) { destination = value; })
            .With(Grow()),
        SecondaryAction(
            Button(installer_strings::browse).OnClick([installer, destination, browse_initial, tasks] {
              tasks.Launch([installer, destination, browse_initial]() -> Task<void> {
                const std::optional<std::filesystem::path> selected =
                    co_await installer.ChooseDestinationAsync(browse_initial);
                if (selected) {
                  destination = TextEditingValue::FromText(InstallPathText(*selected));
                }
              });
            })
        ),
      }.With(
          Spacing(10.0F),
          CrossAlign(destination_path ? CrossAxisAlignment::End : CrossAxisAlignment::Center)
      ));
    }
    details.push_back(Row {
      ink::BrushCheckbox(installer_strings::create_desktop_shortcut, create_desktop_shortcut)
          .OnChanged([desktop_shortcut](bool enabled) { desktop_shortcut = enabled; }),
    }.With(CrossAlign(CrossAxisAlignment::Center)));
    actions.push_back(
        SecondaryAction(Button(installer_strings::cancel).OnClick([window] { window.Close(); }))
    );
    actions.push_back(
        Button(is_update ? installer_strings::update : installer_strings::install)
            .OnClick([installer, is_update, destination_path, create_desktop_shortcut] {
              if (destination_path) {
                installer.Install({
                    .destination = is_update ? std::nullopt : destination_path,
                    .create_desktop_shortcut = create_desktop_shortcut,
                });
              }
            })
            .With(Enabled(destination_path.has_value()), Frame{.min_width = 104.0F})
    );
  } else if (status.phase == InstallerPhase::Ready) {
    eyebrow = installer_strings::setup;
    heading = installer_strings::setup_could_not_continue;
    is_error_stage = true;
    details.push_back(
        Text(installer_strings::installed_version_unknown).With(Foreground(theme.colors.on_surface_variant))
    );
    actions.push_back(
        Button(installer_strings::close).OnClick([window] { window.Close(); }).With(Frame{.min_width = 104.0F})
    );
  } else if (status.phase == InstallerPhase::Planning || status.phase == InstallerPhase::Applying ||
             status.phase == InstallerPhase::Canceling) {
    eyebrow = installer_strings::installing;
    heading = installer_strings::installing_product;
    if (status.phase == InstallerPhase::Canceling) {
      eyebrow = installer_strings::rollback;
      heading = installer_strings::canceling_and_rolling_back;
    } else if (status.action == InstallerAction::Repair) {
      eyebrow = installer_strings::repairing;
      heading = installer_strings::repairing_product;
    } else if (status.action == InstallerAction::Uninstall) {
      eyebrow = installer_strings::removing;
      heading = installer_strings::uninstalling_product;
    }
    StringVariant progress_message = status.current_package.empty()
                                         ? StringVariant(installer_strings::operation_may_take_a_moment)
                                         : StringVariant(status.current_package);
    details.push_back(Text(std::move(progress_message)).With(Foreground(theme.colors.on_surface_variant)));
    details.push_back(ink::BrushProgress(status.progress));
    actions.push_back(
        SecondaryAction(Button(installer_strings::cancel).OnClick([installer] { installer.Cancel(); }))
    );
  } else if (status.phase == InstallerPhase::Completed) {
    eyebrow = installer_strings::complete;
    is_completed = true;
    StringVariant message;
    if (status.action == InstallerAction::Uninstall) {
      heading = installer_strings::application_removed;
      message = status.restart == InstallerRestart::Required ? installer_strings::application_removed_restart_message
                                                              : installer_strings::application_removed_message;
    } else if (status.action == InstallerAction::Repair) {
      heading = installer_strings::repair_complete;
      message = status.restart == InstallerRestart::Required ? installer_strings::repair_complete_restart_message
                                                             : installer_strings::repair_complete_message;
    } else {
      heading = installer_strings::installation_complete;
      message = status.restart == InstallerRestart::Required
                    ? installer_strings::installation_complete_restart_message
                    : installer_strings::installation_complete_message;
    }
    details.push_back(Text(std::move(message)).With(Foreground(theme.colors.on_surface_variant)));
    actions.push_back(
        Button(installer_strings::close).OnClick([window] { window.Close(); }).With(Frame{.min_width = 104.0F})
    );
  } else if (status.phase == InstallerPhase::Canceled) {
    eyebrow = installer_strings::canceled;
    heading = installer_strings::installation_canceled;
    details.push_back(
        Text(installer_strings::no_further_changes).With(Foreground(theme.colors.on_surface_variant))
    );
    actions.push_back(
        Button(installer_strings::close).OnClick([window] { window.Close(); }).With(Frame{.min_width = 104.0F})
    );
  } else if (status.failure) {
    eyebrow = installer_strings::setup_error;
    heading = installer_strings::installation_failed;
    is_error_stage = true;
    const bool busy = status.failure->code == 1618 || status.failure->code == 0x80070652U;
    StringVariant message = busy ? StringVariant(installer_strings::installer_busy)
                                 : StringVariant(status.failure->message);
    details.push_back(Text(std::move(message)).With(Foreground(theme.colors.error)));
    actions.push_back(
        Button(installer_strings::close).OnClick([window] { window.Close(); }).With(Frame{.min_width = 104.0F})
    );
  }

  const auto& c = theme.colors;
  const auto center = CrossAlign(CrossAxisAlignment::Center);
  const auto stretch = CrossAlign(CrossAxisAlignment::Stretch);
  auto title = WindowTitleBar {
    plumora::Brand(theme),
    Text("Plumora").Style({Font::System(15).WithWeight(FontWeight::SemiBold), c.on_surface}),
    Text(installer_strings::setup).Style({Font::System(13), c.on_surface_variant}),
    Text("v" PLUMORA_SETUP_VERSION).Style({Font::System(13), c.on_surface_variant}),
    Row{}.With(Grow(), Frame{.height = 44.0F}, WindowDragRegion{}),
  }.With(Spacing(10), Padding(EdgeInsets::Symmetric(12, 0)), Background(c.surface_container));

  auto header = Row {
    Column {
      Text(std::move(eyebrow)).Style({Font::System(13).WithWeight(FontWeight::SemiBold),
                                      is_error_stage ? c.error : c.secondary}),
      ink::Heading(std::move(heading)),
    }.With(Spacing(5), CrossAlign(CrossAxisAlignment::Start), Grow()),
    Image(is_completed ? ink::icons::check : ink::icons::bamboo)
        .Tint(is_completed ? c.secondary : c.on_surface_variant)
        .Fit(ImageFit::Contain).With(Frame{.width = 58.0F, .height = 58.0F}),
  }.With(center, Spacing(12));

  std::vector<View> footer;
  footer.insert(footer.end(), std::make_move_iterator(leading_actions.begin()),
                std::make_move_iterator(leading_actions.end()));
  footer.push_back(Spacer().With(Grow()));
  footer.insert(footer.end(), std::make_move_iterator(actions.begin()), std::make_move_iterator(actions.end()));

  Dialog restart_dialog;
  if (restart_prompt) {
    restart_dialog = Dialog{
        .visible = true,
        .content = [installer, prompt = *status.prompt] { return RestartDialog(installer, prompt); },
        .dismiss_on_cancel = true,
        .on_dismiss_request = [installer, id = status.prompt->id] { installer.Respond(id, InstallerPromptChoice::No); },
    };
  }

  return Column {
    std::move(title),
    Divider(),
    Column {
      std::move(header),
      Column(std::move(details)).With(Spacing(16), stretch, Grow()),
      Divider(),
      Row(std::move(footer)).With(Spacing(12), center),
    }.With(Padding(EdgeInsets::Symmetric(30, 22)), Spacing(18), stretch, Grow()),
  }.With(stretch, Background(c.background), Grow(), std::move(restart_dialog));
}

View InstallerPage() {
  return ink::InkTheme(InstallerContent());
}

const Application application{
    InstallerPage,
    {
        .window = {
            .title = "Plumora Setup v" PLUMORA_SETUP_VERSION,
            .initial_size = {652.0F, 438.0F},
            .minimum_size = Size{600.0F, 420.0F},
            .chrome_mode = WindowChromeMode::Custom,
            .title_bar_height = 44.0F,
        },
        .show_debug_overlay = false,
        .window_hooks = {InstallInstallerSession},
    },
};
