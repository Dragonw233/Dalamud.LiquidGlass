# Dalamud.LiquidGlass

> 面向最终幻想 XIV 国服卫月（Dalamud）的声明式 DirectX 11 液态玻璃 UI 引擎。  
> **C++20 原生渲染内核 + C# 声明式组件层 + JSON 主题热重载**，示例插件作者：**岚玉棠**。

[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)
[![.NET 10](https://img.shields.io/badge/.NET-10.0-purple.svg)](https://dotnet.microsoft.com/)
[![Dalamud API 15](https://img.shields.io/badge/Dalamud-API%2015-blueviolet.svg)](https://github.com/ottercorp/Dalamud)
[![Platform x64](https://img.shields.io/badge/platform-x64-lightgrey.svg)](#环境要求)

![LiquidGlass 工作台实机截图：液态玻璃面板、水滴透镜与实时背景模糊](docs/images/hero.jpg)

---

## 界面预览

> 以下截图与动图均截取自本仓库示例插件在 FFXIV 中的实机运行画面（2560×1440 全屏，`/lg` 工作台）。

### 演示动图

![工作台演示：悬停弹簧按钮、拖动窗口宽度滑块、组件交互、事件冒泡、四套主题切换与遥测页](docs/images/demo.gif)

演示流程：Flexbox 页悬停弹簧与拖动窗口宽度滑块 → FFXIV 组件页点击护盾按钮并切换开关 → 事件冒泡链点击「允许冒泡 / StopPropagation」→ 四套 JSON 主题依次切换 → 全链路遥测页 → 回到 Flexbox 页。

### 页面截图

| | |
| --- | --- |
| **Flexbox 弹簧排版**<br>![Flexbox 实验室实机截图](docs/images/showcase-flexbox.png) | **FFXIV 声明式组件库**<br>![组件库实机截图](docs/images/showcase-components.png) |
| **事件冒泡链**<br>![事件冒泡实机截图](docs/images/showcase-events.png) | **全链路遥测**<br>![遥测页实机截图](docs/images/showcase-telemetry.png) |

### 四套内置主题

![四套内置 JSON 主题实机对比：冰川星晶、卫月绯琉、拂晓流金、翡翠幻晶](docs/images/showcase-themes.png)

---

## 这是什么

`Dalamud.LiquidGlass` 是一套独立于 ImGui 绘制流程的 UI 引擎：你在 C# 里用接近 SwiftUI / React 的声明式代码描述界面，引擎每帧收集一棵 Flexbox 树，随后在**一次 P/Invoke** 内完成布局、命中测试、事件冒泡、背景模糊、液态玻璃折射与 DirectWrite 中文文字渲染。

仓库内置了一个功能完整的示例插件（`Dalamud.LiquidGlass`），安装后输入 `/lg` 即可打开“液态玻璃工作台”，直接体验所有能力。

### 核心特性

| 能力 | 说明 |
| --- | --- |
| 液态玻璃材质 | HLSL SDF 圆角矩形、边缘折射、棱镜色散、高光、噪点与渐变着色，背景由 Dual Kawase 模糊驱动 |
| Flexbox 布局 | 内嵌 Meta Yoga，支持 `Row` / `Column`、Gap、Padding、Margin、百分比尺寸、`FlexGrow` / `FlexShrink`、绝对定位、最小/最大宽高 |
| 中文排版 | C++ 侧 DirectWrite 动态字形光栅化，2048×2048 图集 + 单批次实例化文字渲染；自动解析微软雅黑、等线、黑体等本地系统字体 |
| 胡克弹簧动画 | 根窗口拖拽的欠阻尼弹性跟随、按钮悬停缩放与按下回缩、布局重排平滑过渡、首次挂载渐显 |
| 声明式组件库 | `GlassCard`、`SpringButton`、`IconButton`、`ToggleSwitch`、`Slider`、`ProgressBar`、`SegmentedTabs`、`Badge`、`Divider`、文本组件 |
| 事件系统 | SDF 精确命中、最近可交互节点捕获、`Click` / `Drag` / `Hover` / `Wheel` 沿父链冒泡、`StopPropagation`、`BlockMouse` 输入防穿透 |
| 主题热重载 | 监听磁盘 `themes/*.json`，保存即切换配色、光学、字体族与弹簧参数；内置四套主题 |
| 与现有插件共存 | 引擎在 `UiBuilder.Draw` 中直接向游戏后缓冲绘制，并可把鼠标/键盘捕获状态回写给 ImGui |
| 零 ImGui 绘制依赖 | 示例插件的全部界面均由 `UIContext` 声明生成，ImGui 仅用于取得输入状态与渲染时机 |

### 已知边界（先看这里）

- **仅支持 64 位 Windows + DirectX 11**（`ffxiv_dx11.exe` / Dalamud x64），强制 `x64`。
- 一个进程内只能有一个引擎实例（原生侧为全局单例），多个插件同时打包/加载本引擎会冲突，详见[二次开发注意事项](docs/二次开发注意事项.md)。
- 当前输入仅覆盖鼠标左键的点击、拖拽、悬停与滚轮事件；**没有文本输入框、IME、键盘焦点或无障碍支持**，需要输入文字时请与 ImGui 控件混用。
- 没有滚动容器与富文本；`ClipChildren` 只做矩形裁剪。
- 支持的字体、性能与图元上限见[二次开发注意事项](docs/二次开发注意事项.md#资源上限与性能)。

---

## 仓库结构

```text
.
├─ native/
│  └─ LiquidGlassEngine/                  C++20 原生引擎（输出 LiquidGlassEngine.dll）
│     ├─ include/LiquidGlassAPI.h         C ABI 与协议结构体（唯一跨语言契约）
│     ├─ src/API/                         C ABI 导出与异常兜底
│     ├─ src/Core/                        EngineContext（生命周期、渲染、后缓冲捕获）
│     ├─ src/Graphics/                    SDF/玻璃/模糊/字体图集/着色器编译
│     ├─ src/Layout/                      指令流解析、Yoga 布局树、命中测试与事件路由
│     ├─ src/Animation/                   SpringSystem 胡克弹簧
│     ├─ shaders/                         内嵌 HLSL：LiquidGlass / KawaseBlur / SdfRect / TextAtlas
│     └─ third_party/yoga/                Meta Yoga 3.2.1（MIT）
├─ managed/
│  └─ Dalamud.LiquidGlass/                C# 声明式 SDK + 示例插件
│     ├─ Plugin.cs                        示例插件入口（/lg 命令）
│     ├─ Showcase/                        五页工作台演示
│     ├─ Declarative/                     Flex / Visual / UiTree / UIContext
│     ├─ Protocol/                        CommandWriter 扁平字节流
│     ├─ Interop/                         P/Invoke、C# 结构体映射、ABI 校验、LiquidGlassHost
│     └─ Theming/                         ThemeConfig / ThemeManager / JSON 主题
├─ docs/
│  ├─ 接入指南.md                         在自有插件中接入引擎
│  ├─ 二次开发注意事项.md                  架构约束、坑位与发布检查
│  ├─ 主题与组件参考.md                    主题 JSON 与组件 API 速查
│  ├─ examples/BasicPanel.cs              最小可运行接入示例
│  └─ images/                             实机截图、主题拼图与演示动图
├─ build.ps1                              一键混合构建（原生 + C#）
├─ CMakeLists.txt                         顶层 CMake
├─ Directory.Build.props                  公共 MSBuild 属性（x64、Nullable、unsafe）
├─ LICENSE                                MIT
├─ THIRD-PARTY-NOTICES.md                 第三方许可
└─ CHANGELOG.md
```

---

## 环境要求

| 依赖 | 要求 |
| --- | --- |
| 操作系统 | Windows 10 / 11 x64 |
| 游戏 | Final Fantasy XIV（DirectX 11 模式） |
| 插件框架 | 卫月 Dalamud **API Level 15**（国服 `XIVLauncherCN` 默认；国际服可用 `-UseGlobalDalamud` 构建） |
| .NET SDK | **.NET 10 SDK**（用于 `Dalamud.CN.NET.Sdk/15.0.0`） |
| C++ 工具链 | Visual Studio 2022 C++ 桌面工作负载 + CMake ≥ 3.22，或仓库内置的便携工具链目录 `.toolchain/`（不参与提交） |
| 运行时 | 系统自带 `d3d11.dll`、`dxgi.dll`、`d3dcompiler_47.dll`、`dwrite.dll`（无需额外安装） |

> 本项目**不内嵌游戏 / Dalamud / .NET 运行时**，这些依赖由玩家本机环境提供。

---

## 快速开始

### 1. 从 Releases 安装（推荐给使用者）

1. 打开 [Releases](https://github.com/Dragonw233/Dalamud.LiquidGlass/releases) 下载最新的 `Dalamud.LiquidGlass-v0.1.0.zip`。
2. 将压缩包解压到 Dalamud 的开发者插件目录（可在游戏内 `/xlsettings` 的开发者/Debug 区域确认路径，国服常见位置为 `%APPDATA%\XIVLauncherCN\pluginConfigs\DevPlugins\Dalamud.LiquidGlass\`）。
3. 重启游戏或在卫月插件列表中启用 **Dalamud.LiquidGlass**。
4. 进入游戏后输入 `/lg` 打开工作台。

### 2. 从源码构建

```powershell
# 仓库根目录执行（PowerShell）
.\build.ps1 -Configuration Release
```

脚本会依次完成：

1. 优先使用 `.toolchain/` 中的便携 MSVC + Ninja + CMake，否则回退系统 VS2022 + CMake，构建 `build/bin/<Configuration>/LiquidGlassEngine.dll`。
2. 将新编译的 `LiquidGlassEngine.dll` 复制到 `managed/Dalamud.LiquidGlass/bin/x64/<Configuration>/`。
3. 寻找 .NET 10 SDK（`%USERPROFILE%\.dotnet\dotnet.exe` 或 PATH），构建 C# 插件，Release 模式下由 DalamudPackager 生成 `latest.zip`。

国际服开发库构建：

```powershell
.\build.ps1 -Configuration Release -UseGlobalDalamud   # 内部传 Use_Dalamud_CN=false
```

产物位于：

```text
managed/Dalamud.LiquidGlass/bin/x64/Release/
├─ Dalamud.LiquidGlass.dll
├─ LiquidGlassEngine.dll
├─ Dalamud.LiquidGlass.json
├─ Dalamud.LiquidGlass.deps.json
└─ Dalamud.LiquidGlass/latest.zip   （Release 打包输出）
```

> 构建脚本会在最后按白名单重建 `latest.zip`，确保运行期产生的 `.native_shadow/` 不会混入发行包；建议发布前仍关闭游戏并清理 `bin/`、`obj/` 做一次全新构建。详见[发布检查清单](docs/二次开发注意事项.md#发布检查清单)。

### 3. 示例插件命令

| 命令 | 作用 |
| --- | --- |
| `/lg` | 显示 / 隐藏液态玻璃工作台（也可在卫月插件列表中点击配置按钮） |
| `/lg reset` | 重置窗口位置、弹簧阻尼与光学参数到默认值 |
| `/lg theme` | 在资源管理器中定位当前激活的 JSON 主题文件 |

示例工作台包含五个页面：**Flexbox 弹簧排版**、**FFXIV 组件库**、**事件冒泡链**、**光学与 JSON 主题**、**全链路遥测**。

主题 JSON 目录（`/lg theme` 可直接定位）：

```text
%APPDATA%\XIVLauncherCN\pluginConfigs\Dalamud.LiquidGlass\themes\
```

国际服对应 `XIVLauncher`。首次加载时会在该目录写入四套内置主题（`glacier-aether.json`、`dalamud-crimson.json`、`dawnbreak-gold.json`、`emerald-sylvan.json`），之后不再覆盖你的修改。

---

## 最小接入预览

把引擎接入自己的插件只需要一个宿主对象、一个主题管理器和每帧一次 `UIContext.Render`：

```csharp
// Plugin 构造函数中（渲染线程之外只创建对象，不初始化 DX11）
_host = new LiquidGlassHost(pluginInterface, log);
Directory.CreateDirectory(pluginInterface.GetPluginConfigDirectory());
_themes = new ThemeManager(pluginInterface.GetPluginConfigDirectory(), log);
_ui = new UIContext(_host, _themes);
pluginInterface.UiBuilder.Draw += OnDraw;

// 每帧
private void OnDraw()
{
    if (!_visible) return;
    _ui.Render(ui =>
    {
        using (ui.RootWindow(1u, _x, _y))
        using (ui.GlassCard(10u, Flex.Column().Width(360f).Padding(16f).Gap(10f)))
        {
            ui.Heading("Hello, LiquidGlass");
            if (ui.SpringButton(11u, "点我", GlassButtonVariant.Primary))
                ChatGui.Print("clicked");
            ui.ToggleSwitch(12u, ref _enabled);
        }
    });
}
```

完整的可运行文件、csproj 配置与逐行说明见 **[docs/接入指南.md](docs/接入指南.md)**，最小示例源码见 [docs/examples/BasicPanel.cs](docs/examples/BasicPanel.cs)。

---

## 文档导航

- **[接入指南](docs/接入指南.md)**：构建原生引擎 → 配置 C# 工程 → 初始化与生命周期 → 编写声明式 UI → 事件与拖拽 → 主题与字体 → 发布验证 → 排错表。
- **[二次开发注意事项](docs/二次开发注意事项.md)**：架构与渲染时序、线程模型、ABI 契约、节点/输入/图元/字体的硬限制、弹簧状态、主题系统的隐藏行为、与 ImGui/其他插件共存、性能建议、发布检查清单。
- **[主题与组件参考](docs/主题与组件参考.md)**：主题 JSON 全字段表、颜色格式、内置主题、组件方法签名与 ID 约定、枚举速查。
- **[更新日志](CHANGELOG.md)** 与 **[第三方许可声明](THIRD-PARTY-NOTICES.md)**。

---

## 二次开发入口

| 我想…… | 看这里 |
| --- | --- |
| 弄清一帧数据如何从 C# 走到 GPU | [二次开发注意事项 · 架构与渲染时序](docs/二次开发注意事项.md#架构与渲染时序) |
| 新增一个组件 | [二次开发注意事项 · 扩展组件](docs/二次开发注意事项.md#扩展组件) |
| 添加一个原生指令或修改 ABI | [二次开发注意事项 · ABI-契约](docs/二次开发注意事项.md#abi-契约) |
| 增加新主题 / 修改默认主题 | [二次开发注意事项 · 主题系统](docs/二次开发注意事项.md#主题系统的隐藏行为) |
| 排查黑屏、点击穿透、模糊失效、字体错乱 | [接入指南 · 排错表](docs/接入指南.md#11-排错表) |
| 发布自己的插件包 | [二次开发注意事项 · 发布检查清单](docs/二次开发注意事项.md#发布检查清单) |

---

## 作者与许可

- **示例插件作者 / 维护者：岚玉棠**（GitHub: [@Dragonw233](https://github.com/Dragonw233)）
- 本项目采用 **MIT License**，详见 [LICENSE](LICENSE)。
- 内嵌的 Meta Yoga 使用 MIT License，详见 [THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md)。
- 欢迎提交 Issue 与 Pull Request；二次分发请保留 `LICENSE` 与第三方许可声明。

> 本项目为社区开源 UI 引擎，与 Square Enix、盛趣游戏及 Dalamud 官方无隶属关系。Final Fantasy XIV 及相关商标归其各自权利人所有。
