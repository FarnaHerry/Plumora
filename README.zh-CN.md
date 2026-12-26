<img src="assets/pluma.svg" alt="" width="76" />

# Pluma

[English](README.md) · **简体中文** · [项目主页](https://farnaherry.github.io/Pluma/) · [GitHub Actions](https://github.com/FarnaHerry/Pluma/actions) · [MIT](LICENSE)

Pluma 是一款面向 Windows、Linux 和 macOS 的多标签纯文本记事本。它采用 [Ink](https://github.com/FarnaHerry/HuxerUI-Ink) 的宣纸底色、墨色笔触和朱砂印。

- 从文件选择器或系统一次打开多个文件。每个标签页单独保留光标、撤销历史和未保存的文字。
- 文件名旁的圆点表示有未保存的修改。关闭标签页或退出前，Pluma 会提示确认。
- 查找、全部替换、自动换行和字号调节。启动时跟随系统外观，也可在底栏切换深浅色。
- 按原样保留换行符和 UTF-8 BOM。文件整体载入内存，含 NUL 或无效 UTF-8 的文件会被拒绝。

## 构建与测试

准备 CMake 3.24+、Git 和 C++20 编译器。首次配置会下载固定版本的依赖。

- Windows – MSVC + Windows SDK
- macOS – Xcode 26
- Ubuntu 24.04 – `sudo apt install g++-14 libgtk-4-dev libepoxy-dev libsoup-3.0-dev pkg-config` 并在配置前执行 `export CC=gcc-14 CXX=g++-14`

```sh
git clone https://github.com/FarnaHerry/Pluma.git
cd Pluma
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --target Pluma text_file_tests tab_tests --parallel 4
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

## 开发与发布

项目采用 CMake、HuxerUI 0.9.5、Ink 和 Lib-CodeEditor。构建时会应用 [焦点补丁](cmake/editor-focus.patch)，方便启动和切换标签页时直接打字。图标源文件位于 [assets](assets)，重建方式见 [tools/icons.cjs](tools/icons.cjs)。

主分支的代码变更和拉取请求会运行三平台 [CI](.github/workflows/ci.yml)。[Pages](.github/workflows/pages.yml) 从 `docs/` 部署主页。推送形如 `v0.1.0` 的标签会触发 [Release](.github/workflows/release.yml)，构建三个平台的压缩包和 SHA256SUMS，并创建发布草稿。

Pluma 原创代码采用 [MIT 协议](LICENSE)。第三方组件各自适用上游许可。当前固定的 Lib-CodeEditor 版本标注许可证待定，公开分发二进制包前请核实授权。详见 [第三方说明](THIRD_PARTY.md)。
