using System;
using System.Collections.Generic;
using System.Numerics;
using Dalamud.Bindings.ImGui;
using Dalamud.LiquidGlass.Interop;
using Dalamud.LiquidGlass.Protocol;
using Dalamud.LiquidGlass.Theming;

namespace Dalamud.LiquidGlass.Declarative.Components;

/// <summary>
/// 阶段 4 声明式前端组件库上下文（类 SwiftUI / React 组件开发体验）：
/// 封装 <c>FlexBox</c>、<c>GlassCard</c>、<c>SpringButton</c>、<c>ToggleSwitch</c>、<c>Slider</c>、
/// <c>ProgressBar</c>、<c>SegmentedTabs</c>、<c>Badge</c>、<c>Text</c> 等高颜值内置组件，
/// 100% 由底层 C++20 DirectWrite 中文图集、Meta Yoga 布局树与 SpringSystem 物理引擎驱动。
/// </summary>
public sealed class UIContext
{
    private readonly LiquidGlassHost _host;
    private readonly ThemeManager _themes;
    private readonly HashSet<uint> _frameTargetClicks = new(16);

    private CommandWriter _writer = null!;
    private uint _draggingSliderId;
    private Vector2 _mousePos;
    private bool _mouseDown0;
    private bool _mouseClicked0;
    private bool _otherImGuiCaptures;

    public LiquidGlassHost Host => _host;
    public ThemeManager ThemeManager => _themes;
    public ThemeConfig Theme => _themes.Current;
    public CommandWriter Writer => _writer;

    public UIContext(LiquidGlassHost host, ThemeManager themes)
    {
        _host = host;
        _themes = themes;
    }

    /// <summary>执行单帧完整声明式组件渲染生命周期（自动热重载 JSON 主题 -> 捕获事件 -> 构建指令流 -> 单次 P/Invoke 提交）。</summary>
    public void Render(Action<UIContext> buildView)
    {
        _themes.PollHotReloadOnRenderThread(_host);

        var io = ImGui.GetIO();
        _mousePos = io.MousePos;
        _mouseDown0 = io.MouseDown[0];
        _mouseClicked0 = io.MouseClicked[0];
        _otherImGuiCaptures = ImGui.IsWindowHovered(ImGuiHoveredFlags.AnyWindow) || ImGui.IsAnyItemActive();

        if (!_mouseDown0)
        {
            _draggingSliderId = 0;
        }

        // 收集上一帧 Target 层点击事件，供 SpringButton / ToggleSwitch / SegmentedTabs 即时响应
        _frameTargetClicks.Clear();
        var events = _host.Events;
        for (var i = 0; i < events.Length; i++)
        {
            ref readonly var ev = ref events[i];
            if (ev.EventType == LGEventType.Click && ev.BubblingPhase == LGBubblingPhase.Target && ev.CurrentNodeId != 0)
            {
                _frameTargetClicks.Add(ev.CurrentNodeId);
            }
        }

        _host.ExecuteFrame(writer =>
        {
            _writer = writer;
            var t = _themes.Current;

            writer.SetGlobalBlur(0.85f + t.Optics.BlurAmount * 0.95f);
            writer.SetSpringConfig(
                t.Springs.WindowDragOmega,
                t.Springs.WindowDragZeta,
                t.Springs.ScaleOmega,
                t.Springs.ScaleZeta,
                t.Springs.LayoutOmega,
                t.Springs.LayoutZeta);

            buildView(this);
        });
    }

    public bool WasClicked(uint id) => _frameTargetClicks.Contains(id);

    public LGGlassOptics BuildThemeOptics(float blurScale = 1.0f, float refractionScale = 1.0f, float specularScale = 1.0f)
    {
        var o = Theme.Optics;
        return new LGGlassOptics
        {
            GlassOpacity = 1.0f,
            BlurAmount = Math.Clamp(o.BlurAmount * blurScale, 0.02f, 1.0f),
            RefractionStrength = o.RefractionStrength * refractionScale,
            BevelWidth = o.BevelWidth,
            ChromaticDispersion = o.ChromaticDispersion,
            SpecularIntensity = o.SpecularIntensity * specularScale,
            Vibrancy = o.Vibrancy,
            NoiseIntensity = o.NoiseIntensity,
        };
    }

