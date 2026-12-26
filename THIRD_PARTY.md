# Third-party components

Plumora's MIT license covers original contributions to this repository. The following dependencies are fetched from their own repositories during configuration.

| Component | Pinned revision | Upstream terms |
| --- | --- | --- |
| [HuxerUI](https://github.com/HuxerUI/HuxerUI) | v0.9.5 | [MIT](https://github.com/HuxerUI/HuxerUI/blob/v0.9.5/LICENSE) |
| [HuxerUI Windows installer](https://github.com/HuxerUI/HuxerUI/pull/259) | 39ae74e | [MIT](https://github.com/HuxerUI/HuxerUI/blob/39ae74ed442b5d3c028bef4e77e5ca01f702528f/LICENSE) |
| [WiX Toolset, Burn, BootstrapperApplicationApi and DUtil](https://github.com/wixtoolset/wix/tree/aa65968c419420d32e3e1b647aea0082f5ca5b78) | 5.0.2 | [MS-RL](https://licenses.nuget.org/MS-RL) · Copyright © .NET Foundation and contributors |
| [HuxerUI-Ink](https://github.com/FarnaHerry/HuxerUI-Ink) | 348e163 | [MIT](https://github.com/FarnaHerry/HuxerUI-Ink/blob/348e16300b4cdab8e2b59b4a4cd162ff6524f5af/LICENSE) |
| [Lib-CodeEditor](https://github.com/HuxerUI/Lib-CodeEditor) | c387116 | [Component license pending](https://github.com/HuxerUI/Lib-CodeEditor/blob/c387116929b67cdef6a0b8ceecbbc006ff6169de/README.md#license) |

The focus patch adds an optional focus handle to Lib-CodeEditor. Its surrounding context comes from the pinned upstream revision. Check upstream permission before distributing compiled packages. The Release workflow prepares a draft for review.
