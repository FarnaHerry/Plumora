<img src="assets/plumora.svg" alt="" width="76" />

# Plumora

**English** · [简体中文](README.zh-CN.md) · [Website](https://farnaherry.github.io/Plumora/) · [GitHub Actions](https://github.com/FarnaHerry/Plumora/actions) · [MIT](LICENSE)

Plumora is a tabbed plain-text editor for Windows, Linux and macOS. The [Ink](https://github.com/FarnaHerry/HuxerUI-Ink) theme pairs a paper background with brush strokes and a small vermilion seal. The tab strip, toolbar, search panel, recent documents and theme controls use Ink’s brush icons.

- On desktop, open multiple files from the file picker or desktop. Each tab keeps its own cursor, undo history and unsaved text.
- Desktop windows and the Windows installer have rounded outer corners. Maximized and full-screen windows use straight edges. On X11 without a compositor, rounded corners require the X Shape extension and a build with libXext.
- On Windows, Plumora waits for the first frame before showing a new window so that a blank frame doesn't flash on screen. This also applies when you drag a tab into its own window.
- Launch Plumora again without a file from Windows Search, a Linux application menu or the macOS Dock to open a new window. It shows the start page or a blank document according to your settings. Previous tabs are restored only once. Opening a file from the OS still uses the most recently active window.
- The + button follows the tabs until they fill the strip, then stays at the right edge while tabs scroll.
- Drag sideways to reorder tabs. Other tabs slide into place as you move. Long titles fade at the end and stay in place when the close button appears. The close button uses the same 24 × 24 logical units for hover and clicks.
- Drag the only tab to move its desktop window, or onto another window's tab strip when multiple windows are open. With multiple tabs, drag into the editor or outside the window to detach a live window immediately. The tab keeps its horizontal position until release, then slides to the left without repositioning the window. On Wayland compositors without xdg-toplevel-drag-v1, the compositor places the detached window.
- Drag onto another tab strip to merge. Release to finish or press Esc to cancel. Moving the last tab closes the empty window and preserves the document and undo history.
- File → Open recent lists up to eight documents. Clear list removes the history without deleting files. Temporary file grants last only for this session.
- Find and replace floats over the editor. Expand it to replace one match or all matches and move the panel between the top and bottom. Click the line and column in the status bar to jump to a line.
- View → Focus mode hides the tabs, toolbar and status bar. The title bar keeps an exit button for touch screens.
- Settings → General → On startup offers Start page (default), Blank document and Restore previous tabs. Restoring reopens the last window's tabs in order, including unnamed drafts, the active tab, cursor positions and zoom. Files opened from the OS take focus.
- **Auto-save open files** defaults to on for Android and iOS and off for desktop. Your saved preference takes priority. When enabled, Plumora writes to writable files after about two idle seconds. On mobile, moving to the background first backs up drafts locally and then attempts to save without waiting. Untitled drafts stay on the device until you choose a destination. External edits pause auto-save. Use Save As to keep both versions.
- Unsaved edits are periodically backed up in plain text in the app's local data folder, including when the window goes into the background. After an unexpected exit Plumora recovers those drafts. If a file is missing, access expired or its contents conflict, the recovered copy requires Save As.
- Closing the last tab returns to the start page. A dot marks edited files. Closing a modified tab asks before discarding edits. Restore previous tabs keeps drafts when you exit the last window.
- Drag any empty space beside the desktop tabs to move the window. Use the toolbar below for undo, redo, open, save and find. File, Edit and View appear in the system menu bar on macOS.
- Markdown WYSIWYG is on by default for every document, including untitled notes and `.txt` files. Type directly in the formatted text. Turn off **View → Markdown WYSIWYG** or **Settings → Editing → Markdown WYSIWYG** to see the source. In wide windows click **Markdown** or **Source** in the status bar. The app remembers this choice across all tabs and restarts. Switching modes keeps your selection and undo history and leaves the original text unchanged.
- Use the Markdown menu to apply Body or H1–H6 to the current line or selection. The toolbar also offers bold, italic, strikethrough, lists and block quotes. In narrow windows, open the same menu for these commands. On mobile, tap the T dropdown. Formatting edits the Markdown source and can be undone. Code, task items and link labels are styled inline. Images are never downloaded, and tables remain editable as text.
- The status bar shows the cursor position, selection and character counts, zoom, line endings and encoding as space allows. Toggle it in View or Settings.
- Click the line ending in the status bar to convert the whole document to CRLF, LF, CR or Platform Default (CRLF on Windows, LF elsewhere). Undo reverses the conversion in one step. Enter and paste follow the current format. Opening a file preserves mixed endings.
- Search and preview editor fonts in Settings → Editing → Font. Choose the system font, monospace or a platform family. Android offers system font aliases. About Plumora at the bottom of Settings shows the version, license and repository link.
- Click the zoom percentage in the status bar to choose a preset or select Custom zoom and enter a whole number from 75% to 500% (for example, 135 or 135%). Press Enter to apply or Esc to cancel. Zoom affects only the current tab. Font size in Settings sets the base size for all tabs.
- Click the plus after the last tab to create a document. Hover over any tab and click its × to close it.
- Open Settings with the gear for language, theme, font size, word wrap and shortcuts. Language and theme follow the system independently. Choose Simplified Chinese or English and light or dark manually. Other system languages fall back to English. Choices persist across restarts.
- In Settings → New documents, choose the default encoding and line ending. The initial defaults are UTF-8 and Platform Default. Changes apply only to newly created documents, including blank documents created at startup.
- Open UTF-8, UTF-16 and UTF-32 (little- or big-endian), and GB18030 text. GBK and GB2312 files use the GB18030 reader and writer. Saving preserves the detected encoding, BOM and line endings.
- A BOM takes priority, followed by valid UTF-8. Detection can be ambiguous for short files and files without a BOM, especially UTF-16 with little ASCII text. Check the encoding in the status bar before editing. Files are read into memory. Decoded text containing NUL is rejected.
- If text looks wrong, click the encoding in the status bar and choose **Reopen with Encoding**. Pick an encoding or **Auto Detect** to reread the file from disk. Plumora prompts about unsaved edits and keeps the current document if reading fails. If detection fails on first open, use **File → Open with Encoding**.
- To convert the current text, click the encoding and choose **Save with Encoding**. UTF encodings are available with or without a BOM. Writable files are updated in place. For an untitled document, choose a destination. Saving keeps undo history and uses the new encoding for subsequent saves.

## Download and install

[Download Android ARM64](https://github.com/FarnaHerry/Plumora/releases/latest) · Official builds use a persistent signing key since v0.1.4. New packages use `Plumora-X.Y.Z-android-arm64.apk`. Older releases keep their original filenames. To switch from v0.1.3 or any debug build, back up documents outside the app, uninstall the old build and install the release APK. Later releases with the same signature can update it in place.

Download archives from [Releases](https://github.com/FarnaHerry/Plumora/releases). The Linux repositories target x86-64 and require GTK 4.14+ and the runtime libraries checked by your package manager. Starting with v0.1.1, the package and command are `plumora`. Installing this package replaces the original `pluma-ink` v0.1.0. If you used the old repository, disable its `/Pluma/` entry before importing the new configuration.

On Linux and macOS, quit Plumora before switching to a build using HuxerUI 0.10.0. The format used to forward launches and files to a running instance has changed.

**Local packages built after v0.1.11** configure updates during installation without downloading a key or running a second package manager. The DEB uses an APT 2.4+ source with an embedded public key and reuses an existing Plumora source. The RPM installs `/etc/yum.repos.d/plumora.repo` and `/etc/pki/rpm-gpg/PLUMORA` with package and metadata verification enabled. DNF may ask you to confirm the key on first use. Future updates arrive through your normal system updates.

For earlier packages or a one-command installation, review the [installation script](https://farnaherry.github.io/Plumora/setup-repo.sh) before running it. It detects APT or DNF, verifies the signing key, adds the repository and installs Plumora. Requires `curl` and GnuPG.

```sh
curl -fsSL https://farnaherry.github.io/Plumora/setup-repo.sh | sudo bash
```

To add the repository only, replace `sudo bash` with `sudo bash -s -- --repo-only`. For manual setup, skip the script and use the matching configuration below.

- [APT 2.4+](https://farnaherry.github.io/Plumora/apt/plumora.sources) → `/etc/apt/sources.list.d/plumora.sources` → `sudo apt update && sudo apt install plumora`
- [DNF](https://farnaherry.github.io/Plumora/rpm/plumora.repo) → `/etc/yum.repos.d/plumora.repo` → `sudo dnf install plumora`

Verify the [signing key](platform/linux/plumora.asc) fingerprint `8FE0 D0E7 66B4 FBEA FDF4 F592 3674 1EFF 9A01 66DC`.

## Build and test

Install CMake 3.24+, Git, Python 3 and a C++20 toolchain. The first configure downloads pinned dependencies. The build uses Python's standard library to generate GB18030 tables. The app does not require Python.

- Windows – MSVC + Windows SDK
- macOS – Xcode 26
- Ubuntu 24.04 – `sudo apt install g++-14 libgtk-4-dev libepoxy-dev libsoup-3.0-dev pkg-config` then run `export CC=gcc-14 CXX=g++-14`

```sh
git clone https://github.com/FarnaHerry/Plumora.git
cd Plumora
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --target Plumora plumora_tests --parallel 4
ctest --test-dir build -C Release --output-on-failure
cmake --install build --config Release --component Plumora --prefix dist
```

Run `./run.sh` on Linux or macOS, or `.\run.ps1` on Windows, to launch the most recently built desktop binary (`--release` or `--debug` selects a specific configuration, and extra arguments are passed as files to open).

To reuse local [HuxerUI 775ab77](https://github.com/HuxerUI/HuxerUI/commit/775ab771f72b65fd5207bac6029cced299286da1) sources from mcpp, configure with `-DFETCHCONTENT_SOURCE_DIR_HUXERUI=/path/to/HuxerUI`. To clear an older override and use the pinned archive, configure once with `-UFETCHCONTENT_SOURCE_DIR_HUXERUI`.

### Desktop layout preview

The title bar, toolbar, editor and status bar use the same theme background. Switching desktop tabs draws a vermilion stroke beneath the file name from left to right. With reduced motion enabled, the full stroke appears immediately. Desktop Release windows have a minimum client size of 600 × 360 logical units. Below 840 the toolbar groups Markdown actions into a menu. Tabs remain available.

```sh
cmake -S . -B build-debug -DCMAKE_BUILD_TYPE=Debug
cmake --build build-debug --config Debug --target Plumora --parallel 3
```

In desktop Debug, drag the window below 600 wide for the phone layout, down to 320 × 360. Widen it again to reveal the same tabs. The preview keeps desktop document handling, undo history and auto-save preferences. The **Develop** menu in the title bar can force a layout or resize the window. Ctrl+Shift+1 restores the desktop, Ctrl+Shift+2 selects a phone size, and Ctrl+Shift+3 previews a tablet. Use Command instead of Ctrl on macOS. Custom bindings take priority.

For a separate single-document simulation, configure a desktop Debug build with `-DPLUMORA_SIMULATE_MOBILE=ON`. It uses separate preferences and recovery data. Auto-save defaults to on and can write to real files. Use a device to verify permissions, soft keyboards and lifecycle events.

## Keyboard shortcuts

Press F1 or open Settings → Shortcuts. Select a command and press a new combination. Plumora identifies conflicts and keeps the previous binding. Press Esc to cancel recording or choose Restore defaults to reset all bindings. Recording on mobile requires a hardware keyboard. The table lists the defaults.

| Action | Windows / Linux | macOS |
| --- | --- | --- |
| New tab | Ctrl+N / Ctrl+T | ⌘N / ⌘T |
| Close active tab | Ctrl+W | ⌘W |
| Next / previous tab | Ctrl+Tab / Ctrl+Shift+Tab | Ctrl+Tab / Ctrl+Shift+Tab |
| First eight tabs / last tab | Ctrl+1…8 / Ctrl+9 | ⌘1…8 / ⌘9 |
| Open files | Ctrl+O | ⌘O |
| Save / Save As | Ctrl+S / Ctrl+Shift+S | ⌘S / ⌘Shift+S |
| Find / replace | Ctrl+F / Ctrl+H | ⌘F / ⌘H |
| Go to line | Ctrl+G | ⌘G |
| Focus mode | F8 | F8 |
| Undo / redo | Ctrl+Z / Ctrl+Y | ⌘Z / ⌘Shift+Z |
| Full screen | F11 | F11 |
| Toggle settings | Ctrl+, | ⌘, |
| Dismiss panel, return to editor or exit focus mode | Esc | Esc |
| Zoom in / out / reset current tab | Ctrl++ / Ctrl+− / Ctrl+0 | ⌘+ / ⌘− / ⌘0 |
| Keyboard shortcuts | F1 | F1 |

## Desktop integration

**Windows installer** Run `Plumora-X.Y.Z-windows-x86_64.exe`. Choose a folder on the first install. Upgrades keep the registered location. If you browse to a nonempty folder, setup suggests a `Plumora` subfolder. You can also type the exact path. Setup adds a Start menu entry, an Open With candidate and an optional desktop shortcut. The registration script below is for portable builds.

Save your work before upgrading. The wizard shows each step and automatically retries when Windows Installer is busy. If setup fails, you can copy error details and locate the log when available. After a successful install or upgrade, use **Launch app** when offered to open Plumora without elevation. Run the same installer again to repair or uninstall. Setup asks for confirmation before removal.

**Microsoft Store build (in preparation)** The [x64 MSIX](platform/windows/msix/README.md) has separate settings, recent files and draft recovery. Save drafts to files before switching editions or uninstalling. Windows manages Open With and updates. Settings → About Plumora opens Microsoft Store updates.

**Windows x64 updates (installer and portable)** If you use v0.1.14 or earlier, download the next installer manually from [Releases](https://github.com/FarnaHerry/Plumora/releases/latest) once. Older builds only recognize the previous installer filename.

Plumora checks for a new stable version once at startup by default. If one is available, a banner offers Download and install or Later. You can turn off Check for updates on startup under Settings → About Plumora and still check manually there. Startup checks are silent when offline or up to date.

Save your changes and close other Plumora windows before choosing Download and install. Only then does Plumora download the installer, verify its SHA-256 digest and Ed25519 signature, close the editor and open Ink Setup. Upgrades reuse the registered location. The portable build also opens Setup and leaves the portable directory intact.

**Windows portable** Run `build/Release/Plumora.exe` after a Visual Studio build, or launch `dist/Plumora.exe`. Keep `Plumora.resources` beside it. The following command adds the staged app to Open With for the current user and preserves existing defaults.

```powershell
.\dist\associations.ps1
```

Supported extensions include `.txt`, `.md`, `.markdown`, `.log`, `.ini`, `.cfg`, `.json`, `.yaml`, `.yml`, `.csv`. Choose Plumora in Settings → Apps → Default apps. Run `.\dist\associations.ps1 -Unregister` from the original location before moving or deleting the app.

**Building setup** Use Visual Studio x64 and the .NET 8 runtime. CMake uses the installer components bundled with the pinned HuxerUI revision and verifies WiX 5.0.2. Release builds take the version from the tag. The Burn wizard checks for running copies in the installed location before applying the MSI. The [Ink wizard](platform/windows/setup/app.cpp) shows the version in its custom title bar. The title bar and content share one background that follows the system theme during installation, updates, repairs and removal.

```powershell
cmake -S . -B build -A x64 -DPLUMORA_WINDOWS_SETUP=ON
cmake --build build --config Release --target PlumoraSetup --parallel 3
# build/Plumora-X.Y.Z-windows-x86_64.exe
```

**Linux** Use `~/.local` as the install prefix, include `~/.local/bin` in the desktop session’s PATH and run `update-desktop-database ~/.local/share/applications`.

**macOS** Move `dist/Plumora.app` to Applications and select it in Finder’s Open With menu.

## Mobile previews

Android and iOS open one document at a time. The editor fills the space below a single toolbar. Tap the back arrow to return to the start page. The ••• menu contains File, Edit and View, including Settings. If the system sends several files at once, only the first opens.

Before replacing or closing an edited document, choose Save, Discard or Keep editing. Cancelling the file picker or a failed read leaves the original in place. Choose **Restore last document** to resume on launch. Other unsaved drafts from older multi-tab sessions appear on the start page as recovered copies.

- **Android ARM64** · On Linux, install JDK 17, Gradle 8.13, Ninja, Android SDK 36 and NDK 29.0.14206865. Set `ANDROID_HOME` and run `bash platform/android/build.sh` → `build-android/Plumora-X.Y.Z-android-arm64-debug.apk`.
- **iOS Simulator ARM64** · On Apple silicon with Xcode 26, run `bash platform/ios/build.sh` → `build-ios/Plumora.app`. `xcrun simctl install booted build-ios/Plumora.app` · `xcrun simctl launch booted dev.farna.plumora`.

## Development and releases

Plumora uses CMake, [HuxerUI 775ab77](https://github.com/HuxerUI/HuxerUI/commit/775ab771f72b65fd5207bac6029cced299286da1), Ink 0.1.1 and Lib-CodeEditor. The [focus patch](cmake/editor-focus.patch) focuses the active tab. The [history patch](cmake/editor-history.patch) keeps undo and redo available when moving tabs between windows. See [tools/icons.cjs](tools/icons.cjs) to regenerate the [icons](assets).

[CI](.github/workflows/ci.yml) checks Windows, Linux and Android. [Apple builds](.github/workflows/apple.yml) run independently on version tags, Apple configuration changes and manual dispatches. Their queues and failures do not block CI or releases.

After v0.1.14, downloads follow `Plumora-X.Y.Z-os-arch.ext`. Windows uses `windows-x86_64` with `.exe` or `.zip`, Linux uses `linux-x86_64` with `.tar.gz`, `.deb` or `.rpm`, and Android uses `android-arm64.apk`. APT and DNF keep their native filenames. Verify downloads with `SHA256SUMS` and its OpenPGP signature `SHA256SUMS.asc`. Earlier releases keep their original filenames and signatures. Tags, release titles and [changelog](CHANGELOG.md) headings keep the `v` prefix.

Pushing `vX.Y.Z` runs [Release](.github/workflows/release.yml) to draft the Windows installer, desktop archives, release-signed Android ARM64 APK, DEB, signed RPM and signed SHA256SUMS. When the draft is published, [Pages](.github/workflows/pages.yml) verifies stable release signatures and package metadata and rebuilds the APT and DNF indexes. Apple test artifacts are available separately in Actions.

### Android signing

- Regular CI and local `bash platform/android/build.sh` builds use the debug key. Run `bash platform/android/build.sh release` to produce the unsigned release input for signing.
- Release signs with `apksigner` on a separate runner. Maintainers configure four GitHub repository secrets, `ANDROID_KEYSTORE_BASE64` (Base64-encoded JKS), `ANDROID_STORE_PASSWORD`, `ANDROID_KEY_ALIAS` and `ANDROID_KEY_PASSWORD`. Run Release manually on `main` with both fields blank to test signing without publishing.
- Verify a release download with the Android SDK command `apksigner verify --verbose --print-certs filename.apk`. The signing certificate SHA-256 fingerprint must be `5cb47b9082fae1b43fc811223f10f371ca559a8aa4076358bec710d4e3afb82a`.

## Website and license

The Astro website defaults to system appearance and language, with light, dark, Simplified Chinese and English overrides. Preview with `npm ci --prefix docs` and `npm run dev --prefix docs`.

Original Plumora code is licensed under [MIT](LICENSE). See [third-party notices](THIRD_PARTY.md) for the MIT license of Lib-CodeEditor and the terms of other dependencies.
