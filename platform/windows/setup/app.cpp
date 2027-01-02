// Adapted from HuxerUI's Windows installer template (see THIRD_PARTY.md).
// Copyright (c) 2026 HuxerUI. MIT license, see THIRD_PARTY.md.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <format>
#include <optional>
#include <string>
#include <vector>

#include <installer_resources.h>
#include <ink/ink.h>
#include <huxerui/huxerui.h>
#include <huxerui/windows/installer.h>

#include "brand.h"
#include "destination.h"
#include "window_frame.h"

using namespace huxerui;
using namespace huxerui::windows;
using namespace plumora::setup;
namespace installer_strings = installer::strings;

std::optional<std::uint64_t> AvailableSpace(const std::filesystem::path& drive) {
  ULARGE_INTEGER available{};
  if (drive.native().size() != 3 || GetDriveTypeW(drive.c_str()) != DRIVE_FIXED ||
      !GetDiskFreeSpaceExW(drive.c_str(), &available, nullptr, nullptr)) {
    return std::nullopt;
  }
  return available.QuadPart;
}

std::string DisplaySize(std::uint64_t bytes) {
  constexpr double mib = 1024.0 * 1024.0;
  if (bytes >= 1024 * 1024 * 1024) {
    return std::format("{:.1f} GiB", static_cast<double>(bytes) / (1024.0 * mib));
  }
  if (bytes < 1024 * 1024) {
    return std::format("{} KiB", (bytes + 1023) / 1024);
  }
  return std::format("{:.1f} MiB", static_cast<double>(bytes) / mib);
}

struct WizardLabels {
  StringResource options;
  StringResource operation;
  StringResource result;
  StringResource progress;
  StringResource completed;
};

WizardLabels OperationLabels(const InstallerStatus& status, bool remove) {
  using namespace installer::strings;
  if (status.action == InstallerAction::Uninstall || (!status.action && remove)) {
    return {maintenance, removing, uninstall_result, uninstalling_product, application_removed};
  }
  if (status.action == InstallerAction::Repair || status.product == InstallerProductState::SameVersion) {
    return {maintenance, repairing, repair_result, repairing_product, repair_complete};
  }
  if (status.product == InstallerProductState::Present) {
    return {update_options, update_stage, update_result, updating_product, update_complete};
  }
  return {installation_options, installation, install_result, installing_product, installation_complete};
}

enum class StepState { Pending, Active, Done, Failed, Canceled };

View WizardStep(StringResource label, StepState state, const ThemeSpec& theme) {
  const auto& colors = theme.colors;
  const bool active = state == StepState::Active;
  const Color color = active ? colors.primary : colors.on_surface_variant;
  View marker;
  if (state == StepState::Done) {
    marker = Image(ink::icons::check).Tint(colors.secondary).Fit(ImageFit::Contain);
  } else if (state == StepState::Failed || state == StepState::Canceled) {
    marker = Image(ink::icons::error).Tint(state == StepState::Failed ? colors.error : color).Fit(ImageFit::Contain);
  } else {
    marker = Canvas([active, color](PaintContext& paint, Size) {
      paint.StrokePath(Path::RoundedRect({2, 2, 16, 16}, CornerRadii{8}), color, {.width = 1.2F});
      if (active) paint.DrawCircle({10, 10}, 4.0F, color);
    });
  }
  return Row {
    std::move(marker).With(Frame{.width = 20.0F, .height = 20.0F}),
    Text(label).Style({Font::System(14).WithWeight(active ? FontWeight::SemiBold : FontWeight::Regular), color})
        .With(Grow()),
  }.With(Spacing(10), CrossAlign(CrossAxisAlignment::Center));
}