    // ========================================================================
    // 1. 基础布局容器：RootWindow / FlexBox / Row / Column / GlassCard / Divider
    // ========================================================================

    public UiTree.RootScope RootWindow(
        uint rootId,
        float x,
        float y,
        float availWidth = 0f,
        float availHeight = 0f,
        bool springDrag = true)
    {
        return _writer.Root(
            rootId,
            x,
            y,
            availWidth,
            availHeight,
            useViewport: false,
            rootFlags: springDrag ? LGRootFlags.SpringDrag : LGRootFlags.None);
    }

    public UiTree.NodeScope FlexBox(scoped in LGFlexStyle layout, uint id = 0, LGNodeAnimFlags anim = LGNodeAnimFlags.None) =>
        _writer.Node(id, in layout, anim);

    public UiTree.NodeScope Row(float gap = 8f, LGAlign align = LGAlign.Center, LGJustify justify = LGJustify.FlexStart) =>
        _writer.Node(0, Flex.Row().Gap(gap).AlignItems(align).Justify(justify));

    public UiTree.NodeScope Column(float gap = 8f, LGAlign align = LGAlign.Stretch) =>
        _writer.Node(0, Flex.Column().Gap(gap).AlignItems(align));

    public UiTree.NodeScope GlassCard(
        uint id,
        scoped in LGFlexStyle layout,
        bool interactiveHover = false,
        bool accentTint = false,
        LGNodeAnimFlags anim = LGNodeAnimFlags.None,
        LGInteractiveFlags extraFlags = LGInteractiveFlags.None)
    {
        var c = Theme.Colors;
        var opt = BuildThemeOptics(blurScale: 0.85f, refractionScale: 0.72f, specularScale: 0.90f);
        var state = id != 0 ? _host.GetNodeState(id) : LGNodeState.None;
        var hovered = interactiveHover && (state & (LGNodeState.DirectHover | LGNodeState.SubtreeHover)) != 0;

        var topTint = accentTint
            ? c.AccentTop.WithAlpha(hovered ? 0.24f : 0.15f)
            : new LGColor(1f, 1f, 1f, hovered ? 0.14f : 0.09f);
        var botTint = new LGColor(0.02f, 0.05f, 0.12f, hovered ? 0.26f : 0.20f);

        var vis = Visual.Glass(
            topTint,
            botTint,
            radius: Theme.Radii.CardRadius,
            in opt,
            border: hovered ? 1.5f : 1.1f,
            borderColor: hovered ? c.AccentTop.WithAlpha(0.88f) : new LGColor(1f, 1f, 1f, 0.36f));

        var flags = extraFlags;
        if (interactiveHover)
            flags |= LGInteractiveFlags.Hoverable;

        return _writer.Node(id, flags, in layout, in vis, anim);
    }

    public void Divider(float horizontalMargin = 0f, float alpha = 0.20f)
    {
        var col = new LGColor(1f, 1f, 1f, alpha);
        _writer.Leaf(
            0,
            LGInteractiveFlags.None,
            Flex.Row().Height(1.0f).Margin(horizontalMargin, 0f, horizontalMargin, 0f),
            Visual.Solid(col, col, 0f));
    }

    // ========================================================================
    // 2. DirectWrite 本地中文排版组件：Text / Heading / MutedText / Badge
    // ========================================================================

    public void Text(
        ReadOnlySpan<char> text,
        float size = 14.0f,
        LGColor? color = null,
        LGFontWeight weight = LGFontWeight.Regular,
        LGTextAlign align = LGTextAlign.Left,
        bool wrap = false)
    {
        _writer.WriteText(text, size, color ?? Theme.Colors.TextPrimary, weight, align, wrap);
    }

