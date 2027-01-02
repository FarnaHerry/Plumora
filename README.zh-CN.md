<img src="assets/plumora.svg" alt="" width="76" />

# Plumora

[English](README.md) · **简体中文** · [项目主页](https://farnaherry.github.io/Plumora/) · [GitHub Actions](https://github.com/FarnaHerry/Plumora/actions) · [MIT](LICENSE)

Plumora 是一款面向 Windows、Linux 和 macOS 的多标签纯文本记事本。它采用 [Ink](https://github.com/FarnaHerry/HuxerUI-Ink) 的宣纸底色、墨色笔触和朱砂印。标签栏、工具栏、查找面板、最近文档和主题选项使用 Ink 的笔刷图标。

- 桌面端可从文件选择器或系统一次打开多个文件。每个标签页单独保留光标、撤销历史和未保存的文字。
- 桌面端窗口和 Windows 安装器的外框四角统一使用圆角，最大化或全屏时恢复直角。未启用合成器的 X11 桌面需要支持 X Shape 扩展，并在构建时启用 libXext。
- 在 Windows 上，Plumora 会等首帧绘制完成后再显示新窗口，避免闪出空白边框。将标签拖成独立窗口时也一样。
- 从 Windows 搜索、Linux 应用菜单或 macOS 程序坞再次启动 Plumora 时，如果未指定文件，会打开独立窗口。新窗口按设置显示起始页或空白文档，上次的标签页只恢复一次。通过系统打开文件时，仍使用最近激活的窗口。
- 加号跟随标签区末端，标签过多时固定在可见区域右侧。
- 左右拖动标签页可实时排序，相邻标签会滑动让位。长标题始终在末尾渐隐，悬停显示关闭按钮时文字保持原位。关闭按钮的点击和悬停范围均为 24 × 24 逻辑单位。
- 桌面端拖动唯一的标签页可移动整个窗口，存在多个窗口时也可拖入其他标签栏合并。有多个标签时，向下拖入编辑区或拖出窗口即可立即拆出跟随指针的新窗口。新窗口中的标签保留原来的横向位置，松手后标签滑回左侧，窗口留在原地。不支持 xdg-toplevel-drag-v1 的 Wayland 合成器由合成器决定新窗口位置。
- 按住标签移入另一窗口的标签栏即可合并，松开确定位置，按 Esc 取消。移走最后一个标签会收起空窗口，文档和撤销记录随标签移动。
- 「文件 → 最近打开的文件」最多保留 8 项。清空列表不会删除原文件。只获得临时访问权限的文件仅在本次会话中保留。
- 查找面板浮在编辑区上方，展开后可单次替换、全部替换，或将面板切换到编辑区下方。点击状态栏行列信息可跳转到指定行。
- 「查看 → 专注模式」隐藏标签、工具栏和状态栏。触屏设备可点击标题栏的退出按钮返回。
- 「设置 → 常规 → 启动时」提供起始页（默认）、新建空白文档、恢复上次打开的标签页。恢复时保留最后一个窗口的标签顺序、未命名草稿、当前页、光标和缩放。通过系统打开的文件优先显示。
- 「自动保存已打开的文件」在 Android 和 iOS 默认开启，桌面端默认关闭。已保存的开关选择优先。开启后，停止编辑约 2 秒会写回可写文件。手机切到后台时先在本机备份草稿，再立即尝试写回。未命名文档只保留本地草稿，直到你选择保存位置。检测到外部修改时会暂停自动保存，可用另存为保留两个版本。
- 未保存的内容会定期以明文备份到应用本地数据目录，窗口进入后台时也会备份。异常退出后可恢复草稿。若原文件丢失、授权失效或内容冲突，恢复的副本需要另存为。
- 关闭最后一个标签页后回到起始页。文件名旁的圆点表示有未保存的修改，关闭单个标签丢弃更改前会询问。选择恢复标签页后，退出最后一个窗口时会保留草稿。
- 桌面端可按住标签页旁的空白区域拖动窗口。下方的工具栏提供撤销、重做、打开、保存和查找。macOS 上的「文件」「编辑」「查看」位于系统菜单栏。
- 所有文档默认开启 Markdown 所见即所得，包括未命名草稿和 `.txt` 文件，可直接在排版后的文字中编辑。在「查看」或「设置 → 编辑」中关闭「Markdown 所见即所得」即可查看源码。宽窗口也可点击状态栏的「Markdown」或「源码」切换。此选项对所有标签页生效，重启后保留。切换时保留选区和撤销历史，原文不变。
- 在工具栏的 Markdown 菜单中，将当前行或选中行切换为正文或 H1–H6 标题。加粗、斜体、删除线、有序和无序列表、引用可直接点击工具栏图标，窄窗口下收进同一菜单。移动端点 T 下拉按钮。格式操作直接修改 Markdown 原文，可撤销。代码、任务列表和链接文字会实时排版，图片不会自动下载，表格保留文本形式。
- 状态栏按窗口宽度显示行列、选中字符数、总字符数、缩放比例、换行符和编码。可在「查看」或设置页中开关。
- 点击状态栏的换行符，可将全文统一为 CRLF、LF、CR，或选择「跟随平台」（Windows 用 CRLF，其他平台用 LF）。转换可一次撤销，回车和粘贴沿用当前格式。打开混合换行文件时保留原样。
- 「设置 → 编辑 → 字体」支持搜索和预览编辑器字体，可选择系统字体、等宽字体或平台提供的字体。Android 使用系统字体别名。设置底部的「关于 Plumora」显示版本、许可证和项目链接。
- 点击状态栏的缩放比例，选择预设比例，或点「自定义缩放」输入 75% 到 500% 之间的整数（如 135 或 135%）。按回车应用，按 Esc 取消。缩放仅影响当前标签页，设置中的字号决定所有标签页的基础字号。
- 点击最后一个标签后的加号新建文档。鼠标移到任意标签上会出现关闭按钮，点击叉号即可关闭该页。
- 点击齿轮打开设置页，可调整语言、主题、字号和自动换行，也可自定义快捷键。语言和主题默认独立跟随系统，支持简体中文、英文及浅色、深色。其他系统语言默认使用英文。更改在重启后保留。
- 在「设置 → 新建文档」中可选择默认编码和默认换行符，初始值为 UTF-8 和「跟随平台」。更改仅对之后新建的文档生效，包括启动时创建的空白文档。
- 支持 UTF-8、UTF-16 和 UTF-32（大端或小端）以及 GB18030 文本。GBK 和 GB2312 文件统一按 GB18030 读写。保存时保留识别到的编码、BOM 和换行符。
- 优先根据 BOM 识别编码，其次尝试 UTF-8。短文本和无 BOM 文件可能难以判断，尤其是很少包含 ASCII 字符的 UTF-16 文本。编辑前可在状态栏核对编码。文件整体载入内存，解码后含 NUL 的文本会被拒绝。
- 遇到乱码时，点击状态栏右侧的编码，选择「以其他编码重新打开」，从磁盘重新读取当前文件。可指定编码或恢复自动识别。重新打开前会提示处理未保存的修改，读取失败时保留原稿。文件无法自动打开时，可从「文件」→「以指定编码打开」选择编码和文件。
- 要转换当前文字的编码，点击状态栏编码，选择「以其他编码保存」。UTF 系列编码可选带或不带 BOM。可写文件会原地更新，未命名文档会提示选择保存位置。转换成功后保留撤销历史，后续保存沿用新编码。

## 下载与安装

[Android ARM64 下载](https://github.com/FarnaHerry/Plumora/releases/latest) · 从 v0.1.4 起，正式包使用固定的发布签名。新包命名为 `Plumora-X.Y.Z-android-arm64.apk`，历史附件保留原名。首次从 v0.1.3 或其他调试版切换时，请将文档备份到应用外，再卸载旧版并安装正式包。之后可直接安装使用同一正式签名的更新。

从 [Releases](https://github.com/FarnaHerry/Plumora/releases) 获取发布包。Linux 软件源面向 x86-64，要求 GTK 4.14+，具体依赖由包管理器检查。从 v0.1.1 开始，包名和命令都是 `plumora`，安装时会替换原来的 `pluma-ink` v0.1.0。旧软件源用户请先停用指向 `/Pluma/` 的源，再导入新配置。

在 Linux 和 macOS 上切换到基于 HuxerUI 0.10.0 的版本前，请先退出 Plumora。新版向运行中的实例转发启动请求和文件时使用了新的消息格式。

**v0.1.11 之后构建的本地安装包**会在安装时自动配置更新源，无需联网下载密钥或再次调用包管理器。DEB 使用内嵌公钥的 APT 2.4+ 源，已有 Plumora 源时直接复用。RPM 安装 `/etc/yum.repos.d/plumora.repo` 和 `/etc/pki/rpm-gpg/PLUMORA`，同时启用软件包和仓库元数据验签。DNF 首次使用时可能提示确认密钥。之后随系统正常更新即可。

旧版用户或希望一键安装的用户可使用[安装脚本](https://farnaherry.github.io/Plumora/setup-repo.sh)，自动识别 APT 或 DNF，核对签名公钥后添加软件源并安装 Plumora。需要 `curl` 和 GnuPG。

```sh
curl -fsSL https://farnaherry.github.io/Plumora/setup-repo.sh | sudo bash
```

仅添加软件源时，将末尾的 `sudo bash` 换成 `sudo bash -s -- --repo-only`。也可以跳过脚本，按发行版手动配置以下软件源。

- [APT 2.4+](https://farnaherry.github.io/Plumora/apt/plumora.sources) → `/etc/apt/sources.list.d/plumora.sources` → `sudo apt update && sudo apt install plumora`
- [DNF](https://farnaherry.github.io/Plumora/rpm/plumora.repo) → `/etc/yum.repos.d/plumora.repo` → `sudo dnf install plumora`

核对 [签名公钥](platform/linux/plumora.asc) 指纹 `8FE0 D0E7 66B4 FBEA FDF4 F592 3674 1EFF 9A01 66DC`。

## 构建与测试

准备 CMake 3.24+、Git、Python 3 和 C++20 编译器。首次配置会下载固定版本的依赖。构建时使用 Python 标准库生成 GB18030 映射表，运行程序无需安装 Python。

- Windows – MSVC + Windows SDK
- macOS – Xcode 26
- Ubuntu 24.04 – `sudo apt install g++-14 libgtk-4-dev libepoxy-dev libsoup-3.0-dev pkg-config` 并在配置前执行 `export CC=gcc-14 CXX=g++-14`

```sh
git clone https://github.com/FarnaHerry/Plumora.git
cd Plumora
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --target Plumora plumora_tests --parallel 4
ctest --test-dir build -C Release --output-on-failure
cmake --install build --config Release --component Plumora --prefix dist
```

编译后可在 Linux 或 macOS 上运行 `./run.sh`，在 Windows 上运行 `.\run.ps1`，自动启动最新构建的桌面程序（可用 `--release` 或 `--debug` 指定配置，其余参数直接作为待打开文件传入）。

若已通过 mcpp 获取 [HuxerUI 775ab77](https://github.com/HuxerUI/HuxerUI/commit/775ab771f72b65fd5207bac6029cced299286da1)，可在配置时追加 `-DFETCHCONTENT_SOURCE_DIR_HUXERUI=/path/to/HuxerUI`。若之前指定了旧版路径，配置时传入一次 `-UFETCHCONTENT_SOURCE_DIR_HUXERUI` 即可恢复使用仓库锁定的源码包。

### 桌面布局预览

标题栏、工具栏、正文和状态栏统一使用主题背景色。切换桌面标签时，文件名下方会从左向右画出一笔朱砂线。开启「减少动态效果」后直接显示完整笔触。桌面 Release 的窗口内容区最小为 600 × 360 逻辑单位，宽度低于 840 时 Markdown 工具收进菜单，保留多标签栏。

```sh
cmake -S . -B build-debug -DCMAKE_BUILD_TYPE=Debug
cmake --build build-debug --config Debug --target Plumora --parallel 3
```

桌面 Debug 窗口拖到宽度小于 600 时自动预览手机布局，最小可到 320 × 360。拉宽后显示原有标签页。预览沿用桌面端的文档管理、撤销历史和自动保存设置。标题栏的「开发」菜单可强制指定布局或切换尺寸。Ctrl+Shift+1 恢复桌面，Ctrl+Shift+2 切到手机尺寸，Ctrl+Shift+3 预览平板。macOS 使用 Command 代替 Ctrl。用户自定义快捷键优先。

需要单独测试移动端单文档逻辑时，可在桌面 Debug 配置时加上 `-DPLUMORA_SIMULATE_MOBILE=ON`。模拟构建使用独立的设置和恢复数据，默认开启自动保存，会写回实际文件。文件授权、软键盘和系统生命周期需在真机验证。

## 快捷键

按 F1 或进入「设置 → 快捷键」，点击命令后按下新组合键。冲突时会提示已占用该组合键的命令。Esc 取消录入，「恢复默认」重置全部快捷键。移动端录入组合键需外接键盘。下表列出默认值。

| 操作 | Windows / Linux | macOS |
| --- | --- | --- |
| 新建标签页 | Ctrl+N / Ctrl+T | ⌘N / ⌘T |
| 关闭当前标签页 | Ctrl+W | ⌘W |
| 下一页 / 上一页 | Ctrl+Tab / Ctrl+Shift+Tab | Ctrl+Tab / Ctrl+Shift+Tab |
| 前八页 / 最后一页 | Ctrl+1…8 / Ctrl+9 | ⌘1…8 / ⌘9 |
| 打开多个文件 | Ctrl+O | ⌘O |
| 保存 / 另存为 | Ctrl+S / Ctrl+Shift+S | ⌘S / ⌘Shift+S |
| 查找 / 替换 | Ctrl+F / Ctrl+H | ⌘F / ⌘H |
| 跳转到指定行 | Ctrl+G | ⌘G |
| 专注模式 | F8 | F8 |
| 撤销 / 重做 | Ctrl+Z / Ctrl+Y | ⌘Z / ⌘Shift+Z |
| 全屏 | F11 | F11 |
| 打开或关闭设置 | Ctrl+, | ⌘, |
| 收起面板、返回编辑器或退出专注模式 | Esc | Esc |
| 放大 / 缩小 / 重置当前页缩放 | Ctrl++ / Ctrl+− / Ctrl+0 | ⌘+ / ⌘− / ⌘0 |
| 自定义快捷键 | F1 | F1 |

## 桌面集成

**Windows 安装版** 运行 `Plumora-X.Y.Z-windows-x86_64.exe`。首次安装可更改目录，升级沿用原目录。通过「浏览」选择非空目录时，向导会建议使用 `Plumora` 子目录。也可直接输入完整路径。安装时可选择创建桌面快捷方式，向导会自动添加开始菜单项和「打开方式」候选项。安装版无需运行下方的便携版注册脚本。

升级前请保存文档。向导会显示安装步骤和进度，Windows Installer 忙时会自动重试。安装失败时可复制错误详情，有日志时还可定位日志文件。安装或升级成功后，如果向导提供「启动应用」，可直接以普通用户身份打开 Plumora。再次运行同版本安装包可修复或卸载，卸载前会再次确认。

**Microsoft Store 版（筹备中）** [x64 MSIX](platform/windows/msix/README.md) 单独保存设置、最近文件和恢复草稿。切换版本或卸载前，请先将草稿保存到文件。Windows 管理「打开方式」和更新，可从「设置 → 关于 Plumora」打开 Microsoft Store 更新页。

**Windows x64 更新（安装版和便携版）** v0.1.14 及更早版本只识别旧安装包名称。升级到采用新名称的版本时，请从 [Releases](https://github.com/FarnaHerry/Plumora/releases/latest) 手动下载安装一次。

默认每次启动时在后台检查一次稳定版。发现新版本后，工具栏下方会出现提示，可选择「下载并安装」或「稍后」。在「设置 → 关于 Plumora」中关闭「启动时自动检查更新」后，仍可手动检查。启动时离线或已是最新版本均不打扰。

请先保存修改并关闭其他 Plumora 窗口。点击「下载并安装」后程序才会下载安装包，校验 SHA-256 和 Ed25519 签名，通过后关闭编辑器并打开 Ink 安装向导。升级沿用原安装目录。便携版也会启动安装向导，保留原便携目录。

**Windows 便携版** 在 Visual Studio 构建后运行 `build/Release/Plumora.exe`，或从安装目录启动 `dist/Plumora.exe`。移动程序时请保留同级的 `Plumora.resources`。下面的命令将安装目录里的程序加入当前用户的「打开方式」，并保留现有默认应用。

```powershell
.\dist\associations.ps1
```

支持 `.txt`, `.md`, `.markdown`, `.log`, `.ini`, `.cfg`, `.json`, `.yaml`, `.yml`, `.csv`。可在「设置 → 应用 → 默认应用」选用 Plumora。移动或删除前用原路径运行 `.\dist\associations.ps1 -Unregister`。

**构建安装包** 使用 Visual Studio x64 和 .NET 8 运行时。CMake 使用 仓库锁定的 HuxerUI 安装组件，并校验 WiX 5.0.2。Release 从标签读取版本号，安装向导在执行 MSI 之前检查已安装目录中运行的 Plumora。安装、更新、修复和卸载界面共用 [Ink 安装向导](platform/windows/setup/app.cpp)。自定义标题栏显示版本号，与正文共用跟随系统主题的背景色。

```powershell
cmake -S . -B build -A x64 -DPLUMORA_WINDOWS_SETUP=ON
cmake --build build --config Release --target PlumoraSetup --parallel 3
# build/Plumora-X.Y.Z-windows-x86_64.exe
```

**Linux** 将安装前缀改为 `~/.local`，确保桌面会话的 PATH 包含 `~/.local/bin`，然后运行 `update-desktop-database ~/.local/share/applications`。

**macOS** 将 `dist/Plumora.app` 放进「应用程序」，在 Finder 中选择「打开方式」。

## 移动端预览

Android 和 iOS 一次只打开一份文档。文件名和常用操作共用一行，编辑区铺满下方可用空间。点返回箭头回到起始页，点右侧「•••」打开「文件」「编辑」「查看」菜单，设置位于「查看」中。系统同时传入多份文件时只打开第一份。

新建、打开其他文件或关闭当前文档前，如有未保存修改，可选择「保存」「放弃更改」或「返回编辑」。取消选文件或读取失败时，原文档会保留。启动行为可选「恢复上次的文档」。旧版多标签会话中的其他未保存内容可在起始页的「恢复的草稿」中逐份打开。

- **Android ARM64** · 在 Linux 上准备 JDK 17、Gradle 8.13、Ninja、Android SDK 36 和 NDK 29.0.14206865。设置 `ANDROID_HOME` 后从仓库根目录运行 `bash platform/android/build.sh` → `build-android/Plumora-X.Y.Z-android-arm64-debug.apk`.
- **iOS Simulator ARM64** · 在搭载 Apple 芯片的 Mac 上选择 Xcode 26，运行 `bash platform/ios/build.sh` → `build-ios/Plumora.app`. `xcrun simctl install booted build-ios/Plumora.app` · `xcrun simctl launch booted dev.farna.plumora`.

## 开发与发布

项目采用 CMake、[HuxerUI 775ab77](https://github.com/HuxerUI/HuxerUI/commit/775ab771f72b65fd5207bac6029cced299286da1)、Ink 0.1.1 和 Lib-CodeEditor。构建时会应用 [焦点补丁](cmake/editor-focus.patch)，和 [历史记录补丁](cmake/editor-history.patch)，切换标签后可直接打字，跨窗口移动后可继续撤销和重做。图标源文件位于 [assets](assets)，重建方式见 [tools/icons.cjs](tools/icons.cjs)。

[CI](.github/workflows/ci.yml) 检查 Windows、Linux 和 Android。[Apple 工作流](.github/workflows/apple.yml) 在版本标签、Apple 平台配置变更或手动触发时独立运行。macOS 和 iOS 的排队、失败都不阻塞主流程。

v0.1.14 之后的附件统一命名为 `Plumora-X.Y.Z-系统-架构.扩展名`。Windows 使用 `windows-x86_64`（`.exe`、`.zip`），Linux 使用 `linux-x86_64`（`.tar.gz`、`.deb`、`.rpm`），Android 使用 `android-arm64.apk`。APT 和 DNF 软件源保留发行版标准文件名。请用 `SHA256SUMS` 和 OpenPGP 签名 `SHA256SUMS.asc` 校验下载文件。历史附件与签名保持原样。标签、发布标题和[更新日志](CHANGELOG.md)标题保留版本前缀 `v`。

推送 `vX.Y.Z` 标签会触发 [Release](.github/workflows/release.yml)，生成 Windows 安装包、桌面压缩包、Android ARM64 正式签名 APK、DEB、已签名 RPM，以及附带签名的 SHA256SUMS。发布草稿转为正式版后，[Pages](.github/workflows/pages.yml) 校验稳定版签名和包信息，重建 APT 和 DNF 索引。Apple 的测试产物可单独在 Actions 中下载。

### Android 签名

- 日常 CI 和本地 `bash platform/android/build.sh` 使用 Debug 签名。运行 `bash platform/android/build.sh release` 仅生成未签名的 Release 构建，供签名步骤使用。
- Release 在独立运行器上用 `apksigner` 签名。维护者在 GitHub 仓库 Secrets 中配置 `ANDROID_KEYSTORE_BASE64`（Base64 编码的 JKS）、`ANDROID_STORE_PASSWORD`、`ANDROID_KEY_ALIAS` 和 `ANDROID_KEY_PASSWORD`。在 `main` 手动运行 Release 并留空两个输入，可测试签名而不发布。
- 用 Android SDK 的 `apksigner verify --verbose --print-certs 文件名.apk` 检查正式包。签名证书的 SHA-256 指纹应为 `5cb47b9082fae1b43fc811223f10f371ca559a8aa4076358bec710d4e3afb82a`。

## 网站与许可证

网站使用 Astro。运行 `npm ci --prefix docs` 和 `npm run dev --prefix docs` 预览。主题与语言默认跟随系统，可分别指定浅色、深色以及简体中文、英文。

Plumora 原创代码采用 [MIT 协议](LICENSE)。Lib-CodeEditor 的 MIT 许可和其他依赖的条款见[第三方说明](THIRD_PARTY.md)。
