#include "windows_update.h"
#include "updater_internal.h"

#include <iostream>

int main() {
  namespace du = huxerui::desktopupdater;
  // The URL is outside the signed payload. Exercise the new path with the original signed bytes.
  constexpr auto manifest = R"({
    "schema_version":1, "version":"0.1.6", "channel":"stable",
    "assets":[{"platform":"windows","arch":"x64","format":"windows_setup_exe",
    "url":"https://github.com/FarnaHerry/Plumora/releases/download/v0.1.6/Plumora-0.1.6-windows-x86_64.exe",
    "sha256":"3a9115221edd391e7521f65791648078105b6da59d02946e2ad2b482808a9fff",
    "size":4613105,"ed25519_sig":"X6l5svnvlufxFcSlrG2ftFz+jr/3yOeXyFs/p8gJc/77XoQGHK+DoTCuq4xwEsf37m/X0CnWx6TVvdBEKnpGBg=="}]
  })";
  auto config = plumora::WindowsUpdates();
  const du::UpdaterCapabilities env{.platform = du::PlatformKind::Windows, .architecture = du::Architecture::X64,
                                   .supported_formats = {du::PackageFormat::WindowsSetupExe}};
  auto result = du::detail::ParseCanonicalManifest(manifest, env, config.channel, config.allow_prerelease);
  if (!result.Succeeded() || !result.Value()) return 1;
  auto release = *result.Value();
  const auto valid = [&] {
    return plumora::IsPlumoraSetup(release) &&
           du::detail::ValidateReleaseCandidate(release, config.current_version, config.verification).Succeeded();
  };
  if (!valid()) {
    std::cerr << "Signed Plumora release did not validate\n";
    return 2;
  }
  using Status = plumora::UpdateStatus;
  const auto startup = Status::Checked({true, release}, true);
  if (!startup.notify || startup.phase != Status::Phase::Available || startup.release != release) return 8;
  const auto manual = Status::Checked({true, release}, false);
  if (manual.notify || manual.release != release) return 9;
  const auto current = Status::Checked({}, true);
  if (current.notify || current.release || current.phase != Status::Phase::Current) return 10;
  if (Status::Checked({true, std::nullopt}, true) != Status{}) return 11;
  for (auto path : {"v0.1.6/Plumora-v0.1.6-windows-x64-Setup.exe",
                    "v0.1.6/Plumora-v0.1.6-windows-x86_64.exe",
                    "v0.1.6/Plumora-0.1.6-windows-x86_64.zip",
                    "v0.1.6/Plumora-0.1.6-windows-arm64.exe",
                    "v0.1.7/Plumora-0.1.6-windows-x86_64.exe"}) {
    release.asset.url = std::string("https://github.com/FarnaHerry/Plumora/releases/download/") + path;
    if (valid() || Status::Checked({true, release}, true) != Status{}) return 3;
  }
  release = *result.Value();
  release.asset.sha256_hex[0] = '0';
  if (valid()) return 4;
  release = *result.Value();
  release.asset.ed25519_sig.reset();
  if (valid()) return 5;
  release = *result.Value();
  config.current_version = release.version;
  if (valid()) return 6;
  config.current_version = du::SemVer::Parse("1.0.0").value();
  if (valid()) return 7;
}