    public void Heading(ReadOnlySpan<char> text, float size = 16.0f) =>
        _writer.WriteText(text, size, Theme.Colors.TextPrimary, LGFontWeight.SemiBold);

    public void MutedText(ReadOnlySpan<char> text, float size = 12.5f, bool wrap = false) =>
        _writer.WriteText(text, size, Theme.Colors.TextMuted, LGFontWeight.Regular, LGTextAlign.Left, wrap);

    public void Badge(ReadOnlySpan<char> label, LGColor? tint = null)
    {
        var baseCol = tint ?? Theme.Colors.AccentTop;
        var opt = LGGlassOptics.CreatePreset(blur: 0.18f, refraction: 14f, bevel: 10f, dispersion: 0.15f, specular: 1.35f);
        var vis = Visual.Glass(
            baseCol.WithAlpha(0.38f),
            baseCol.WithAlpha(0.24f),
            radius: 99f,
            in opt,
            border: 1.0f,
            borderColor: new LGColor(1f, 1f, 1f, 0.68f));

        using (_writer.Node(0, LGInteractiveFlags.None, Flex.Row().Shrink(0f).Padding(10f, 3f).Center(), in vis))
        {
            _writer.WriteText(label, 12.0f, Theme.Colors.TextPrimary, LGFontWeight.SemiBold, LGTextAlign.Center);
        }
    }

    // ========================================================================
    // 3. Q 弹物理交互组件：SpringButton / IconButton / ToggleSwitch
    // ========================================================================

    public bool SpringButton(
        uint id,
        ReadOnlySpan<char> label,
        GlassButtonVariant variant = GlassButtonVariant.Default,
        LGFlexStyle? customLayout = null,
        bool stopPropagation = true,
        float fontSize = 13.5f)
    {
        var c = Theme.Colors;
        var hovered = (_host.GetNodeState(id) & LGNodeState.DirectHover) != 0;
        var opt = LGGlassOptics.CreatePreset(blur: 0.18f, refraction: 18f, bevel: 14f, dispersion: 0.18f, specular: 1.42f);

        var (top, bot, glow, borderAlpha) = variant switch
        {
            GlassButtonVariant.Primary => (
                c.AccentTop.WithAlpha(hovered ? 0.62f : 0.46f),
                c.AccentBottom.WithAlpha(hovered ? 0.72f : 0.56f),
                c.AccentGlow,
                0.90f),
            GlassButtonVariant.Success => (
                c.SecondaryTop.WithAlpha(hovered ? 0.64f : 0.46f),
                c.SecondaryBottom.WithAlpha(hovered ? 0.74f : 0.56f),
                c.SecondaryTop.WithAlpha(0.42f),
                0.90f),
            GlassButtonVariant.Danger => (
                c.DangerTop.WithAlpha(hovered ? 0.66f : 0.48f),
                c.DangerBottom.WithAlpha(hovered ? 0.76f : 0.58f),
                c.DangerTop.WithAlpha(0.40f),
                0.90f),
            GlassButtonVariant.Ghost => (
                new LGColor(1f, 1f, 1f, hovered ? 0.16f : 0.06f),
                new LGColor(1f, 1f, 1f, hovered ? 0.08f : 0.02f),
                default,
                hovered ? 0.65f : 0.25f),
            _ => (
                new LGColor(1f, 1f, 1f, hovered ? 0.20f : 0.10f),
                new LGColor(0.02f, 0.05f, 0.12f, 0.22f),
                default,
                hovered ? 0.85f : 0.40f),
        };

        var vis = Visual.Glass(top, bot, Theme.Radii.ControlRadius, in opt, border: 1.2f, borderColor: new LGColor(1f, 1f, 1f, borderAlpha));
        if (glow.A > 0.01f)
            vis = vis.WithShadow(12f, 2f, glow);

        var flags = LGInteractiveFlags.BlockMouse | LGInteractiveFlags.Clickable | LGInteractiveFlags.Hoverable;
        if (stopPropagation)
            flags |= LGInteractiveFlags.StopPropagation;

        var layout = customLayout ?? Flex.Row().Shrink(0f).Padding(12f, 6f).Center();

        // 开启 LGNodeAnimFlags.SpringScale：C++ SpringSystem 自动驱动按钮与内部汉字同步 Q 弹缩放！
        using (_writer.Node(id, flags, in layout, in vis, LGNodeAnimFlags.SpringScale))
        {
            _writer.WriteText(
                label,
                fontSize,
                c.TextPrimary,
                variant is GlassButtonVariant.Primary or GlassButtonVariant.Success or GlassButtonVariant.Danger
                    ? LGFontWeight.SemiBold
                    : LGFontWeight.Regular,
                LGTextAlign.Center);
        }

        return WasClicked(id);
    }

