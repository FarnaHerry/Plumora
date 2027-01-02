# Plumora 仓库约定

## 开发

- 使用 C++20、CMake 3.24+ 和仓库锁定的 HuxerUI、Ink、Lib-CodeEditor、MD4C。依赖版本、哈希和补丁由根目录 CMake 管理。不要提交 build 目录和手工修改的依赖副本。
- 所有文档默认开启 Markdown 所见即所得。排版只影响显示，切换源码须保留原文、选区、撤销历史和保存状态。解析器使用 UTF-8 字节位置，编辑器使用 UTF-16 列。
- `src/app.cpp` 负责窗口组合与生命周期，文档和会话状态在 `src/session.*`，命令与文件操作在 `src/workspace.*`。各视图按职责放在 `src/ui/`，布局断点和配色分别由 `layout.h` 和 `theme.h` 管理。系统接口放在平台边界，移动端保留触摸滚动和单窗口回退。
- 桌面 Debug 在 600 逻辑单位以下预览手机布局，缩放窗口不得改变文档数量、授权、自动保存或撤销历史。桌面 Release 保持 600 × 360 下限。仅移动平台和显式开启 `PLUMORA_SIMULATE_MOBILE` 的桌面 Debug 走单文档逻辑。
- 桌面端文档和编辑历史随标签移动，控制器和焦点句柄属于当前视图。移动标签不得触发丢弃确认。关闭最后一页回到起始页，丢弃未保存的修改须确认。无标签时不得访问空的编辑器。
- Android 和 iOS 一次只打开一份文档，文件名与工具共用一行。替换或关闭前处理未保存修改，取消选取或读写失败时保留原稿。旧会话的其他未保存草稿在起始页按副本恢复。
- 默认启动进入起始页。设置可切换为空白文档或恢复上次标签页，文件激活优先于启动偏好。起始页与文件菜单共用最近文件列表和授权。
- 会话恢复保留未命名草稿，显式关闭的标签不再恢复。自动保存在 Android 和 iOS 默认开启，桌面端默认关闭，已保存的开关优先。只写回可写且原内容未改变的文件。移动端进入后台时先备份草稿，再尝试自动保存。移动端和 Apple 平台用授权恢复，授权无效时保留副本并要求另存为。
- 新文案同时维护 `resources/strings/` 和 `resources/strings-zh/`，键与占位符保持一致。检查深色、浅色、窄窗口和键盘操作。行为变更同步更新中英文 README。
- 同级菜单中只要有可勾选项，所有命令行都用 `CheckColumnItem` 预留对勾列，跨分组对齐。普通命令不传勾选状态，纯命令菜单保持原间距。
- 修改前查看 `git status` 与相关差异。按主题提交，提交前执行 `git diff --check` 和相关测试。保留用户已有改动，密钥、签名凭据和构建产物不进 Git。

## 验证

```sh
cmake -S . -B build -DBUILD_TESTING=ON
cmake --build build --config Release --target Plumora plumora_tests --parallel 3
ctest --test-dir build -C Release --output-on-failure --no-tests=error
python .github/scripts/release.py check
```

- Windows 使用 MSVC 和 UTF-8 源码。安装、修复和卸载测试只在隔离环境运行。修改标签时覆盖排序、拆分、合并、取消、最后一页及未保存内容的撤销重做。
- Windows x64、Linux x64 和 Android ARM64 是必过项。macOS 与 iOS 使用独立的可选工作流，排队或失败不阻塞发布。

## 版本与发布

