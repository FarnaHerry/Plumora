# Third-party components

Plumora's MIT license covers original contributions to this repository. The following dependencies are fetched from their own repositories during configuration.

| Component | Pinned revision | Upstream terms |
| --- | --- | --- |
| [HuxerUI](https://github.com/HuxerUI/HuxerUI) | v0.10.0 | [MIT](https://github.com/HuxerUI/HuxerUI/blob/v0.10.0/LICENSE) |
| [HuxerUI Windows installer](https://github.com/HuxerUI/HuxerUI/pull/259) | v0.10.0 | [MIT](https://github.com/HuxerUI/HuxerUI/blob/v0.10.0/LICENSE) |
| [WiX Toolset, Burn, BootstrapperApplicationApi and DUtil](https://github.com/wixtoolset/wix/tree/aa65968c419420d32e3e1b647aea0082f5ca5b78) | 5.0.2 | [MS-RL](https://licenses.nuget.org/MS-RL) · Copyright © .NET Foundation and contributors |
| [HuxerUI-Ink](https://github.com/FarnaHerry/HuxerUI-Ink) | v0.1.1 | [MIT](https://github.com/FarnaHerry/HuxerUI-Ink/blob/be495ad435e2278a257c6c93f529d2ad6755610b/LICENSE) |
| [Lib-DesktopUpdater](https://github.com/HuxerUI/Lib-DesktopUpdater) | b2429cf | [MIT](https://github.com/HuxerUI/Lib-DesktopUpdater/blob/b2429cfa764e884f73271238ded863a60320bb0e/LICENSE) |
| [Lib-CodeEditor](https://github.com/HuxerUI/Lib-CodeEditor) | c387116 | [MIT](https://github.com/HuxerUI/Lib-CodeEditor/blob/50f8c3037689f286ffdbab2878331422dbbdf2de/LICENSE) · Copyright © 2026 HuxerUI |
| [MD4C](https://github.com/mity/md4c) | v0.6.0 | [MIT](https://github.com/mity/md4c/blob/v0.6.0/LICENSE.md) · Copyright © 2016–2026 Martin Mitáš |

The [MD4C patch](cmake/md4c-offsets.patch) reports the source ranges of parsed Markdown delimiters. The [editor patch](cmake/editor-markdown.patch) keeps glyph measurement and painting in sync when displaying Markdown.

The [line ending patch](cmake/editor-line-endings.patch) lets Plumora normalize incoming line breaks and convert existing ones in one undoable edit while retaining the selection.

The desktop drag patches in `cmake/drag-*.patch` apply to build-local copies of HuxerUI’s native adapters. They set move feedback for internal drags and allow a moving window to expose the tab strip underneath on Windows and macOS.

The [Windows first-frame patch](cmake/first-frame-windows.patch) adapts [Rivulo’s MIT-licensed workaround](https://github.com/FarnaHerry/rivulo/commit/fa7b2d24893d1d60dcaa73023b66effd169eb36f) for [HuxerUI issue 268](https://github.com/HuxerUI/HuxerUI/issues/268). It asks DWM to hide the window until the first successful presentation, with a two-second fallback timer.

The focus patch adds an optional focus handle to Lib-CodeEditor. Upstream [added its MIT license](https://github.com/HuxerUI/Lib-CodeEditor/compare/c387116929b67cdef6a0b8ceecbbc006ff6169de...50f8c3037689f286ffdbab2878331422dbbdf2de) after the pinned revision without changing the C++ sources built by Plumora.

## Lib-CodeEditor and Windows installer interface

The following license covers Lib-CodeEditor and the [HuxerUI Windows installer template](https://github.com/HuxerUI/HuxerUI/blob/v0.10.0/tools/huxerui_cli/templates/platform/windows/app/package/src/app.cpp) adapted by [Plumora’s installer](platform/windows/setup/app.cpp).

MIT License

Copyright (c) 2026 HuxerUI

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