    public bool IconButton(uint id, ReadOnlySpan<char> symbol, LGColor accent, float diameter = 24.0f)
    {
        var hovered = (_host.GetNodeState(id) & LGNodeState.DirectHover) != 0;
        var opt = LGGlassOptics.CreatePreset(blur: 0.10f, refraction: 16f, bevel: diameter * 0.5f, dispersion: 0.18f, specular: 1.48f);
        var vis = Visual.Glass(
                accent.WithAlpha(hovered ? 0.78f : 0.34f),
                accent.WithAlpha(hovered ? 0.64f : 0.18f),
                radius: diameter * 0.5f,
                in opt,
                border: 1.2f,
                borderColor: new LGColor(1f, 1f, 1f, hovered ? 0.96f : 0.58f))
            .WithShadow(hovered ? 12f : 0f, 0f, accent.WithAlpha(0.65f));

        using (_writer.Node(
            id,
            LGInteractiveFlags.BlockMouse | LGInteractiveFlags.Clickable | LGInteractiveFlags.Hoverable | LGInteractiveFlags.StopPropagation,
            Flex.Size(diameter, diameter).Shrink(0f).Center(),
            in vis,
            LGNodeAnimFlags.SpringScale))
        {
            _writer.WriteText(symbol, 13.0f, Theme.Colors.TextPrimary, LGFontWeight.SemiBold, LGTextAlign.Center);
        }

        return WasClicked(id);
    }

    public bool ToggleSwitch(uint id, ref bool isOn)
    {
        if (WasClicked(id))
        {
            isOn = !isOn;
        }

        var c = Theme.Colors;
        var hovered = (_host.GetNodeState(id) & LGNodeState.DirectHover) != 0;
        var opt = LGGlassOptics.CreatePreset(blur: 0.15f, refraction: 16f, bevel: 12f, dispersion: 0.16f, specular: 1.35f);

        var trackVis = Visual.Glass(
                isOn ? c.AccentTop.WithAlpha(0.66f) : new LGColor(1f, 1f, 1f, hovered ? 0.20f : 0.10f),
                isOn ? c.AccentBottom.WithAlpha(0.74f) : new LGColor(0.02f, 0.04f, 0.08f, 0.30f),
                radius: 12.0f,
                in opt,
                border: 1.1f,
                borderColor: new LGColor(1f, 1f, 1f, isOn ? 0.88f : 0.36f))
            .WithShadow(isOn ? 10f : 0f, 0f, c.AccentGlow);

        using (_writer.Node(
            id,
            LGInteractiveFlags.BlockMouse | LGInteractiveFlags.Clickable | LGInteractiveFlags.Hoverable | LGInteractiveFlags.StopPropagation,
            Flex.Row().Size(46f, 24f).Shrink(0f).Padding(3f).AlignItems(LGAlign.Center),
            in trackVis,
            LGNodeAnimFlags.SpringScale))
        {
            var knobVis = Visual.Solid(new LGColor(1f, 1f, 1f, 0.98f), new LGColor(0.90f, 0.94f, 1f, 0.98f), 9f)
                .WithShadow(4f, 1f, new LGColor(0f, 0f, 0f, 0.40f));

            // 赋予圆珠独立派生 ID + SpringLayout：C++ SpringSystem 自动以胡克弹簧将圆珠从 0px Q 弹滑至 22px！
            _writer.Leaf(
                id ^ 0x80000000u,
                LGInteractiveFlags.None,
                Flex.Size(18f, 18f).Shrink(0f).Margin(isOn ? 22.0f : 0.0f, 0f, 0f, 0f),
                in knobVis,
                LGNodeAnimFlags.SpringLayout);
        }

        return isOn;
    }