- 使用语义化版本 `X.Y.Z`，根 CMake 项目版本为准。每版同步 Android versionName、iOS CFBundleShortVersionString，并递增 versionCode 与 CFBundleVersion。Windows 程序、安装器和 macOS 包使用项目版本。
- 在 `CHANGELOG.md` 用 `## vX.Y.Z` 分节，逐版写明中英文变化、适用平台及已知限制。Git 标签固定为 `vX.Y.Z`，Release 标题固定为 `Plumora vX.Y.Z`，正文带版本。已发布的标签、文件和签名保持不变。
- 发布附件使用 `Plumora-X.Y.Z-系统-架构.扩展名`，版本号不带 `v`，系统和扩展名用小写，架构用 `x86_64` 或 `arm64`。Windows 安装版和便携版分别使用 `.exe` 和 `.zip`，不加 Setup 后缀。Android 正式包使用 `Plumora-X.Y.Z-android-arm64.apk`。校验清单固定为 `SHA256SUMS`，OpenPGP 分离签名为 `SHA256SUMS.asc`。
- DEB 和 RPM 附件也使用上述规则。Pages 校验后，按发行版规范将相同内容放入软件源，命名为 `plumora_X.Y.Z-1_amd64.deb` 和 `plumora-X.Y.Z-1.x86_64.rpm`。保留已发布版本的原始文件名和签名。
- 获得该版本发布授权并确认目标提交 CI 通过后，再推送标签。Release 工作流重新构建、检查版本、打包签名并创建草稿。核对附件、SHA-256、OpenPGP 签名和 APK 签名后再发布。
- 正式发布触发 Pages 重建软件源。验证线上 APT InRelease、DNF repomd.xml 签名、软件包版本以及 DEB/RPM 与 Release 的校验值。维护对旧版签名清单的兼容。

## Windows 更新

- Windows x64 使用仓库锁定的 Lib-DesktopUpdater，仅接受官方稳定版 `Plumora-X.Y.Z-windows-x86_64.exe`，更新协议仍使用 `x64`。保留安装器升级 GUID，只在首次安装时选择路径。
- Pages 先校验 OpenPGP 签名清单和安装包哈希，再在独立步骤使用 Secret `DESKTOP_UPDATE_SIGNING_KEY` 签署 `windows-x64.json`。私钥为 Base64 编码的 PKCS#8 DER，仅在签名步骤使用。客户端固定 `platform/windows/update-key.txt` 中的 Ed25519 公钥。不得跳过验签或为通过测试直接替换公钥。
- Windows x64 默认启动时后台检查一次更新，可在设置中关闭。拆窗不重复检查，离线或无新版时静默，手动检查始终可用。仅在用户选择「下载并安装」后下载，启动安装器前重新检查未保存内容、多窗口和会话备份，保留正常关闭流程。

## Android 签名

- 日常 CI（推送、PR 和手动运行 CI）执行 `assembleDebug`，只上传 `Plumora-X.Y.Z-android-arm64-debug.apk`。构建任务不接收正式密钥。
- 从 v0.1.4 开始，Release 用 `assembleRelease` 生成未签名 APK。独立的 `sign_android` 任务通过 [签名脚本](.github/scripts/sign-android.sh) 校验包名、版本、架构、调试标记和对齐，再用 `apksigner` 正式签名并验证证书。仅标签构建上传签名包供 Release 打包，禁止回退到 Debug 或未签名包。
- 只在签名步骤注入仓库 Secrets `ANDROID_KEYSTORE_BASE64`、`ANDROID_STORE_PASSWORD`、`ANDROID_KEY_ALIAS`、`ANDROID_KEY_PASSWORD`。JKS 仅在运行器临时目录解码并在退出时清理。禁止打印密钥、密码和 Base64，禁止将它们写入缓存、构建产物或 Git。
- 正式证书 SHA-256 为 `5cb47b9082fae1b43fc811223f10f371ca559a8aa4076358bec710d4e3afb82a`。更换凭据后在 `main` 手动运行 Release，两个输入都留空即可验证签名。此模式不上传签名包、不创建草稿。证书不匹配时先核对密钥，禁止为通过检查直接替换指纹。仅恢复已有标签的打包时同时填写 `tag` 和原 Release 的 `run`。