View WizardRail(const WizardLabels& labels, const InstallerStatus& status, const ThemeSpec& theme) {
  const auto& colors = theme.colors;
  StepState options = StepState::Done;
  StepState operation = StepState::Active;
  StepState result = StepState::Pending;
  if (status.phase == InstallerPhase::Detecting || status.phase == InstallerPhase::Ready) {
    options = StepState::Active;
    operation = StepState::Pending;
  } else if (status.phase == InstallerPhase::Completed) {
    operation = StepState::Done;
    result = StepState::Active;
  } else if (status.phase == InstallerPhase::Failed || status.phase == InstallerPhase::Canceled) {
    const auto stopped = status.phase == InstallerPhase::Failed ? StepState::Failed : StepState::Canceled;
    options = status.action ? StepState::Done : stopped;
    operation = status.action ? stopped : StepState::Pending;
    result = StepState::Active;
  }
  return Column {
    WizardStep(labels.options, options, theme),
    WizardStep(labels.operation, operation, theme),
    WizardStep(labels.result, result, theme),
    Spacer().With(Grow()),
    Image(ink::icons::bamboo).Tint(colors.secondary).Fit(ImageFit::Contain)
        .With(Frame{.width = 108.0F, .height = 108.0F}),
  }.With(Frame{.width = 190.0F}, Padding(EdgeInsets::Symmetric(22, 32)), Spacing(22),
         CrossAlign(CrossAxisAlignment::Start), Background(colors.surface_container), WindowDragRegion{});
}

View PathLabel(const std::string& path, Color color) {
  return Row {
    Image(ink::icons::folder).Tint(color).Fit(ImageFit::Contain).With(Frame{.width = 18.0F, .height = 18.0F}),
    Text(path).LineLimit(1).Overflow(TextOverflow::MiddleEllipsis).With(Foreground(color), Grow()),
  }.With(Spacing(10), CrossAlign(CrossAxisAlignment::Center));
}

View ElevatedAction(StringResource label) {
  static const auto shield = VectorAsset::Create({16, 16}, [](VectorBuilder& builder) {
    builder.FillPath(Path{}.MoveTo({8, 1}).LineTo({14, 3}).LineTo({14, 7}).QuadraticTo({14, 12}, {8, 15})
                         .QuadraticTo({2, 12}, {2, 7}).LineTo({2, 3}).Close()
                         .MoveTo({8, 2.5F}).LineTo({8, 7.5F}).LineTo({3.5F, 7.5F}).LineTo({3.5F, 4}).Close()
                         .MoveTo({8, 7.5F}).LineTo({12.5F, 7.5F}).QuadraticTo({12.5F, 11}, {8, 13.5F}).Close(),
                     Color::White(), PathFillRule::EvenOdd);
  });
  return Button(shield, label).With(Frame{.min_width = 112.0F});
}

View SecondaryAction(StringResource label) {
  return Button(label).Variant(ButtonVariant::Outlined).With(Frame{.min_width = 88.0F});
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
    const bool primary = prompt.recommended && choice == *prompt.recommended;
    actions.push_back(Button(std::move(label))
                          .Variant(primary ? ButtonVariant::Filled : ButtonVariant::Outlined)
                          .OnClick([installer, id = prompt.id, choice] { installer.Respond(id, choice); }));
  }
  return actions;
}

[[huxerui::composable]]
View Confirmation(StringResource title, StringResource message, std::vector<View> actions) {
  const ThemeSpec& theme = UseTheme();
  return Column {
    Text(title, TextRole::Title),
    Text(message).With(Foreground(theme.colors.on_surface_variant)),
    Row(std::move(actions)).With(Spacing(10), MainAlign(MainAxisAlignment::End)),
  }.With(
      Frame{.width = 456.0F},
      Padding(24.0F),
      Spacing(16.0F),
      Background(theme.colors.surface),
      CornerRadius(theme.shapes.large)
  );
}

