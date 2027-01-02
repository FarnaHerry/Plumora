# Plumora

## v0.1.17

### 中文

- Windows 安装向导现在显示安装步骤、进度和所需空间。首次安装时可更改目录，升级时显示当前版本和目标版本，并沿用原目录。
- Windows Installer 忙时，向导会自动重试。安装失败时可复制错误详情并定位可用的日志文件。取消操作或卸载前会再次确认。安装或升级成功后，如有「启动应用」按钮，可直接以普通用户身份打开 Plumora。
- 更新 HuxerUI，改用上游的 Windows 首帧显示修复。使用 v0.1.14 或更早版本的 Windows 用户仍需手动升级一次。
- 本次提供 Windows x86_64、Linux x86_64 和 Android ARM64 安装包，未提供 macOS 或 iOS 安装包。

### English

- The Windows wizard now shows setup steps, progress and estimated disk space. Choose a folder on first install. Upgrades show the current and target versions and keep the existing folder.
- Setup retries when Windows Installer is busy. If setup fails, you can copy error details and locate the log when available. The wizard asks for confirmation before cancellation or removal. After installation or upgrade, use **Launch app** when offered to open Plumora without elevation.
- Updated HuxerUI to use its Windows first-frame fix. Windows users on v0.1.14 or earlier still need one manual upgrade.
- Packages are available for Windows x86_64, Linux x86_64 and Android ARM64. This release includes no macOS or iOS packages.

## v0.1.16

### 中文

- Windows、Linux 和 Android 现在可以打开并按原编码保存 UTF-8、UTF-16、UTF-32 和 GB18030 文本。GBK、GB2312 文件按 GB18030 读写。短文本和无 BOM 文件可能识别不准，遇到乱码可点击状态栏的编码，选择其他编码重新打开或保存。
- 点击状态栏的换行符，可将全文统一为 CRLF、LF、CR 或跟随平台。转换可一次撤销，混合换行文件打开时保留原样。在「设置 → 新建文档」中可指定默认编码和换行符。
- 点击状态栏的缩放比例，可选用 12 个预设或输入 75% 到 500% 之间的整数。每个标签页独立缩放，窄窗口按可用空间显示状态栏选项。
- Windows 窗口在首帧绘制完成后再显示，减少启动时的闪烁。使用 v0.1.14 或更早版本的 Windows 用户仍需手动升级一次。
- 本次提供 Windows x86_64、Linux x86_64 和 Android ARM64 安装包。macOS 和 iOS 构建为可选检查，本次未提供 Apple 平台安装包。

### English

- On Windows, Linux and Android, open and save UTF-8, UTF-16, UTF-32 and GB18030 text while preserving the original encoding. Plumora reads and writes GBK and GB2312 files as GB18030. Detection can be ambiguous for short files or files without a BOM. Click the encoding in the status bar to reopen or save with another encoding.
- Click the line ending in the status bar to convert the whole document to CRLF, LF, CR or the platform default in one undoable step. Mixed endings are preserved on open. Choose defaults for encoding and line endings in Settings → New documents.
- Click the zoom percentage in the status bar to choose one of 12 presets or enter a whole number from 75% to 500%. Each tab keeps its own zoom. Narrow windows show status bar controls as space allows.
- On Windows, the window appears after the first frame is ready to reduce startup flicker. Windows users on v0.1.14 or earlier still need one manual upgrade.
- Packages are available for Windows x86_64, Linux x86_64 and Android ARM64. macOS and iOS builds remain optional checks. This release includes no Apple packages.

## v0.1.15

### 中文

- **Windows 用户请手动升级一次。** v0.1.14 及更早版本无法识别新的安装包名称。保存文档并退出 Plumora 后，安装版请运行 `Plumora-0.1.15-windows-x86_64.exe`，便携版请下载同名 `.zip` 并解压。此后可在应用内检查更新。Microsoft Store 版单独分发，由商店管理更新。
- 下载文件名统一使用数字版本号和 `x86_64` 或 `arm64` 架构标识。请使用 `SHA256SUMS` 和 `SHA256SUMS.asc` 校验下载。Linux 的 APT 和 DNF 软件源保持原有配置。
- 升级到 HuxerUI 0.10.0，改进 Linux 窗口绘制和滚动。Linux 和 macOS 的单实例通信格式已变更，升级前请退出旧版。
- Android ARM64 正式签名包 `Plumora-0.1.15-android-arm64.apk` 可直接升级 v0.1.14 正式版。macOS 和 iOS 仍为可选构建，本次未提供 Apple 平台安装包。

