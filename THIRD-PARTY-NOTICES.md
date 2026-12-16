# 第三方组件与许可声明

本项目以 MIT License 开源（见 [LICENSE](LICENSE)）。以下为仓库内直接包含的第三方组件及运行环境依赖说明。

## 1. Meta Yoga（内嵌源码）

- 位置：`native/LiquidGlassEngine/third_party/yoga/`
- 用途：Flexbox 布局计算（Yoga 3.2.1）
- 许可：MIT License，版权归 Facebook, Inc. and its affiliates
- 许可全文：`native/LiquidGlassEngine/third_party/yoga/LICENSE`

原文：

```text
MIT License

Copyright (c) Facebook, Inc. and its affiliates.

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
```

## 2. 运行环境依赖（未内嵌）

以下组件由运行环境或构建时包管理器提供，遵循各自许可：

| 组件 | 说明 |
| --- | --- |
| Final Fantasy XIV / Dalamud（卫月） | 游戏客户端与插件框架，本项目仅与其 API 15 交互 |
| .NET 10 | C# 运行时与构建 SDK |
| `Dalamud.CN.NET.Sdk` / `DalamudPackager` | NuGet 构建 SDK 与打包工具（由项目文件中声明版本） |
| Direct3D 11 / DXGI / D3DCompiler / DirectWrite | Windows SDK / 系统组件，用于渲染与字体光栅化 |

## 3. 着色器与算法说明

- `shaders/KawaseBlur.hlsl` 实现 Dual Kawase 模糊；该算法由 Marius Bjørge 公开发表，本项目为独立 HLSL 实现。
- `shaders/LiquidGlass.hlsl`、`SdfRect.hlsl`、`TextAtlas.hlsl` 及所有 C++/C# 源码（除上述 Yoga 外）均为本项目原创实现。

如在二次分发时修改了第三方组件，请按对应许可更新本节与对应 LICENSE 文件。
