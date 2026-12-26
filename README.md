<img src="assets/pluma.svg" alt="" width="76" />

# Pluma

**English** · [简体中文](README.zh-CN.md) · [Website](https://farnaherry.github.io/Pluma/) · [GitHub Actions](https://github.com/FarnaHerry/Pluma/actions) · [MIT](LICENSE)

Pluma is a tabbed plain-text editor for Windows, Linux and macOS. The [Ink](https://github.com/FarnaHerry/HuxerUI-Ink) theme pairs a paper background with brush strokes and a small vermilion seal. The desktop interface is currently in Chinese.

- Open multiple files from the file picker or desktop. Each tab keeps its own cursor, undo history and unsaved text.
- A dot marks edited files. Pluma asks before discarding changes when you close a tab or quit.
- Find and replace all, wrap lines and adjust type size. Start with the system appearance or switch themes in the status bar.
- Preserve line endings and the UTF-8 BOM. Files are read into memory. Invalid UTF-8 and files containing NUL are rejected.

## Build and test

Install CMake 3.24+, Git and a C++20 toolchain. The first configure downloads pinned dependencies.

- Windows – MSVC + Windows SDK
- macOS – Xcode 26
- Ubuntu 24.04 – `sudo apt install g++-14 libgtk-4-dev libepoxy-dev libsoup-3.0-dev pkg-config` then run `export CC=gcc-14 CXX=g++-14`

```sh
git clone https://github.com/FarnaHerry/Pluma.git
cd Pluma
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --target Pluma text_file_tests tab_tests --parallel 4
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

## Development and releases

Pluma uses CMake, HuxerUI 0.9.5, Ink and Lib-CodeEditor. A [focus patch](cmake/editor-focus.patch) allows typing immediately after launch or tab switches. See [tools/icons.cjs](tools/icons.cjs) to regenerate the [icons](assets).

Code pushes to main and pull requests run [CI](.github/workflows/ci.yml) on three platforms. [Pages](.github/workflows/pages.yml) deploys the site from `docs/`. Pushing a tag such as `v0.1.0` runs [Release](.github/workflows/release.yml) to prepare a draft with three archives and SHA256SUMS.

Pluma’s original code is licensed under [MIT](LICENSE). Dependencies retain their own terms. The pinned Lib-CodeEditor revision lists its license as pending. Check permission before publishing binaries. See [third-party notices](THIRD_PARTY.md).