StringVariant ProgressMessage(InstallerStep step) {
  switch (step) {
  case InstallerStep::Preparing:
    return installer_strings::preparing_files;
  case InstallerStep::ClosingApplications:
    return installer_strings::waiting_for_apps;
  case InstallerStep::ForceClosingApplications:
    return installer_strings::ending_apps;
  case InstallerStep::AwaitingElevation:
    return installer_strings::approving;
  case InstallerStep::Retrying:
    return installer_strings::retrying;
  case InstallerStep::Acquiring:
    return installer_strings::acquiring_files;
  case InstallerStep::Extracting:
    return installer_strings::extracting_files;
  case InstallerStep::Verifying:
    return installer_strings::verifying_files;
  case InstallerStep::Executing:
    return installer_strings::applying_changes;
  case InstallerStep::Validating:
    return installer_strings::checking_requirements;
  case InstallerStep::RemovingPreviousVersion:
    return installer_strings::removing_previous;
  case InstallerStep::InstallingFiles:
    return installer_strings::installing_files;
  case InstallerStep::RemovingFiles:
    return installer_strings::removing_files;
  case InstallerStep::UpdatingShortcuts:
    return installer_strings::updating_shortcuts;
  case InstallerStep::UpdatingRegistry:
    return installer_strings::updating_registry;
  case InstallerStep::Finalizing:
    return installer_strings::finalizing_changes;
  case InstallerStep::RollingBack:
    return installer_strings::rolling_back;
  case InstallerStep::WaitingForResult:
    return installer_strings::waiting_for_result;
  case InstallerStep::None:
    return installer_strings::operation_may_take_a_moment;
  }
  return installer_strings::operation_may_take_a_moment;
}

[[huxerui::composable]]
View InstallOptions(const InstallerHandle& installer, const InstallerStatus& status,
                    State<std::optional<TextEditingValue>> destination, State<std::optional<bool>> desktop_shortcut,
                    State<bool> browsing) {
  const auto& colors = UseTheme().colors;
  const auto tasks = UseTaskScope();
  auto editing = UseState(false);
  auto available = UseState<std::optional<std::uint64_t>>(std::nullopt);
  const auto value = destination->value_or(TextEditingValue::FromText(InstallPathText(status.default_destination)));
  const auto path = ParseInstallPath(value.text);
  const bool update = status.product == InstallerProductState::Present;
  const bool expanded = !update && (editing || !path);
  std::vector<View> fields;
  if (update && !status.installed_version.empty()) {
    fields.push_back(Row {
      Text(installer_strings::current_version).With(Foreground(colors.on_surface_variant)),
      Text(status.installed_version + "  →  " + status.target_version),
    }.With(Spacing(12), CrossAlign(CrossAxisAlignment::Center), Padding(EdgeInsets{.bottom = 10})));
  }
  fields.push_back(Divider());
  // Burn has already selected the registered MSI directory for an in-place update.
  std::vector<View> folder_row{
      Text(installer_strings::installation_folder)
          .Style({Font::System(14).WithWeight(FontWeight::SemiBold), colors.on_surface})
          .With(Grow()),
  };
  if (!update) {
    folder_row.push_back(Button(expanded ? installer_strings::collapse : installer_strings::change)
                             .Variant(ButtonVariant::Text)
                             .OnClick([editing, expanded] { editing = !expanded; })
                             .With(Enabled(path.has_value() && !browsing)));
  }
  fields.push_back(Row(std::move(folder_row)).With(CrossAlign(CrossAxisAlignment::Center)));
  if (expanded) {
    const auto initial = path.value_or(status.default_destination);
    fields.push_back(Row {
      TextField(value)
          .Variant(TextFieldVariant::Outlined)
          .Validation(path ? ValidationResult::None()
                           : ValidationResult::Invalid(installer_strings::invalid_installation_folder))
          .OnChanged([destination](const TextEditingValue& text) { destination = text; })
          .With(Grow(), Semantics{.label = installer_strings::installation_folder}),
      SecondaryAction(installer_strings::browse).OnClick([installer, destination, initial, tasks, browsing] {
        tasks.Launch([installer, destination, initial, browsing]() -> Task<void> {
          if (const auto selected = co_await installer.ChooseDestinationAsync(initial)) {
            browsing = true;
            const auto folder = co_await RunWorker(BrowsedDestination, *selected);
            destination = TextEditingValue::FromText(InstallPathText(folder));
            browsing = false;
          }
        });
      }),
    }.With(Spacing(10), CrossAlign(CrossAxisAlignment::Start), Enabled(!browsing)));
  } else {
    fields.push_back(PathLabel(value.text, colors.on_surface));
  }
  if (status.installed_size) {
    const auto drive = path ? path->root_path() : std::filesystem::path{};
    Lifecycle([drive, available] { available = AvailableSpace(drive); }, drive);
    std::vector<View> sizes{
        Text(UseString(installer_strings::estimated_size) + " " + DisplaySize(*status.installed_size))
            .Style({Font::System(13), colors.on_surface_variant}),
    };
    if (available->has_value()) {
      const auto bytes = available->value();
      const Color color = bytes < *status.installed_size ? colors.error : colors.on_surface_variant;
      sizes.push_back(Text(UseString(installer_strings::free_space) + " " + DisplaySize(bytes))
                          .Style({Font::System(13), color}));
    }
    fields.push_back(Flow(std::move(sizes)).With(Spacing(18), Padding(EdgeInsets{.bottom = 10})));
  }
  fields.push_back(Divider());
  fields.push_back(Row {
    ink::BrushCheckbox(installer_strings::create_desktop_shortcut,
                       desktop_shortcut->value_or(status.default_create_desktop_shortcut))
        .OnChanged([desktop_shortcut](bool enabled) { desktop_shortcut = enabled; }),
  }.With(Padding(EdgeInsets{.top = 8})));
  return Column(std::move(fields)).With(Spacing(12), CrossAlign(CrossAxisAlignment::Stretch));
}

