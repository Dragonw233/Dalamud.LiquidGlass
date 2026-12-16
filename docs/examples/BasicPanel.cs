using System;
using System.IO;
using Dalamud.Bindings.ImGui;
using Dalamud.LiquidGlass.Declarative;
using Dalamud.LiquidGlass.Declarative.Components;
using Dalamud.LiquidGlass.Interop;
using Dalamud.LiquidGlass.Theming;
using Dalamud.Plugin;
using Dalamud.Plugin.Services;

namespace LiquidGlassExample;

/// <summary>
/// 最小可运行接入示例：一个可拖动、可关闭的液态玻璃面板。
/// 把它复制到你的插件工程中，在 Plugin 构造函数里 new BasicPanel(PluginInterface, Log)，
/// 并在 Dispose 中调用 panel.Dispose() 即可。
/// 更完整的教程见 docs/接入指南.md。
/// </summary>
public sealed class BasicPanel : IDisposable
{
    private const uint RootId     = 1u;
    private const uint IdShell    = 100u;
    private const uint IdHeader   = 101u;
    private const uint IdClose    = 102u;
    private const uint IdSlider   = 103u;
    private const uint IdToggle   = 104u;
    private const uint IdProgress = 105u;
    private const uint IdButton   = 106u;

    private readonly IDalamudPluginInterface _pluginInterface;
    private readonly LiquidGlassHost _host;
    private readonly ThemeManager _themes;
    private readonly UIContext _ui;

    private bool _visible = true;
    private float _x = 160f;
    private float _y = 140f;
    private float _opacity = 0.6f;
    private bool _enabled = true;
    private int _clickCount;

    public bool Visible
    {
        get => _visible;
        set => _visible = value;
    }

    public BasicPanel(IDalamudPluginInterface pluginInterface, IPluginLog log)
    {
        _pluginInterface = pluginInterface;

        // 构造阶段只创建托管对象；DX11 初始化会延迟到 UiBuilder.Draw 的首次渲染帧。
        _host = new LiquidGlassHost(pluginInterface, log);

        var configDir = pluginInterface.GetPluginConfigDirectory();
        Directory.CreateDirectory(configDir);
        _themes = new ThemeManager(configDir, log);

        _ui = new UIContext(_host, _themes);

        pluginInterface.UiBuilder.Draw += OnDraw;
    }

    private void OnDraw()
    {
        if (!_visible)
            return;

        // 处理上一帧产生的拖拽事件：标题栏节点 IdHeader 被标记为 Draggable。
        // 注意引擎的 Draw 事件在这里触发后才会生成新一帧，所以读到的是上一帧的事件。
        var display = ImGui.GetIO().DisplaySize;
        foreach (ref readonly var ev in _host.Events)
        {
            if (ev.EventType == LGEventType.Drag && ev.CurrentNodeId == IdHeader)
            {
                _x = Math.Clamp(_x + ev.DeltaX, 0f, Math.Max(0f, display.X - 120f));
                _y = Math.Clamp(_y + ev.DeltaY, 0f, Math.Max(0f, display.Y - 60f));
            }
        }

        // UIContext.Render 内部会：轮询主题热重载 -> 构建指令流 -> 单次 P/Invoke 提交渲染。
        _ui.Render(Build);
    }

    private void Build(UIContext ui)
    {
        var theme = ui.Theme;
        var c = theme.Colors;

        var optics = ui.BuildThemeOptics();
        var shellVisual = Visual.Glass(
                c.GlassTintTop.WithAlpha(0.12f),
                c.GlassTintBottom.WithAlpha(0.24f),
                theme.Radii.WindowRadius,
                in optics,
                border: 1.25f,
                borderColor: new LGColor(1f, 1f, 1f, 0.68f))
            .WithShadow(28f, 12f, new LGColor(0f, 0.02f, 0.06f, 0.45f));

        using (ui.RootWindow(RootId, _x, _y, springDrag: true))
        {
            using (ui.Writer.Node(
                IdShell,
                LGInteractiveFlags.BlockMouse | LGInteractiveFlags.Hoverable | LGInteractiveFlags.ClipChildren,
                Flex.Column().Width(420f).Padding(18f).Gap(12f),
                in shellVisual))
            {
                // 标题栏：Draggable 让引擎捕获拖动并冒泡 Drag 事件；内部按钮会优先捕获点击。
                using (ui.Writer.Node(
                    IdHeader,
                    LGInteractiveFlags.BlockMouse | LGInteractiveFlags.Draggable,
                    Flex.Row().Height(36f).Justify(LGJustify.SpaceBetween).AlignItems(LGAlign.Center),
                    Visual.None))
                {
                    ui.Heading("最小接入示例");
                    if (ui.IconButton(IdClose, "×", c.AccentTop, 24f))
                        _visible = false;
                }

                ui.Divider();

                using (ui.GlassCard(0, Flex.Column().Padding(14f).Gap(10f)))
                {
                    ui.Text($"当前主题：{theme.Name}", size: 13.5f);
                    ui.MutedText("拖动标题栏可移动窗口；控件由 UIContext 声明式生成。", size: 12.5f, wrap: true);

                    // Slider 的 ref 参数直接传字段；返回 true 表示本帧值发生变化。
                    ui.Slider(IdSlider, "不透明度", ref _opacity, 0f, 1f, $"{_opacity * 100f:F0}%");

                    using (ui.Row(gap: 10f))
                    {
                        ui.Text("装饰效果", size: 13f);
                        ui.ToggleSwitch(IdToggle, ref _enabled);
                    }

                    ui.ProgressBar(IdProgress, _enabled ? _opacity : 0.03f, height: 12f);

                    if (ui.SpringButton(IdButton, "点我计数", GlassButtonVariant.Primary))
                        _clickCount++;

                    ui.MutedText($"已点击 {_clickCount} 次", size: 12f);
                }

                ui.Badge("LiquidGlass v0.1.0");
            }
        }
    }

    public void Dispose()
    {
        _pluginInterface.UiBuilder.Draw -= OnDraw;

        // 先停主题文件监听，再销毁原生宿主。
        _themes.Dispose();
        _host.Dispose();
    }
}
