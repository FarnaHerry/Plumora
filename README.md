<img src="assets/pluma.svg" alt="" width="76" />

# Pluma

**English** · [简体中文](README.zh-CN.md) · [Website](https://farnaherry.github.io/Pluma/) · [GitHub Actions](https://github.com/FarnaHerry/Pluma/actions) · [MIT](LICENSE)

Pluma is a tabbed plain-text editor for Windows, Linux and macOS. The [Ink](https://github.com/FarnaHerry/HuxerUI-Ink) theme pairs a paper background with brush strokes and a small vermilion seal.

- Open multiple files from the file picker or desktop. Each tab keeps its own cursor, undo history and unsaved text.
- A dot marks edited files. Pluma asks before discarding changes when you close a tab or quit.
- Find and replace all, wrap lines and adjust type size.
- On the main branch, language and theme follow the system independently. The status bar offers System, Simplified Chinese and English, plus monitor, sun and moon icons for System, Light and Dark. Choices persist across restarts. Other system languages fall back to English. These controls are newer than v0.1.0.
- Preserve line endings and the UTF-8 BOM. Files are read into memory. Invalid UTF-8 and files containing NUL are rejected.

## Download and install

Download archives from [Releases](https://github.com/FarnaHerry/Pluma/releases). The Linux repositories target x86-64 and require GTK 4.14+ and the runtime libraries checked by your package manager. The package and command are named `pluma-ink` to coexist with MATE’s Pluma.

Copy the APT or DNF commands from the [website](https://farnaherry.github.io/Pluma/#install) or import the matching configuration below.

- [APT 2.4+](https://farnaherry.github.io/Pluma/apt/pluma-ink.sources) → `/etc/apt/sources.list.d/pluma-ink.sources` → `sudo apt update && sudo apt install pluma-ink`
- [DNF](https://farnaherry.github.io/Pluma/rpm/pluma-ink.repo) → `/etc/yum.repos.d/pluma-ink.repo` → `sudo dnf install pluma-ink`

Verify the [signing key](platform/linux/pluma.asc) fingerprint `8FE0 D0E7 66B4 FBEA FDF4 F592 3674 1EFF 9A01 66DC`.

Alternatively, review [setup-repo.sh](https://farnaherry.github.io/Pluma/setup-repo.sh) and use `sudo bash setup-repo.sh` to configure and install or add `--repo-only` to configure only. Use one method to avoid duplicate sources.

## Build and test

Install CMake 3.24+, Git and a C++20 toolchain. The first configure downloads pinned dependencies.

- Windows – MSVC + Windows SDK
- macOS – Xcode 26
- Ubuntu 24.04 – `sudo apt install g++-14 libgtk-4-dev libepoxy-dev libsoup-3.0-dev pkg-config` then run `export CC=gcc-14 CXX=g++-14`

```sh
git clone https://github.com/FarnaHerry/Pluma.git
cd Pluma
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --target Pluma text_file_tests tab_tests preferences_tests --parallel 4
ctest --test-dir build -C Release --output-on-failure
cmake --install build --config Release --component Pluma --prefix dist
```

To reuse local HuxerUI 0.9.5 sources from mcpp, configure with `-DFETCHCONTENT_SOURCE_DIR_HUXERUI=/path/to/HuxerUI`.

## Keyboard shortcuts

| Action | Windows / Linux | macOS |
| --- | --- | --- |
| New tab | Ctrl+N / Ctrl+T | ⌘N / ⌘T |
| Close active tab | Ctrl+W | ⌘W |
| Next / previous tab | Ctrl+Tab / Ctrl+Shift+Tab | Ctrl+Tab / Ctrl+Shift+Tab |
| First eight tabs / last tab | Ctrl+1…8 / Ctrl+9 | ⌘1…8 / ⌘9 |
| Open files | Ctrl+O | ⌘O |
| Save / Save As | Ctrl+S / Ctrl+Shift+S | ⌘S / ⌘Shift+S |
| Find and replace | Ctrl+F / Ctrl+H | ⌘F / ⌘H |
| Close search | Esc | Esc |
| Increase / decrease / reset font size | Ctrl++ / Ctrl+− / Ctrl+0 | ⌘+ / ⌘− / ⌘0 |
| Keyboard shortcuts | F1 | F1 |

## Desktop integration

**Windows** Run `build/Release/Pluma.exe` after a Visual Studio build, or launch `dist/Pluma.exe`. Keep `Pluma.resources` beside it. The following command adds the staged app to Open With for the current user and preserves existing defaults.

```powershell
.\dist\associations.ps1
```

Supported extensions include `.txt`, `.md`, `.markdown`, `.log`, `.ini`, `.cfg`, `.json`, `.yaml`, `.yml`, `.csv`. Choose Pluma in Settings → Apps → Default apps. Run `.\dist\associations.ps1 -Unregister` from the original location before moving or deleting the app.

**Linux** Use `~/.local` as the install prefix, include `~/.local/bin` in the desktop session’s PATH and run `update-desktop-database ~/.local/share/applications`.

**macOS** Move `dist/Pluma.app` to Applications and select it in Finder’s Open With menu.

## Mobile previews

Mobile builds use a compact toolbar and safe-area layout. The menu offers close, Save As, wrapping and font size. The status bar includes the same theme and language controls as the desktop app. These builds are for testing and have no store signing.

- **Android ARM64** · On Linux, install JDK 17, Gradle 8.13, Ninja, Android SDK 36 and NDK 29.0.14206865. Set `ANDROID_HOME` and run `bash platform/android/build.sh` → `build-android/Pluma-android-arm64-debug.apk`.
- **iOS Simulator ARM64** · On Apple silicon with Xcode 26, run `bash platform/ios/build.sh` → `build-ios/Pluma.app`. `xcrun simctl install booted build-ios/Pluma.app` · `xcrun simctl launch booted dev.farna.pluma`.

## Development and releases

Pluma uses CMake, HuxerUI 0.9.5, Ink and Lib-CodeEditor. A [focus patch](cmake/editor-focus.patch) allows typing immediately after launch or tab switches. See [tools/icons.cjs](tools/icons.cjs) to regenerate the [icons](assets).

[CI](.github/workflows/ci.yml) checks Windows, Linux and Android. [Apple builds](.github/workflows/apple.yml) run independently on version tags, Apple configuration changes and manual dispatches. Their queues and failures do not block CI or releases.

Pushing `vX.Y.Z` runs [Release](.github/workflows/release.yml) to draft desktop archives, DEB, signed RPM and signed SHA256SUMS. When the draft is published, [Pages](.github/workflows/pages.yml) verifies stable release signatures and package metadata and rebuilds the APT and DNF indexes. Apple test artifacts are available separately in Actions.

The Astro website defaults to system appearance and language, with light, dark, Simplified Chinese and English overrides. Preview with `npm ci --prefix docs` and `npm run dev --prefix docs`.

Original Pluma code is licensed under [MIT](LICENSE). Dependencies retain their own terms. Permission to distribute Lib-CodeEditor binaries does not change the upstream source license. See [third-party notices](THIRD_PARTY.md).
