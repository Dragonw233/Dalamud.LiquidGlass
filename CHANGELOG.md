# 更新日志

本项目采用 [语义化版本](https://semver.org/lang/zh-CN/)。

## [0.1.0] - 2026-12-16

首个公开版本。

### 新增

- 原生 C++20 DirectX 11 引擎 `LiquidGlassEngine.dll`：
  - HLSL SDF 圆角矩形 / 液态玻璃折射着色器；
  - Dual Kawase 背景模糊；
  - DirectWrite 动态字形图集（UTF-8 → 2048×2048 单通道图集，单批次实例化文字渲染）；
  - 基于 Meta Yoga 的 Flexbox 布局；
  - 胡克弹簧动画系统（根窗口拖拽、悬停缩放、布局重排、渐显）；
  - D3D11 状态守护，与宿主渲染管线共存。
- C# 声明式 SDK：
  - `Flex` / `Visual` 样式工厂、`UiTree` 作用域 API、`CommandWriter` 扁平指令流；
  - `UIContext` 内置组件：`GlassCard`、`SpringButton`、`IconButton`、`ToggleSwitch`、`Slider`、`ProgressBar`、`SegmentedTabs`、`Badge`、`Divider`、`Text` / `Heading` / `MutedText`；
  - `LiquidGlassHost` 生命周期与单次 P/Invoke 帧提交；
  - `ThemeManager` 与 `ThemeConfig`：四套内置主题、JSON 主题目录监听与热重载。
- 示例插件：
  - 作者：岚玉棠；斜杠命令 `/lg`、`/lg reset`、`/lg theme`；
  - 自带五页工作台（Flexbox 实验室、组件展台、事件冒泡监视器、光学与主题、遥测面板）。

### 文档

- `README.md`：项目简介、界面预览与快速开始。
- `docs/images/`：示例插件实机截图（Flexbox、组件、事件冒泡、遥测、四套主题对比）与演示动图 `demo.gif`。
- `docs/接入指南.md`：在自有卫月插件中接入本引擎的分步教程。
- `docs/二次开发注意事项.md`：线程模型、ABI、节点约束、渲染管线与发布注意事项。
- `docs/主题与组件参考.md`：主题 JSON 字段与组件 API 参考。