    // ========================================================================
    // 4. 1:1 精确跟手水晶滑块 / 弹簧进度条 / 液态水滴分段导航
    // ========================================================================

    public bool Slider(
        uint id,
        ReadOnlySpan<char> label,
        ref float value,
        float min,
        float max,
        string valueText,
        bool isSelfStretchingContainerWidth = false,
        float currentContainerWidth = 0f)
    {
        var changed = false;

        // 当帧零延迟命中检测与 1:1 像素级跟手解算
        if (_mouseDown0 && _draggingSliderId == 0 && _mouseClicked0 && !_otherImGuiCaptures)
        {
            if (_host.TryGetLayout(id, out var hitRect) &&
                _mousePos.X >= hitRect.X - 8f && _mousePos.X <= hitRect.X + hitRect.Width + 8f &&
                _mousePos.Y >= hitRect.Y - 4f && _mousePos.Y <= hitRect.Y + hitRect.Height + 4f)
            {
                _draggingSliderId = id;
            }
        }

        if (_draggingSliderId == 0 && _mouseDown0 && _host.LastFrameResult.ActiveElementId == id)
        {
            _draggingSliderId = id;
        }

        if (_draggingSliderId == id && _host.TryGetLayout(id, out var trackRect) && trackRect.Width > 4.0f)
        {
            var span = Math.Max(1e-5f, max - min);
            if (isSelfStretchingContainerWidth && currentContainerWidth > trackRect.Width)
            {
                var fixedOverhead = currentContainerWidth - trackRect.Width;
                var tMinWidth = Math.Max(40.0f, min - fixedOverhead);
                var tMaxWidth = tMinWidth + span;
                var d = Math.Clamp(_mousePos.X - trackRect.X, 0.0f, tMaxWidth);
                var disc = tMinWidth * tMinWidth + 4.0f * span * d;
                var exactNorm = (-tMinWidth + MathF.Sqrt(disc)) / (2.0f * span);
                var newVal = MathF.Round(min + Math.Clamp(exactNorm, 0.0f, 1.0f) * span);
                if (MathF.Abs(newVal - value) > 1e-4f)
                {
                    value = newVal;
                    changed = true;
                }
            }
            else
            {
                var norm = Math.Clamp((_mousePos.X - trackRect.X) / trackRect.Width, 0.0f, 1.0f);
                var newVal = min + norm * span;
                if (MathF.Abs(newVal - value) > 1e-5f)
                {
                    value = newVal;
                    changed = true;
                }
            }
        }

        var c = Theme.Colors;
        var t = Math.Clamp((value - min) / Math.Max(1e-5f, max - min), 0.0f, 1.0f);
        var state = _host.GetNodeState(id);
        var activeOrHover = _draggingSliderId == id || (state & (LGNodeState.DirectHover | LGNodeState.Active)) != 0;

        using (_writer.Node(0, Flex.Row().AlignItems(LGAlign.Center).Gap(12.0f)))
        {
            using (_writer.Node(0, Flex.Row().Width(152.0f).Shrink(0f).AlignItems(LGAlign.Center)))
            {
                _writer.WriteText(label, 13.5f, c.TextPrimary);
            }

            using (_writer.Node(
                id,
                LGInteractiveFlags.BlockMouse | LGInteractiveFlags.Clickable | LGInteractiveFlags.Draggable,
                Flex.Row().Flex1().MinWidth(40.0f).Height(22.0f).AlignItems(LGAlign.Center),
                Visual.None))
            {
                _writer.Leaf(0, LGInteractiveFlags.None,
                    Flex.Row().Height(8.0f).Absolute(left: 0f, top: 7f, right: 0f),
                    Visual.Solid(new LGColor(0.02f, 0.04f, 0.08f, 0.45f), new LGColor(0.04f, 0.07f, 0.14f, 0.35f), 4f, 1f, new LGColor(1f, 1f, 1f, 0.18f)));

                var fillVis = Visual.Solid(c.AccentTop, c.AccentBottom, 4f)
                    .WithShadow(10f, 0f, c.AccentGlow);
                _writer.Leaf(0, LGInteractiveFlags.None, Flex.Row().WidthPercent(t * 100.0f).Shrink(0f).Height(8.0f), in fillVis);

                var knobSize = activeOrHover ? 20.0f : 18.0f;
                var halfKnob = knobSize * 0.5f;
                var knobOpt = LGGlassOptics.CreatePreset(blur: 0.05f, refraction: 22f, bevel: 10f, dispersion: 0.25f, specular: 1.65f);
                var knobVis = Visual.Glass(
                        new LGColor(1f, 1f, 1f, 0.48f),
                        c.AccentTop.WithAlpha(0.38f),
                        radius: halfKnob,
                        in knobOpt,
                        border: 1.6f,
                        borderColor: new LGColor(1f, 1f, 1f, 0.98f))
                    .WithShadow(activeOrHover ? 12f : 6f, 2f, activeOrHover ? c.AccentGlow : new LGColor(0f, 0f, 0f, 0.40f));

                _writer.Leaf(0, LGInteractiveFlags.None, Flex.Size(knobSize, knobSize).Shrink(0f).Margin(-halfKnob, 0f, -halfKnob, 0f), in knobVis);
            }

            using (_writer.Node(0, Flex.Row().Width(64.0f).Shrink(0f).Justify(LGJustify.FlexEnd).AlignItems(LGAlign.Center)))
            {
                _writer.WriteText(valueText, 13.0f, c.TextSecondary, LGFontWeight.Regular, LGTextAlign.Right);
            }
        }

        return changed;
    }

