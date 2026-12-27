#pragma once

#include <huxerui/desktopupdater.h>

namespace plumora {
namespace du = huxerui::desktopupdater;

inline du::UpdaterConfig WindowsUpdates() {
  du::UpdaterConfig config;
  config.current_version = du::SemVer::Parse(PLUMORA_VERSION).value();
  config.source = du::JsonManifestSource{"https://farnaherry.github.io/Plumora/windows-x64.json"};
  auto& policy = config.verification;
  policy.allowed_hosts = {"farnaherry.github.io", "github.com", "release-assets.githubusercontent.com",
                          "objects.githubusercontent.com"};
  policy.public_keys = {du::Ed25519PublicKey::FromBase64(PLUMORA_UPDATE_KEY).value()};
  // Burn bundles aren't Authenticode-signed. Require our pinned Ed25519
  // signature over the version, format, target, SHA-256 and length instead.
  policy.verify_os_code_signature = false;
  policy.require_ed25519_signature = policy.require_https = policy.require_sha256 = true;
  policy.max_package_bytes = 128 * 1024 * 1024;
  return config;
}

inline bool IsPlumoraSetup(const du::ReleaseInfo& release) {
  const auto& a = release.asset;
  const std::string tag = "v" + release.version.ToString();
  // The upstream signature payload does not include the download URL.
  return a.format == du::PackageFormat::WindowsSetupExe && a.platform == du::PlatformKind::Windows &&
         a.architecture == du::Architecture::X64 && a.size_bytes.value_or(0) > 0 &&
         a.url == "https://github.com/FarnaHerry/Plumora/releases/download/" + tag +
                  "/Plumora-" + tag + "-windows-x64-Setup.exe";
}

struct UpdateStatus {
  enum class Phase { Idle, Checking, Current, Available, Downloading };
  Phase phase = Phase::Idle;
  std::optional<du::ReleaseInfo> release;
  bool notify = false;

  bool operator==(const UpdateStatus&) const = default;
  bool Running() const { return phase == Phase::Checking || phase == Phase::Downloading; }

  // The updater has already verified the signature and compared versions.
  static UpdateStatus Checked(const du::CheckResult& result, bool automatic) {
    if (!result.update_available) return {Phase::Current};
    if (!result.release || !IsPlumoraSetup(*result.release)) return {};
    return {Phase::Available, result.release, automatic};
  }
};
} // namespace plumora