### English

- **Windows users need one manual upgrade.** Versions through v0.1.14 cannot detect the renamed installer. Save your work and quit Plumora. Run `Plumora-0.1.15-windows-x86_64.exe` for an installed copy, or extract the matching `.zip` for a portable copy. You can check for future updates in the app. The Microsoft Store edition is distributed and updated separately.
- Downloads now use a numeric version and either `x86_64` or `arm64` in the filename. Verify downloads with `SHA256SUMS` and `SHA256SUMS.asc`. Existing APT and DNF repository settings still work.
- HuxerUI 0.10.0 improves rendering and scrolling on Linux. Quit Plumora before upgrading on Linux and macOS because the protocol for forwarding launches to a running instance has changed.
- The signed `Plumora-0.1.15-android-arm64.apk` upgrades the official v0.1.14 app in place. macOS and iOS builds remain optional and no Apple packages are included in this release.

## v0.1.14

### 中文

- 修复 Linux（含 Wayland 与触控板等指针设备）下的标签页拖拽排序、跨窗口合并与即刻拆窗。有多个标签时，向下拖入编辑区或拖出窗口会立即拆出新窗口；在支持 `xdg-toplevel-drag-v1` 的 Wayland 合成器（如 KDE Plasma 6）及 X11 上，拆出的窗口会实时跟随指针移动，按住移入任一窗口标签栏即可实时合并，按 Esc 取消并还原。不支持该协议的 Wayland 合成器由合成器决定拆出窗口的位置。
- Linux 下在 Plumora 窗口范围内拖拽标签或拆出窗口时统一显示握拳拖手光标。Wayland 下移至拒绝投放的第三方窗口上方时，光标形状仍受合成器控制。
- 仓库新增 `run.sh` 和 `run.ps1`，可在本地编译后直接启动最新构建的桌面程序，并支持通过 `--release` 或 `--debug` 选择配置及传入待打开文件。
- 本次标签拖拽修复仅影响 Linux 桌面版，Android 和 iOS 保持单文档布局。正式签名的 `Plumora-v0.1.14-android-arm64.apk` 可直接升级 v0.1.13 正式版。macOS 和 iOS 构建仍为可选检查。

### English

- Fixed tab drag reordering, cross-window merging and immediate window detachment on Linux, including Wayland sessions and non-mouse pointer devices such as touchpads. With multiple tabs, dragging into the editor or outside the window immediately detaches a live window; on Wayland compositors supporting `xdg-toplevel-drag-v1` (such as KDE Plasma 6) and on X11, the detached window follows the pointer live, merges back into any tab strip while held, and rolls back on Esc. On Wayland compositors without `xdg-toplevel-drag-v1`, the compositor places the detached window.
- Unified the tab-dragging cursor across Plumora windows on Linux to the grabbing hand cursor. On Wayland, cursor feedback over non-accepting third-party windows remains controlled by the compositor.
- Added `run.sh` and `run.ps1` in the repository root to launch the newest local desktop build, with `--release` and `--debug` flags and file argument forwarding.
- This tab-dragging fix only affects Linux desktop builds. Android and iOS retain their single-document layout. The signed `Plumora-v0.1.14-android-arm64.apk` upgrades the official v0.1.13 app in place. macOS and iOS checks remain optional.

## v0.1.13

### 中文

- 修复 Linux 上使用 Breeze 等 GTK 主题时，窗口四个圆角外残留淡淡的方形阴影的问题。圆角半径保持 12 个逻辑像素，最大化、全屏或平铺时仍使用直角。未启用合成器的 X11 桌面仍需 X Shape 扩展。
- 本次界面修复仅影响 Linux。正式签名的 `Plumora-v0.1.13-android-arm64.apk` 可直接升级 v0.1.12 正式版。macOS 和 iOS 构建仍为可选检查。

### English

- Fixed faint rectangular shadows outside the four rounded window corners on Linux with GTK themes such as Breeze. The radius stays at 12 logical pixels. Maximized, full-screen and tiled windows keep square corners. X11 desktops without a compositor still require the X Shape extension.
- This visual fix only affects Linux. The signed `Plumora-v0.1.13-android-arm64.apk` upgrades the official v0.1.12 app in place. macOS and iOS checks remain optional.