[[huxerui::composable]]
View InstallerContent() {
  const InstallerHandle installer = UseInstaller();
  const WindowHandle window = UseWindow();
  plumora::UseWindowCorners(window);
  const TaskScope tasks = UseTaskScope();
  const ThemeSpec& theme = UseTheme();
  const InstallerStatus status = installer.Status();
  const auto app = UseApplication();
  const auto clipboard = app.Clipboard();
  auto copied = UseState(false);
  auto diagnostic_error = UseState(false);
  auto destination = UseState<std::optional<TextEditingValue>>(std::nullopt);
  auto browsing = UseState(false);
  auto desktop_shortcut = UseState<std::optional<bool>>(std::nullopt);
  auto remove = UseState(false);
  auto confirming = UseState(false);
  auto launch_failed = UseState(false);

  const auto labels = OperationLabels(status, remove);
  const bool ready = status.phase == InstallerPhase::Ready;
  const bool running = status.phase == InstallerPhase::Planning || status.phase == InstallerPhase::Applying;
  const bool canceling = status.phase == InstallerPhase::Canceling;
  const bool completed = status.phase == InstallerPhase::Completed;
  const bool failed = status.phase == InstallerPhase::Failed;
  const bool restart_prompt = status.prompt && status.prompt->kind == InstallerPromptKind::Restart;
  const bool can_cancel = running && status.step != InstallerStep::RollingBack &&
                          status.step != InstallerStep::WaitingForResult;
  const bool maintenance = ready && status.product == InstallerProductState::SameVersion;
  const bool installing = ready && (status.product == InstallerProductState::Absent ||
                                    status.product == InstallerProductState::Present);
  const std::string path = destination->has_value() ? destination->value().text
                                                    : InstallPathText(status.default_destination);
  const TextStyle title_style{Font::System(20).WithWeight(FontWeight::SemiBold), theme.colors.on_surface};
  StringVariant heading;
  std::vector<View> details;
  std::vector<View> actions;
  if (ready && status.recovering) {
    details.push_back(Text(installer_strings::recovered).With(Foreground(theme.colors.primary)));
  }
  if (status.prompt && !restart_prompt) {
    heading = installer_strings::setup_needs_attention;
    if (status.prompt->kind == InstallerPromptKind::CloseApplications) {
      details.push_back(Text(installer_strings::apps_running));
    } else if (status.prompt->kind == InstallerPromptKind::ForceCloseApplications) {
      details.push_back(Text(installer_strings::force_close_warning).With(Foreground(theme.colors.error)));
    } else if (status.prompt->kind == InstallerPromptKind::FilesInUse) {
      details.push_back(Text(installer_strings::files_in_use));
    }
    if (!status.prompt->message.empty()) {
      details.push_back(Text(status.prompt->message).With(Foreground(theme.colors.on_surface_variant)));
    }
    actions = PromptActions(installer, *status.prompt);
  } else if (status.phase == InstallerPhase::Detecting) {
    heading = installer_strings::preparing_setup;
    details.push_back(
        Text(installer_strings::checking_installed_version).With(Foreground(theme.colors.on_surface_variant))
    );
    details.push_back(ProgressBar());
  } else if (maintenance) {
    heading = installer_strings::manage_installation;
    const TextStyle hint{Font::System(13), theme.colors.on_surface_variant};
    details.push_back(Column {
      RadioButton(installer_strings::repair, !remove).OnChanged([remove](bool) { remove = false; }),
      Text(installer_strings::repair_description).Style(hint).With(Padding(EdgeInsets{.top = 4, .left = 24})),
    }.With(CrossAlign(CrossAxisAlignment::Start)));
    details.push_back(Divider());
    details.push_back(Column {
      RadioButton(installer_strings::uninstall, remove).OnChanged([remove](bool) { remove = true; }),
      Text(installer_strings::uninstall_description).Style(hint).With(Padding(EdgeInsets{.top = 4, .left = 24})),
    }.With(CrossAlign(CrossAxisAlignment::Start)));
    actions.push_back(SecondaryAction(installer_strings::cancel).OnClick([window] { window.Close(); }));
    if (remove) {
      actions.push_back(ElevatedAction(installer_strings::uninstall)
                            .OnClick([confirming] { confirming = true; })
                            .With(Background(theme.colors.error)));
    } else {
      actions.push_back(ElevatedAction(installer_strings::repair)
                            .OnClick([installer] { installer.Repair(); }));
    }
  } else if (installing) {
    const bool update = status.product == InstallerProductState::Present;
    heading = update ? installer_strings::ready_to_update : installer_strings::ready_to_install;
    const auto destination_path = update ? std::nullopt : ParseInstallPath(path);
    const bool shortcut = desktop_shortcut->value_or(status.default_create_desktop_shortcut);
    details.push_back(InstallOptions(installer, status, destination, desktop_shortcut, browsing));
    actions.push_back(SecondaryAction(installer_strings::cancel).OnClick([window] { window.Close(); }));
    actions.push_back(ElevatedAction(update ? installer_strings::update : installer_strings::install)
                          .OnClick([installer, destination_path, shortcut] {
                            installer.Install({
                                .destination = destination_path,
                                .create_desktop_shortcut = shortcut,
                            });
                          })
                          .With(Enabled(update || (destination_path.has_value() && !browsing))));
  } else if (ready) {
    const bool newer = status.product == InstallerProductState::NewerVersion;
    heading = newer ? installer_strings::newer_version_installed : installer_strings::setup_could_not_continue;
    const auto message = newer ? installer_strings::remove_newer_version : installer_strings::installed_version_unknown;
    details.push_back(Text(message).With(Foreground(theme.colors.on_surface_variant)));
  } else if (running || canceling) {
    heading = canceling ? installer_strings::canceling_and_rolling_back : labels.progress;
    StringVariant message = ProgressMessage(canceling ? InstallerStep::RollingBack : status.step);
    if (status.busy_retry && !canceling) {
      details.push_back(Row {
        Text(installer_strings::retry_busy),
        Text(std::to_string(status.busy_retry)),
      }.With(Spacing(6.0F)));
      details.push_back(ProgressBar());
    } else if (status.progress_known && !canceling) {
      const int percent = std::min(99, static_cast<int>(std::lround(status.progress * 100.0F)));
      details.push_back(Row {
        Text(std::move(message)).With(Foreground(theme.colors.on_surface_variant), Grow()),
        Text(std::to_string(percent) + "%").Style(title_style),
      }.With(Spacing(12.0F), CrossAlign(CrossAxisAlignment::Center)));
      details.push_back(ink::BrushProgress(status.progress));
    } else {
      details.push_back(Text(std::move(message)).With(Foreground(theme.colors.on_surface_variant)));
      details.push_back(ProgressBar());
    }
    if (!path.empty()) {
      details.push_back(PathLabel(path, theme.colors.on_surface_variant));
    }
    if (can_cancel) {
      actions.push_back(SecondaryAction(installer_strings::cancel).OnClick([confirming] { confirming = true; }));
    }
  } else if (completed) {
    heading = labels.completed;
    StringVariant message;
    if (status.action == InstallerAction::Uninstall) {
      message = status.restart == InstallerRestart::Required ? installer_strings::application_removed_restart_message
                                                              : installer_strings::application_removed_message;
    } else if (status.action == InstallerAction::Repair) {
      message = status.restart == InstallerRestart::Required ? installer_strings::repair_complete_restart_message
                                                             : installer_strings::repair_complete_message;
    } else {
      message = status.restart == InstallerRestart::Required
                    ? installer_strings::installation_complete_restart_message
                    : installer_strings::installation_complete_message;
    }
    details.push_back(Text(std::move(message)).With(Foreground(theme.colors.on_surface_variant)));
    if (status.action != InstallerAction::Uninstall && !path.empty()) {
      details.push_back(PathLabel(path, theme.colors.on_surface_variant));
    }
    const auto variant = status.can_launch && !launch_failed ? ButtonVariant::Outlined : ButtonVariant::Filled;
    actions.push_back(Button(installer_strings::close).Variant(variant).OnClick([window] { window.Close(); }));
    if (launch_failed) {
      details.push_back(Text(installer_strings::launch_failed).With(Foreground(theme.colors.error)));
    } else if (status.can_launch) {
      actions.push_back(Button(installer_strings::launch_app).OnClick([installer, window, launch_failed] {
        if (installer.LaunchApplication()) {
          window.Close();
        } else {
          launch_failed = true;
        }
      }));
    }
  } else if (status.phase == InstallerPhase::Canceled) {
    heading = installer_strings::operation_canceled;
    details.push_back(
        Text(status.elevation_canceled ? installer_strings::approval_canceled : installer_strings::no_further_changes)
            .With(Foreground(theme.colors.on_surface_variant))
    );
  } else if (status.failure) {
    heading = installer_strings::operation_failed;
    const bool busy = status.failure->code == 1618 || status.failure->code == 0x80070652U;
    StringVariant message = busy ? StringVariant(installer_strings::installer_busy)
                                 : StringVariant(status.failure->message);
    const auto code = std::format("0x{:08X}", status.failure->code);
    details.push_back(Text(std::move(message)).With(Foreground(theme.colors.on_surface_variant)));
    details.push_back(Text(code).Style({Font::Monospace(13), theme.colors.on_surface_variant}));
    std::vector<View> links;
    if (diagnostic_error) {
      details.push_back(Text(installer_strings::diagnostics_failed));
    }
    if (status.bundle_log.is_absolute()) {
      links.push_back(
          Button(installer_strings::show_log)
              .Variant(ButtonVariant::Text)
              .OnClick([app, tasks, diagnostic_error, log = status.bundle_log] {
                tasks.Launch([app, diagnostic_error, log]() -> Task<void> {
                  diagnostic_error = !(co_await app.RevealInFileManagerAsync(File(log.u8string())));
                });
              })
      );
    }
    if (clipboard) {
      links.push_back(
          Button(copied ? installer_strings::copied : installer_strings::copy_details)
              .Variant(ButtonVariant::Text)
              .OnClick([clipboard, copied, diagnostic_error, code, status] {
                const bool ok = clipboard->WriteText(code + "\n" + status.failure->message + "\n" +
                                                     InstallPathText(status.bundle_log) + "\n" +
                                                     InstallPathText(status.package_log));
                copied = ok;
                diagnostic_error = !ok;
              })
      );
    }
    if (!links.empty()) {
      details.push_back(Flow(std::move(links)).With(Spacing(8)));
    }
  }
  if (actions.empty() && (ready || failed || status.phase == InstallerPhase::Canceled)) {
    actions.push_back(Button(installer_strings::close).OnClick([window] { window.Close(); }));
  }

  Dialog dialog;
  if (restart_prompt) {
    dialog = Dialog{
        .visible = true,
        .content = [installer, prompt = *status.prompt] {
          return Confirmation(installer_strings::restart_title, installer_strings::restart_confirmation,
                              PromptActions(installer, prompt));
        },
        .dismiss_on_cancel = true,
        .on_dismiss_request = [installer, id = status.prompt->id] { installer.Respond(id, InstallerPromptChoice::No); },
    };
  } else if (confirming && !status.prompt && (maintenance || can_cancel)) {
    dialog = Dialog{
        .visible = true,
        .content = [installer, maintenance, confirming, danger = theme.colors.error] {
          return Confirmation(
              maintenance ? installer_strings::uninstall_title : installer_strings::cancel_title,
              maintenance ? installer_strings::uninstall_description : installer_strings::cancel_description,
              {
                  SecondaryAction(maintenance ? installer_strings::cancel : installer_strings::continue_action)
                      .OnClick([confirming] { confirming = false; }),
                  Button(maintenance ? installer_strings::uninstall : installer_strings::confirm_cancel)
                      .OnClick([installer, maintenance, confirming] {
                        confirming = false;
                        if (maintenance) {
                          installer.Uninstall();
                        } else {
                          installer.Cancel();
                        }
                      })
                      .With(Background(danger)),
              }
          );
        },
        .dismiss_on_cancel = true,
        .on_dismiss_request = [confirming] { confirming = false; },
    };
  }

  const bool options = !status.prompt && (installing || maintenance);
  std::vector<View> title;
  if (completed || failed) {
    title.push_back(Image(completed ? ink::icons::check : ink::icons::error)
                        .Tint(completed ? theme.colors.secondary : theme.colors.error)
                        .Fit(ImageFit::Contain).With(Frame{.width = 32.0F, .height = 32.0F}));
  }
  title.push_back(ink::Heading(std::move(heading)).With(Grow()));
  if (options) {
    title.push_back(Text(installer_strings::all_users).Style({Font::System(13), theme.colors.on_surface_variant}));
  }
  const auto& colors = theme.colors;
  auto title_bar = WindowTitleBar {
    plumora::Brand(theme),
    Text("Plumora").Style({Font::System(15).WithWeight(FontWeight::SemiBold), colors.on_surface}),
    Text(installer_strings::setup).Style({Font::System(13), colors.on_surface_variant}),
    Text("v" PLUMORA_SETUP_VERSION).Style({Font::System(13), colors.on_surface_variant}),
    Spacer().With(Grow()),
  }.With(Spacing(10), Padding(EdgeInsets::Symmetric(12, 0)));

  auto content = Column {
    ScrollView {
      Column {
        Row(std::move(title)).With(Spacing(12), CrossAlign(CrossAxisAlignment::Center)),
        Column(std::move(details)).With(Spacing(16), CrossAlign(CrossAxisAlignment::Stretch)),
      }.With(
          // Keep the side margins inside the scroll clip so hover and focus rings can extend past controls.
          Padding(EdgeInsets{.top = options ? 26.0F : 76.0F, .right = 36, .bottom = 12, .left = 36}),
          Spacing(options ? 20.0F : 22.0F),
          CrossAlign(CrossAxisAlignment::Stretch)
      ),
    }.With(Grow()),
    Row(std::move(actions)).With(
        Padding(EdgeInsets{.right = 36, .bottom = 30, .left = 36}),
        Spacing(10),
        MainAlign(MainAxisAlignment::End)
    ),
  }.With(Grow(), CrossAlign(CrossAxisAlignment::Stretch));

  return Column {
    std::move(title_bar),
    Row {
      WizardRail(labels, status, theme),
      std::move(content),
    }.With(Grow(), CrossAlign(CrossAxisAlignment::Stretch)),
  }.With(Grow(), CrossAlign(CrossAxisAlignment::Stretch), Background(colors.background), std::move(dialog));
}

View InstallerPage() {
  return ink::InkTheme(InstallerContent());
}

const Application application{
    InstallerPage,
    {
        .window = {
            .title = "Plumora Setup v" PLUMORA_SETUP_VERSION,
            .initial_size = {764, 512},
            .minimum_size = Size{700, 440},
            .center_on_open = true,
            .chrome_mode = WindowChromeMode::Custom,
            .title_bar_height = 44.0F,
        },
        .show_debug_overlay = false,
        .window_hooks = {InstallInstallerSession},
    },
};