    public void ProgressBar(
        uint id,
        float ratio,
        float height = 13.0f,
        LGColor? fillTop = null,
        LGColor? fillBottom = null,
        bool springSmooth = false)
    {
        var c = Theme.Colors;
        var top = fillTop ?? c.AccentTop;
        var bot = fillBottom ?? c.AccentBottom;
        var r = height * 0.5f;
        var pct = Math.Clamp(ratio, 0.03f, 1.0f) * 100.0f;
        var opt = LGGlassOptics.CreatePreset(blur: 0.12f, refraction: 14f, bevel: r, dispersion: 0.18f, specular: 1.45f);

        var trackVis = Visual.Solid(
            new LGColor(0.02f, 0.04f, 0.08f, 0.44f),
            new LGColor(0.05f, 0.08f, 0.14f, 0.36f),
            radius: r,
            border: 1.0f,
            borderColor: new LGColor(1f, 1f, 1f, 0.20f));

        using (_writer.Node(0, LGInteractiveFlags.None, Flex.Row().Height(height), in trackVis))
        {
            var fillVis = Visual.Glass(
                    top.WithAlpha(0.76f),
                    bot.WithAlpha(0.84f),
                    radius: r,
                    in opt,
                    border: 1.0f,
                    borderColor: new LGColor(1f, 1f, 1f, 0.85f))
                .WithShadow(10f, 0f, top.WithAlpha(0.45f));

            _writer.Leaf(
                springSmooth ? id : 0u,
                LGInteractiveFlags.None,
                Flex.Row().WidthPercent(pct).Shrink(0f).HeightPercent(100.0f),
                in fillVis,
                springSmooth && id != 0 ? LGNodeAnimFlags.SpringLayout : LGNodeAnimFlags.None);
        }
    }