## v0.1.12

### 中文

- Windows、Linux、macOS 的主窗口、拆分窗口和 Windows 安装器统一使用 12 个逻辑像素的外框圆角，最大化或全屏时恢复直角。未启用合成器的 X11 桌面需要 X Shape 扩展。
- 直接安装 DEB 或 RPM 会自动配置 Plumora 更新源和签名公钥。DEB 使用 APT 2.4+ 的内嵌公钥，已有源时直接复用。RPM 启用软件包和仓库元数据验签，DNF 首次使用时可能提示确认密钥。无需另跑加源脚本。
- 正式签名的 `Plumora-v0.1.12-android-arm64.apk` 可直接升级 v0.1.11 正式版。Android 和 iOS 保持单文档布局，macOS 和 iOS 构建仍为可选检查。

### English

- Main and detached windows on Windows, Linux and macOS and the Windows installer now have a 12-unit corner radius. Maximized and full-screen windows keep square corners. X11 desktops without a compositor require the X Shape extension.
- Installing a local DEB or RPM sets up the Plumora update repository and public signing key. The DEB uses an embedded key on APT 2.4+ and reuses existing sources. The RPM enables signature checks for packages and repository metadata. DNF may ask you to confirm the key on first use.
- The signed `Plumora-v0.1.12-android-arm64.apk` upgrades the official v0.1.11 app in place. Android and iOS keep their single-document layout. macOS and iOS checks remain optional.

## v0.1.11

### 中文

- 从 Windows 搜索、Linux 应用菜单或 macOS 程序坞再次启动 Plumora 时，未指定文件就会新开窗口。新窗口按设置显示起始页或空白文档，已有草稿只恢复一次。通过系统打开文件时仍使用最近激活的窗口。
- 移除编辑区底部的留白，正文和滚动条可延伸至状态栏分隔线，保留顶部间距。
- Android 和 iOS 继续使用单文档模式。正式签名的 `Plumora-v0.1.11-android-arm64.apk` 可直接升级 v0.1.10 正式版。macOS 和 iOS 构建仍为可选检查。

### English

- Launching Plumora again without a file from Windows Search, a Linux application menu or the macOS Dock opens a new window. It shows the start page or a blank document according to your settings. Drafts are restored only once. Files opened from the OS still go to the most recently active window.
- The editor and scrollbar now extend to the status bar divider. Top spacing stays the same.
- Android and iOS keep single-document mode. The signed `Plumora-v0.1.11-android-arm64.apk` upgrades the official v0.1.10 app in place. macOS and iOS checks remain optional.

## v0.1.10

### 中文

- Windows、Linux 和 macOS 的长标签标题统一在末尾渐隐。鼠标移入或移出标签时，文件名保持原位。关闭图标缩小至 16 × 16，悬停和点击范围均为 24 × 24 逻辑单位。
- Windows 安装向导的标题栏与正文共用跟随系统主题的背景色，移除了两者之间的分隔线。
- Android 和 iOS 保持单文档布局。正式签名的 `Plumora-v0.1.10-android-arm64.apk` 可直接升级 v0.1.9 正式版。macOS 和 iOS 构建仍为可选检查。

### English

- On Windows, Linux and macOS, long tab titles now fade at the end and stay in place when the pointer enters or leaves a tab. The smaller 16 × 16 close icon has matching hover and click areas of 24 × 24 logical units.
- The Windows installer title bar and content now share one background that follows the system theme. The divider between them has been removed.
- Android and iOS keep the single-document layout. The signed `Plumora-v0.1.10-android-arm64.apk` upgrades the official v0.1.9 app in place. macOS and iOS checks remain optional.

## v0.1.9

### 中文

- Windows、Linux 和 macOS 的标签栏更紧凑。切换标签时，文件名下方会在约 180 毫秒内从左向右画出一笔朱砂线。系统启用「减少动态效果」时直接显示完整笔触。
- 标签宽度为选中时的字重预留空间，切换时相邻标签保持原位。鼠标悬停时显示圆角底色和关闭按钮，长文件名在按钮前渐隐。
- Android 和 iOS 保持单文档布局，无标签动画。正式签名的 `Plumora-v0.1.9-android-arm64.apk` 可直接升级 v0.1.8 正式版。macOS 和 iOS 构建仍为可选检查。

