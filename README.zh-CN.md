<img src="assets/pluma.svg" alt="" width="76" />

# Pluma

[English](README.md) · **简体中文** · [项目主页](https://farnaherry.github.io/Pluma/) · [GitHub Actions](https://github.com/FarnaHerry/Pluma/actions) · [MIT](LICENSE)

Pluma 是一款面向 Windows、Linux 和 macOS 的多标签纯文本记事本。它采用 [Ink](https://github.com/FarnaHerry/HuxerUI-Ink) 的宣纸底色、墨色笔触和朱砂印。

- 从文件选择器或系统一次打开多个文件。每个标签页单独保留光标、撤销历史和未保存的文字。
- 文件名旁的圆点表示有未保存的修改。关闭标签页或退出前，Pluma 会提示确认。
- 支持查找、全部替换、自动换行和字号调节。
- 主分支的语言和主题默认独立跟随系统。底栏可选「跟随系统」「简体中文」「English」。显示器、太阳、月亮图标分别对应系统外观、浅色和深色。偏好在重启后保留，非中文系统默认使用英文。这项更新尚未包含在 v0.1.0 中。
- 按原样保留换行符和 UTF-8 BOM。文件整体载入内存，含 NUL 或无效 UTF-8 的文件会被拒绝。

## 下载与安装

从 [Releases](https://github.com/FarnaHerry/Pluma/releases) 获取发布包。Linux 软件源面向 x86-64，要求 GTK 4.14+，具体依赖由包管理器检查。包名和命令都是 `pluma-ink`，可与 MATE 的 Pluma 共存。

在 [项目主页](https://farnaherry.github.io/Pluma/#install) 复制 APT 或 DNF 命令，也可以直接导入以下配置。两种方式任选一种。

- [APT 2.4+](https://farnaherry.github.io/Pluma/apt/pluma-ink.sources) → `/etc/apt/sources.list.d/pluma-ink.sources` → `sudo apt update && sudo apt install pluma-ink`
- [DNF](https://farnaherry.github.io/Pluma/rpm/pluma-ink.repo) → `/etc/yum.repos.d/pluma-ink.repo` → `sudo dnf install pluma-ink`

核对 [签名公钥](platform/linux/pluma.asc) 指纹 `8FE0 D0E7 66B4 FBEA FDF4 F592 3674 1EFF 9A01 66DC`。

也可以下载并检查 [setup-repo.sh](https://farnaherry.github.io/Pluma/setup-repo.sh)，用 `sudo bash setup-repo.sh` 配置并安装，追加 `--repo-only` 可只配置软件源。请勿重复安装两套源配置。

## 构建与测试

准备 CMake 3.24+、Git 和 C++20 编译器。首次配置会下载固定版本的依赖。

- Windows – MSVC + Windows SDK
- macOS – Xcode 26
- Ubuntu 24.04 – `sudo apt install g++-14 libgtk-4-dev libepoxy-dev libsoup-3.0-dev pkg-config` 并在配置前执行 `export CC=gcc-14 CXX=g++-14`

```sh
git clone https://github.com/FarnaHerry/Pluma.git
cd Pluma
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --target Pluma text_file_tests tab_tests preferences_tests --parallel 4
ctest --test-dir build -C Release --output-on-failure
cmake --install build --config Release --component Pluma --prefix dist
```

若已通过 mcpp 获取 HuxerUI 0.9.5，可在配置时追加 `-DFETCHCONTENT_SOURCE_DIR_HUXERUI=/path/to/HuxerUI`。

## 快捷键

| 操作 | Windows / Linux | macOS |
| --- | --- | --- |
| 新建标签页 | Ctrl+N / Ctrl+T | ⌘N / ⌘T |
| 关闭当前标签页 | Ctrl+W | ⌘W |
| 下一页 / 上一页 | Ctrl+Tab / Ctrl+Shift+Tab | Ctrl+Tab / Ctrl+Shift+Tab |
| 前八页 / 最后一页 | Ctrl+1…8 / Ctrl+9 | ⌘1…8 / ⌘9 |
| 打开多个文件 | Ctrl+O | ⌘O |
| 保存 / 另存为 | Ctrl+S / Ctrl+Shift+S | ⌘S / ⌘Shift+S |
| 查找和替换 | Ctrl+F / Ctrl+H | ⌘F / ⌘H |
| 收起查找 | Esc | Esc |
| 放大 / 缩小 / 重置字号 | Ctrl++ / Ctrl+− / Ctrl+0 | ⌘+ / ⌘− / ⌘0 |
| 快捷键帮助 | F1 | F1 |

## 桌面集成

**Windows** 在 Visual Studio 构建后运行 `build/Release/Pluma.exe`，或从安装目录启动 `dist/Pluma.exe`。移动程序时请保留同级的 `Pluma.resources`。下面的命令将安装目录里的程序加入当前用户的「打开方式」，并保留现有默认应用。

```powershell
.\dist\associations.ps1
```

支持 `.txt`, `.md`, `.markdown`, `.log`, `.ini`, `.cfg`, `.json`, `.yaml`, `.yml`, `.csv`。可在「设置 → 应用 → 默认应用」选用 Pluma。移动或删除前用原路径运行 `.\dist\associations.ps1 -Unregister`。

**Linux** 将安装前缀改为 `~/.local`，确保桌面会话的 PATH 包含 `~/.local/bin`，然后运行 `update-desktop-database ~/.local/share/applications`。

**macOS** 将 `dist/Pluma.app` 放进「应用程序」，在 Finder 中选择「打开方式」。

## 移动端预览

移动端使用安全区布局和紧凑工具栏，菜单内提供关闭当前页、另存为、换行和字号。底栏提供与桌面端相同的主题和语言选项。以下产物用于测试，不包含商店签名。

- **Android ARM64** · 在 Linux 上准备 JDK 17、Gradle 8.13、Ninja、Android SDK 36 和 NDK 29.0.14206865。设置 `ANDROID_HOME` 后从仓库根目录运行 `bash platform/android/build.sh` → `build-android/Pluma-android-arm64-debug.apk`.
- **iOS Simulator ARM64** · 在搭载 Apple 芯片的 Mac 上选择 Xcode 26，运行 `bash platform/ios/build.sh` → `build-ios/Pluma.app`. `xcrun simctl install booted build-ios/Pluma.app` · `xcrun simctl launch booted dev.farna.pluma`.

## 开发与发布

项目采用 CMake、HuxerUI 0.9.5、Ink 和 Lib-CodeEditor。构建时会应用 [焦点补丁](cmake/editor-focus.patch)，方便启动和切换标签页时直接打字。图标源文件位于 [assets](assets)，重建方式见 [tools/icons.cjs](tools/icons.cjs)。

[CI](.github/workflows/ci.yml) 检查 Windows、Linux 和 Android。[Apple 工作流](.github/workflows/apple.yml) 在版本标签、Apple 平台配置变更或手动触发时独立运行。macOS 和 iOS 的排队、失败都不阻塞主流程。

推送 `vX.Y.Z` 标签会触发 [Release](.github/workflows/release.yml)，生成桌面压缩包、DEB、已签名 RPM，以及附带签名的 SHA256SUMS。发布草稿转为正式版后，[Pages](.github/workflows/pages.yml) 校验稳定版签名和包信息，重建 APT 和 DNF 索引。Apple 的测试产物可单独在 Actions 中下载。

网站使用 Astro。运行 `npm ci --prefix docs` 和 `npm run dev --prefix docs` 预览。主题与语言默认跟随系统，可分别指定浅色、深色以及简体中文、英文。

Pluma 原创代码采用 [MIT 协议](LICENSE)。第三方组件保留各自许可，Lib-CodeEditor 的二进制分发授权不改变上游源码的许可状态。详见 [第三方说明](THIRD_PARTY.md)。
