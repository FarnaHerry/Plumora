# Third-party components

Plumora's MIT license covers original contributions to this repository. The following dependencies are fetched from their own repositories during configuration.

| Component | Pinned revision | Upstream terms |
| --- | --- | --- |
| [HuxerUI](https://github.com/HuxerUI/HuxerUI) | v0.9.5 | [MIT](https://github.com/HuxerUI/HuxerUI/blob/v0.9.5/LICENSE) |
| [HuxerUI Windows installer](https://github.com/HuxerUI/HuxerUI/pull/259) | 39ae74e | [MIT](https://github.com/HuxerUI/HuxerUI/blob/39ae74ed442b5d3c028bef4e77e5ca01f702528f/LICENSE) |
| [WiX Toolset, Burn, BootstrapperApplicationApi and DUtil](https://github.com/wixtoolset/wix/tree/aa65968c419420d32e3e1b647aea0082f5ca5b78) | 5.0.2 | [MS-RL](https://licenses.nuget.org/MS-RL) · Copyright © .NET Foundation and contributors |
| [HuxerUI-Ink](https://github.com/FarnaHerry/HuxerUI-Ink) | b7b59c5 | [MIT](https://github.com/FarnaHerry/HuxerUI-Ink/blob/b7b59c5ee1c9ee07bbdd16fa32b1b67242c39048/LICENSE) |
| [Lib-CodeEditor](https://github.com/HuxerUI/Lib-CodeEditor) | c387116 | [Component license pending](https://github.com/HuxerUI/Lib-CodeEditor/blob/c387116929b67cdef6a0b8ceecbbc006ff6169de/README.md#license) |

The desktop drag patches in `cmake/drag-*.patch` apply to build-local copies of HuxerUI’s native adapters. They set move feedback for internal drags and allow a moving window to expose the tab strip underneath on Windows and macOS.

The focus patch adds an optional focus handle to Lib-CodeEditor. Its surrounding context comes from the pinned upstream revision. Check upstream permission before distributing compiled packages. The Release workflow prepares a draft for review.

## Windows installer interface

[Plumora’s installer](platform/windows/setup/app.cpp) adapts the [HuxerUI Windows installer template](https://github.com/HuxerUI/HuxerUI/blob/39ae74ed442b5d3c028bef4e77e5ca01f702528f/tools/huxerui_cli/templates/platform/windows/app/package/src/app.cpp) under the following license.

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