### English

- Windows, Linux and macOS now use more compact tabs. Switching tabs draws a vermilion stroke under the file name from left to right in about 180 ms. With reduced motion enabled, the full stroke appears immediately.
- Tabs reserve space for the selected font weight so adjacent tabs stay in place. Hovering reveals a rounded background and a close button. Long names fade before the button.
- Android and iOS retain their single-document layout without tab animations. The signed `Plumora-v0.1.9-android-arm64.apk` upgrades the official v0.1.8 app in place. macOS and iOS checks remain optional.

## v0.1.8

### 中文

- 浅色和深色主题下，标题栏、工具栏、正文和状态栏共用同一背景色。当前标签用浅底色和短下划线标记。窄窗口下收起部分工具，查找替换面板随窗口调整宽度。
- 所有文档默认开启 Markdown 所见即所得编辑。可在「查看」菜单切回源码，保留原文、选区和撤销历史。
- Windows x64 默认在启动时检查更新，发现新版后提示。可在设置中关闭，下载和安装仍需手动确认。
- Android 和 iOS 默认自动保存可写且未被外部修改的文件，保留已有开关选择。未命名文档留在本地草稿，切到后台时先备份再尝试写回。正式签名的 `Plumora-v0.1.8-android-arm64.apk` 可直接升级 v0.1.7 正式版。
- 桌面正式版保留多标签和 600 × 360 的最小窗口限制。拖动窗口预览手机布局仅在桌面 Debug 构建中提供。macOS 和 iOS 构建仍为可选检查，本次未在 Apple 设备上验证。

### English

- The title bar, toolbar, editor and status bar share one background in both themes. A subtle fill and short underline mark the active tab. Narrow windows group formatting tools and resize the find and replace panel.
- Live Markdown editing is on by default for all documents. Switch to source in the View menu without losing text, selection or undo history.
- Windows x64 checks for updates at startup and shows a notice when a newer version is available. You can turn this off in Settings. Downloads and installation still require confirmation.
- Android and iOS now default to auto-saving writable files that have not changed externally. Existing preferences are preserved. Untitled drafts stay local, and Plumora backs up edits before writing files when the app goes into the background. The signed `Plumora-v0.1.8-android-arm64.apk` upgrades the official v0.1.7 app in place.
- Desktop releases retain tabs and a minimum window size of 600 × 360 logical units. Resize to preview phone layouts in desktop Debug builds only. macOS and iOS builds remain optional. This version has not been tested on Apple devices.

## v0.1.7

### 中文

- Linux 继续提供 `plumora_0.1.7-1_amd64.deb` 和 `plumora-0.1.7-1.x86_64.rpm`，现有 APT 和 DNF 用户可直接升级。
- Windows x64 新增「设置 → 关于 Plumora → 检查更新」。下载后验证 Ed25519 签名和 SHA-256，再打开 Ink 安装向导。升级沿用原安装位置，修复完成后单独提示，「打开方式」显示名改为 Plumora。
- 旧版还没有更新入口，请手动安装 v0.1.7。便携版的更新入口也会启动安装向导，保留原便携目录。
- 桌面端标签栏滚动时，加号固定在可见区域右侧。Android 和 iOS 使用铺满窗口的单文档视图，新建或打开另一份文档前提示处理未保存修改。
- 正式签名的 `Plumora-v0.1.7-android-arm64.apk` 恢复小写扩展名，可直接升级 v0.1.6 正式版。macOS 和 iOS 构建仍为可选检查。

### English

- Linux packages retain their distribution names, `plumora_0.1.7-1_amd64.deb` and `plumora-0.1.7-1.x86_64.rpm`. Existing APT and DNF users can upgrade in place.
- On Windows x64, use Settings → About Plumora → Check for updates. Plumora verifies the Ed25519 signature and SHA-256 digest before opening Ink Setup. Upgrades reuse the installed location, repairs have a dedicated completion message, and Open With registers the name Plumora.
- Install v0.1.7 manually to get the new updater. In portable builds it also opens Setup and leaves the portable folder intact.
- The new-tab button stays at the right edge of the visible desktop tab strip while tabs scroll. Android and iOS show one full-width document and prompt about unsaved edits before switching documents.
- The release-signed `Plumora-v0.1.7-android-arm64.apk` uses a lowercase extension and updates the official v0.1.6 build in place. macOS and iOS checks remain optional.