    public int SegmentedTabs(uint barId, ReadOnlySpan<string> titles, ref int activeIndex)
    {
        var c = Theme.Colors;
        var barVis = Visual.Solid(
            new LGColor(0.02f, 0.04f, 0.08f, 0.30f),
            new LGColor(0.04f, 0.07f, 0.14f, 0.22f),
            radius: 14.0f,
            border: 1.0f,
            borderColor: new LGColor(1f, 1f, 1f, 0.18f));

        for (var i = 0; i < titles.Length; i++)
        {
            if (WasClicked(barId + 1u + (uint)i))
            {
                activeIndex = i;
            }
        }

        activeIndex = Math.Clamp(activeIndex, 0, Math.Max(0, titles.Length - 1));

        // 读取上一帧 Yoga 为目标页签算出的精确局部偏移，交由 C++ SpringSystem (SpringLayout) 驱动水滴胶囊 Q 弹滑行！
        var pillLeft = 4.0f;
        var pillWidth = 100.0f;
        var targetTabId = barId + 1u + (uint)activeIndex;
        if (_host.TryGetLayout(barId, out var barRect) &&
            _host.TryGetLayout(targetTabId, out var tabRect) &&
            tabRect.Width > 10f)
        {
            pillLeft = tabRect.X - barRect.X;
            pillWidth = tabRect.Width;
        }

        using (_writer.Node(barId, LGInteractiveFlags.None, Flex.Row().Padding(4.0f).Gap(4.0f), in barVis))
        {
            var pillOpt = LGGlassOptics.CreatePreset(blur: 0.15f, refraction: 22f, bevel: 14f, dispersion: 0.20f, specular: 1.50f);
            var pillVis = Visual.Glass(
                    c.AccentTop.WithAlpha(0.50f),
                    c.AccentBottom.WithAlpha(0.60f),
                    radius: 10.0f,
                    in pillOpt,
                    border: 1.2f,
                    borderColor: new LGColor(1f, 1f, 1f, 0.92f))
                .WithShadow(12.0f, 0.0f, c.AccentGlow);

            // 若正在拖拽窗口宽度滑块，临时关闭胶囊宽度弹簧避免滞后；常规页签切换则启用 C++ 原生 Q 弹胡克弹簧！
            var pillAnim = _draggingSliderId != 0 ? LGNodeAnimFlags.None : LGNodeAnimFlags.SpringLayout;
            _writer.Leaf(
                barId ^ 0x40000000u,
                LGInteractiveFlags.None,
                Flex.Row().Width(pillWidth).Height(30.0f).Absolute(left: pillLeft, top: 4.0f),
                in pillVis,
                pillAnim);

            for (var i = 0; i < titles.Length; i++)
            {
                var tabId = barId + 1u + (uint)i;
                var active = activeIndex == i;
                var hovered = (_host.GetNodeState(tabId) & LGNodeState.DirectHover) != 0;

                var hoverVis = Visual.Solid(
                    new LGColor(1f, 1f, 1f, (hovered && !active) ? 0.12f : 0.0f),
                    new LGColor(1f, 1f, 1f, (hovered && !active) ? 0.06f : 0.0f),
                    radius: 10.0f);

                using (_writer.Node(
                    tabId,
                    LGInteractiveFlags.BlockMouse | LGInteractiveFlags.Clickable | LGInteractiveFlags.Hoverable,
                    Flex.Row().Flex1().Height(30.0f).Center(),
                    in hoverVis))
                {
                    _writer.WriteText(
                        titles[i],
                        13.5f,
                        active ? c.TextPrimary : c.TextSecondary,
                        active ? LGFontWeight.SemiBold : LGFontWeight.Regular,
                        LGTextAlign.Center);
                }
            }
        }

        return activeIndex;
    }
}
