# Plumora · Microsoft Store

Windows x64 单独构建 MSIX。目标系统为 Windows 10 2004（19041）及以上。候选包未经签名，只用于核验和准备提交。普通版 Setup、便携版、更新源和 GitHub Release 保持独立。

## 构建与核验

在仓库根目录，用 Visual Studio x64、CMake 3.24+、PowerShell 和 Windows SDK（含 x64 MakeAppx 与 mt.exe）执行以下命令。

```powershell
cmake -S . -B build-store -A x64 -DPLUMORA_WINDOWS_STORE=ON -DBUILD_TESTING=ON
cmake --build build-store --config Release --target Plumora plumora_tests --parallel 3
ctest --test-dir build-store -C Release --no-tests=error --output-on-failure
cmake --build build-store --config Release --target PlumoraMSIX --parallel 3
```

[手动工作流](../../../.github/workflows/store.yml)执行相同检查，只上传未签名的 Actions 构建产物。构建时不要启用 `PLUMORA_WINDOWS_SETUP`。脚本在独立目录暂存组件，用 MakeAppx 打包并解包，执行[包内容测试](../../../tests/msix.ps1)，通过后输出 `build-store/Plumora-X.Y.Z-windows-x86_64.msix` 和 SHA-256。

[微软的版本规则](https://learn.microsoft.com/windows/apps/publish/publish-your-app/msix/app-package-requirements#package-version-numbering)要求首段非零并保留末段。应用、文件名及 EXE 继续使用 CMake 的 X.Y.Z。MSIX 固定使用 (X+1).Y.Z.0，例如 0.1.13 对应 1.1.13.0，未来 1.0.0 对应 2.0.0.0。同一架构再次提交更新时先递增项目版本。

## 提交前

1. 在 Partner Center 预留 **Plumora**，选择 MSIX。当前清单的 `farna.Plumora` 和发布者信息仅用于预演。按「产品标识」逐项核对下表，核对显示名称与预留名一致。可在运行打包目标前设置进程环境变量，或为手动工作流设置同名 Actions 变量，再重新构建并核对包内清单。

   | Partner Center | 环境变量 |
   | --- | --- |
   | Package/Identity/Name | `PLUMORA_STORE_NAME` |
   | Package/Identity/Publisher | `PLUMORA_STORE_PUBLISHER` |
   | Package/Properties/PublisherDisplayName | `PLUMORA_STORE_PUBLISHER_DISPLAY` |

2. 先部署 [Pages 隐私政策](../../../docs/src/pages/privacy.astro)，确认 [公开地址](https://farnaherry.github.io/Plumora/privacy/) 可访问。准备[中英文商品介绍和审核说明](listing.md)、真机截图及支持链接。按[微软检查清单](https://learn.microsoft.com/windows/apps/publish/store-readiness-checklist)填写年龄分级、市场、定价和隐私问卷。
3. 只在隔离的 Windows 测试环境中使用与 Publisher 匹配的测试证书签署副本，保留原始未签名包。验证安装、升级、卸载及 Windows App Certification Kit (WACK)，记录包哈希与报告。商店分发由 Microsoft 签名。
4. 从开始菜单启动，用「打开方式」打开含空格及中文路径的 Markdown 和纯文本文件，验证多次启动、拖放、保存、撤销及草稿恢复。与普通版并存时检查设置、最近文件和未保存内容互不覆盖。切换中英文、浅色和深色，在最小窗口及不同缩放比例下用键盘打开设置，确认更新按钮跳转至商店，未启动 Setup。
5. 升级后确认设置、草稿和关联正常。卸载前将草稿另存到包外，卸载后确认已保存的文档、普通版和用户默认应用不受影响。确认产品标识及审核资料后再单独提交。