## v0.1.6

### 中文

- 更新至 [HuxerUI 0.9.7](https://github.com/HuxerUI/HuxerUI/releases/tag/v0.9.7) 和 [Ink 0.1.1](https://github.com/FarnaHerry/HuxerUI-Ink/releases/tag/v0.1.1)。撤销、重做、保存、查找导航和最近文档等改用笔刷图标。菜单勾选标记在右侧对齐。
- 纯图标按钮使用圆形反馈。悬停标签时只高亮整页签，长标题在关闭按钮前渐隐。
- 拖动排序时相邻标签滑动让位，加号保持可见。桌面端拆窗保留抓取位置，松开后仅标签滑回左侧。改进了拖动光标及单标签窗口合并。Wayland 的窗口位置和系统拖动反馈仍受合成器控制，未在 KDE 和 macOS 实机验证。
- Windows 安装向导采用带版本号的自定义标题栏和跟随系统的 Ink 主题。新版 HuxerUI 改善了 Windows 窗口恢复后的渲染和 Android 软键盘动画。
- 正式签名的 `Plumora-v0.1.6-android-arm64.APK` 可直接升级 v0.1.5 正式版。调试版用户请先备份文档，再卸载调试版。

### English

- Updated to [HuxerUI 0.9.7](https://github.com/HuxerUI/HuxerUI/releases/tag/v0.9.7) and [Ink 0.1.1](https://github.com/FarnaHerry/HuxerUI-Ink/releases/tag/v0.1.1). Undo, redo, save, search navigation and recent documents now use Ink brush icons. Menu checkmarks align on the right.
- Icon buttons have circular feedback. Hovering highlights the whole tab, and long titles fade out before the close button.
- Tabs slide aside during reordering and keep the new-tab button visible. Detached windows retain the grab point. Only the tab slides left on release. Improved drag cursors and merging single-tab windows. Wayland compositors control placement and drag feedback. Desktop dragging has not been tested on KDE or macOS hardware.
- Windows setup now uses a custom title bar with the version number and follows the system theme with Ink. HuxerUI improves rendering after restoring a Windows window and synchronizes Android keyboard transitions.
- The release-signed `Plumora-v0.1.6-android-arm64.APK` updates the official v0.1.5 build in place. Back up documents before uninstalling a debug build.

## v0.1.5

### 中文

- 在「设置 → 常规 → 启动时」选择「恢复上次打开的标签页」，退出后可继续编辑最后一个窗口中的文档，包括未命名草稿。标签顺序、当前页、光标位置和缩放比例都会保留。默认仍显示起始页。
- 桌面端和移动端会定期将未保存的内容以明文备份到应用本地数据目录，异常退出后可恢复。若原文件无法访问或与草稿冲突，Plumora 会恢复为副本，请用另存为保留修改。
- 「自动保存已打开的文件」默认关闭。启用后，停止编辑约 2 秒会写回可写文件。检测到外部修改时暂停自动保存。
- 横向拖动标签时实时排序，所有平台均移除了重复的拖拽预览块。改进了 Linux 在 KDE Wayland 下的拆窗处理。新窗口位置由合成器决定，尚未在 KDE 实机验证。
- Android ARM64 正式签名包 `Plumora-v0.1.5-android-arm64.APK` 可覆盖安装 v0.1.4 正式版。调试版用户请先将文档备份到应用外，再卸载旧版并安装正式包。

### English

- Choose Restore previous tabs in Settings → General → On startup to reopen the last window, including untitled drafts, tab order, active tab, cursor positions and zoom. The start page remains the default.
- Desktop and mobile periodically back up unsaved edits in plain text in the app's local data directory for recovery after an unexpected exit. If a file is unavailable or conflicts with a draft, use Save As to keep the recovered copy.
- Auto-save open files is off by default. Turn it on to write to writable files after about two idle seconds. Auto-save pauses when it detects external changes.
- Tabs reorder as you drag. The duplicate drag preview is gone on all platforms. Linux includes a fallback for detaching tabs on KDE Wayland. The compositor controls window placement. This change has not yet been tested on a KDE desktop.
- The release-signed Android ARM64 package `Plumora-v0.1.5-android-arm64.APK` can update the official v0.1.4 build in place. If switching from a debug build, back up documents outside the app before uninstalling it.

## v0.1.4

### 中文

- 默认显示起始页，提供新建文档、打开文件和最近文件。设置中可切换为启动时新建空白文档。关闭最后一个标签页后回到起始页，丢弃未保存的更改仍需确认。
- 桌面端拖住标签即可实时拆窗和合并，按 Esc 还原。单标签可带动窗口移动。Windows 和 macOS 支持窗口跟随鼠标，GTK 的窗口定位由桌面环境管理。
- 设置中新增可自定义的快捷键、冲突检测、恢复默认、编辑器字体搜索和预览，以及关于页面。
- 桌面端现在可从标签页旁的整段空白处拖动窗口，仍支持拖入其他窗口的标签页。
- 图标按钮的悬停、按下和焦点反馈，以及标签页和拖拽预览均采用圆角。
- 桌面和移动端工具栏新增 Markdown 正文、H1–H6、加粗、斜体、删除线、列表及引用。直接编辑源文本，窄窗口下可从下拉菜单访问。
- Android ARM64 发布包改用固定的正式签名，文件名为 `Plumora-v0.1.4-android-arm64.APK`。日常 CI 仍提供调试签名的测试包。
- 从 v0.1.3 或更早的调试版迁移时，请先将文档备份到应用外，再卸载旧版并安装正式版。后续使用同一正式签名的更新可直接覆盖安装。

### English

- The new start page offers new, open and recent files. Settings can switch startup to a blank document. Closing the last tab returns to the start page and still prompts before discarding edits.
- Desktop tabs detach and merge during a drag. Press Esc to restore the original arrangement. Drag a single tab to move the window. Windows and macOS support pointer tracking. GTK leaves positioning to the compositor.
- Customize shortcuts with conflict detection and reset, search and preview editor fonts, and see the version, license and project link in About Plumora.
- Drag the window from the entire empty area beside the desktop tabs. It still accepts tabs from other windows.
- Icon buttons now have rounded hover, press and focus indicators. Tabs and their drag previews also have rounded corners.
- Desktop and mobile toolbars now edit Markdown source with Body, H1–H6, bold, italic, strikethrough, lists and quotes. Narrow windows group these actions in a dropdown.
- Android ARM64 releases now use a persistent release signing key. Download `Plumora-v0.1.4-android-arm64.APK` for installation. Regular CI builds retain debug signing.
- To switch from a debug build such as v0.1.3, back up documents outside the app and uninstall the old build first. Future releases signed with the same key support in-place updates.

## v0.1.3

### 中文

- 「查看」菜单为对勾保留固定位置，切换选项时文字和快捷键保持对齐。
- 桌面端可左右拖动标签排序。有多个标签时，向下拖入编辑区松开就能拆成新窗口。拖到另一窗口的标签栏可合并，移走最后一个标签时自动关闭空窗口。
- 移动标签时保留未保存的内容、文件关联、光标、选区、缩放和撤销重做记录。移动端长按标签后拖动排序。
- Windows x64 提供安装包及便携 ZIP，Linux x86-64 提供 tar.gz、DEB 和 RPM。Android ARM64 测试版使用调试签名，跨构建可能无法覆盖安装。卸载前请先备份文件。

### English

- The View menu reserves a checkmark column so labels and shortcuts stay aligned when options change.
- Drag desktop tabs horizontally to reorder. Drag one of several tabs down into the editor to open a new window. Drop it on another window’s tab strip to merge. Moving the last tab closes the empty window.
- Moving a tab preserves unsaved text, file access, caret, selection, zoom and undo/redo history. On mobile, press and hold a tab to reorder it.
- Windows x64 includes an installer and portable ZIP. Linux x86-64 includes tar.gz, DEB and RPM. Android ARM64 uses a debug signature that can change between builds. Back up files before uninstalling an earlier preview.

## v0.1.2

- 标题栏合并标签页，增加独立工具栏、浮动查找替换、最近文件、跳转行号、专注模式和 Android ARM64 测试包。
- Added title-bar tabs, a toolbar, floating find and replace, recent files, line navigation, focus mode and an Android ARM64 preview.

## v0.1.1

- 更名为 Plumora，增加 Windows 安装包、设置页面和多语言支持。
- Renamed the app to Plumora and added a Windows installer, settings and localization.

## v0.1.0

- Pluma 首次发布，提供 Windows 和 Linux 桌面包。
- First Pluma release for Windows and Linux.
