using System;
using System.Collections.Generic;
using Dalamud.Bindings.ImGui;
using Dalamud.LiquidGlass.Declarative;
using Dalamud.LiquidGlass.Declarative.Components;
using Dalamud.LiquidGlass.Interop;
using Dalamud.LiquidGlass.Theming;

namespace Dalamud.LiquidGlass.Showcase;

/// <summary>
/// 阶段 4 终极形态声明式工作台 (LIQUID GLASS ENGINE v1.0 · PHASE 4 COMPLETE)：
/// - 0 行 ImGui 绘制代码：全部图形由 LiquidGlass.hlsl 合批渲染，全部中文由 C++20 DirectWrite 2048x2048 纹理图集 (TextAtlas.hlsl) 渲染；
/// - 拖动主窗口与水滴透镜具有真实二阶欠阻尼胡克弹簧 Q 弹果冻跟随与急停回弹手感（可在面板内实时调节 Q 弹阻尼比）；
/// - 全部交互控件基于声明式 UIContext 组件库 (GlassCard / SpringButton / ToggleSwitch / Slider / ProgressBar / SegmentedTabs / Badge) 构建；
/// - 支持外部修改 themes/*.json 实时无感热重载配色、折射光学、物理弹簧参数与本地系统字体族。
/// </summary>
public sealed class LiquidGlassStudioDashboard
{
    private const uint RootMainWindow       = 1u;
    private const uint RootDropletWindow    = 2u;

    private const uint IdWindowShell        = 1000u;
    private const uint IdWindowBodyMeasure  = 1005u;
    private const uint IdHeaderDragZone     = 1001u;
    private const uint IdBtnReset           = 1010u;
    private const uint IdBtnCollapse        = 1011u;
    private const uint IdBtnClose           = 1012u;

    private const uint IdMainTabBar         = 1020u; // 占用 1020..1026
    private const uint IdPresetBase         = 1050u; // 1050..1053
    private const uint IdThemeBase          = 1300u; // 1300..1307

    // 页签 1：Flexbox + Q弹布局弹簧实验室
    private const uint IdSliderWinWidth     = 2001u;
    private const uint IdSliderFlexGap      = 2002u;
    private const uint IdFlexBtnDir         = 2010u;
    private const uint IdFlexBtnJustify     = 2011u;
    private const uint IdFlexBtnAlign       = 2012u;
    private const uint IdFlexBtnAddItem     = 2013u;
    private const uint IdFlexBtnRemItem     = 2014u;
    private const uint IdSandboxContainer   = 2020u;
    private const uint IdSandboxItemBase    = 2100u; // 2100..2107

    // 页签 2：FFXIV 动态水晶量谱与声明式组件展台
    private const uint IdOrbBase            = 3600u; // 3600..3602
    private const uint IdSwitchAnimateHud   = 3610u;
    private const uint IdGaugeHp            = 3620u;
    private const uint IdGaugeMp            = 3621u;
    private const uint IdGaugeCast          = 3622u;
    private const uint IdBtnBurstHeal       = 3630u;

    // 页签 3：DOM 事件冒泡监视器
    private const uint IdBubbleOuter        = 3100u;
    private const uint IdBubbleMiddle       = 3200u;
    private const uint IdBubbleAllowBtn     = 3301u;
    private const uint IdBubbleStopBtn      = 3302u;
    private const uint IdBubbleResetBtn     = 3303u;

    // 页签 4：液态光学、Q 弹物理与 JSON 主题热重载中心
    private const uint IdSliderBlur         = 4100u;
    private const uint IdSliderRefraction   = 4101u;
    private const uint IdSliderDispersion   = 4102u;
    private const uint IdSliderBounceZeta   = 4104u;
    private const uint IdSliderDragSpeed    = 4105u;
    private const uint IdSwitchDroplet      = 4200u;
    private const uint IdFontYaHei          = 4300u;
    private const uint IdFontDengXian       = 4301u;
    private const uint IdFontSimHei         = 4302u;
    private const uint IdBtnSaveJson        = 4310u;
    private const uint IdBtnOpenJsonDir     = 4311u;

    // 独立悬浮水滴透镜珠
    private const uint IdFloatingDroplet    = 5000u;

    private static readonly string[] TabTitles =
    [
        "Flexbox 弹簧排版",
        "FFXIV 组件库",
        "事件冒泡链",
        "光学与 JSON 主题",
        "全链路遥测"
    ];

    public bool IsVisible { get; set; } = true;
    private bool _isCollapsed;
    private float _winX = 96.0f;
    private float _winY = 84.0f;
    private float _windowWidth = 620.0f;

    private float _collapseVisibility = 1.0f;
    private float _lastExpandedBodyHeight = 440.0f;

    private bool _showFloatingDroplet = true;
    private bool _dropletCapsuleShape;
    private float _dropletX = 748.0f;
    private float _dropletY = 148.0f;
    private float _dropletDragTravel;

    private int _activeTab;
    private int _materialPreset;

    // Flexbox 沙盒状态
    private LGFlexDirection _sandboxDir = LGFlexDirection.Row;
    private LGJustify _sandboxJustify = LGJustify.FlexStart;
    private LGAlign _sandboxAlign = LGAlign.Center;
    private float _sandboxGap = 10.0f;
    private int _sandboxCardCount = 5;
    private int _selectedSandboxCard = -1;

    // FFXIV 声明式组件展台状态
    private bool _animateHud = true;
    private readonly bool[] _aetherOrbs = [true, true, false];
    private float _shieldBonus;

    // 事件冒泡统计
    private int _outerBubbleClicks;
    private int _middleBubbleClicks;
    private int _allowBtnClicks;
    private int _stopBtnClicks;
    private string _lastBubbleTrace = "请点击下方「L3 允许冒泡 ↑」或「L3 StopPropagation ✋」观察父链传播";
    private string _lastHoverChain = "移入下方三层嵌套琉璃容器观察 DirectHover 与父链 SubtreeHover 高亮";

    private float _breathTime;
    private float _hudAnimTime;

    private readonly UIContext _uiContext;
    private readonly Action? _onUserHideRequested;

    public LiquidGlassStudioDashboard(LiquidGlassHost host, ThemeManager themeManager, Action? onUserHideRequested = null)
    {
        _uiContext = new UIContext(host, themeManager);
        _onUserHideRequested = onUserHideRequested;
    }

    public void ApplyMaterialPreset(int presetIndex)
    {
        _materialPreset = Math.Clamp(presetIndex, 0, 3);
        var o = _uiContext.Theme.Optics;
        switch (_materialPreset)
        {
            case 0: // iOS 26 液态水晶
                o.BlurAmount = 0.46f; o.RefractionStrength = 32.0f; o.BevelWidth = 30.0f;
                o.ChromaticDispersion = 0.22f; o.SpecularIntensity = 1.38f; o.TintDensity = 0.18f;
                break;
            case 1: // visionOS 空间磨砂
                o.BlurAmount = 0.82f; o.RefractionStrength = 20.0f; o.BevelWidth = 24.0f;
                o.ChromaticDispersion = 0.10f; o.SpecularIntensity = 1.15f; o.TintDensity = 0.26f;
                break;
            case 2: // 纯净水滴凸透镜
                o.BlurAmount = 0.04f; o.RefractionStrength = 46.0f; o.BevelWidth = 38.0f;
                o.ChromaticDispersion = 0.32f; o.SpecularIntensity = 1.65f; o.TintDensity = 0.06f;
                break;
            case 3: // 黑曜深磨砂
                o.BlurAmount = 0.94f; o.RefractionStrength = 24.0f; o.BevelWidth = 26.0f;
                o.ChromaticDispersion = 0.15f; o.SpecularIntensity = 1.25f; o.TintDensity = 0.46f;
                break;
        }
    }

    public void ResetLayoutAndParams()
    {
        _winX = 96.0f;
        _winY = 84.0f;
        _windowWidth = 620.0f;
        _dropletX = 748.0f;
        _dropletY = 148.0f;
        _isCollapsed = false;
        _showFloatingDroplet = true;
        _animateHud = true;
        _sandboxDir = LGFlexDirection.Row;
        _sandboxJustify = LGJustify.FlexStart;
        _sandboxAlign = LGAlign.Center;
        _sandboxGap = 10.0f;
        _sandboxCardCount = 5;
        _uiContext.ThemeManager.SelectTheme(0);
        _uiContext.Theme.Springs.WindowDragOmega = 26.0f;
        _uiContext.Theme.Springs.WindowDragZeta = 0.56f;
        ApplyMaterialPreset(0);
        IsVisible = true;
    }

    public void UpdateAndRender()
    {
        if (!IsVisible)
            return;

        var io = ImGui.GetIO();
        var dt = Math.Clamp(io.DeltaTime, 0.0001f, 0.1f);
        _breathTime += dt;
        if (_animateHud)
            _hudAnimTime += dt;
        if (_shieldBonus > 0.001f)
            _shieldBonus = Math.Max(0.0f, _shieldBonus - dt * 0.35f);

        // 折叠卷帘过渡
        var targetVis = _isCollapsed ? 0.0f : 1.0f;
        _collapseVisibility += (targetVis - _collapseVisibility) * (1.0f - MathF.Exp(-16.0f * dt));
        if (MathF.Abs(_collapseVisibility - targetVis) < 0.002f)
            _collapseVisibility = targetVis;

        // 处理上一帧拖拽与事件冒泡
        ProcessDragAndBubbleTelemetry(_uiContext.Host, io.DisplaySize);

        // 执行声明式 UIContext 渲染（100% 原生 DirectWrite 中文 + Yoga + SpringSystem）
        _uiContext.Render(BuildDeclarativeStudio);

        if (!_isCollapsed && _collapseVisibility > 0.99f &&
            _uiContext.Host.TryGetLayout(IdWindowBodyMeasure, out var bodyRect) && bodyRect.Height > 20f)
        {
            _lastExpandedBodyHeight = bodyRect.Height;
        }
    }

    private void ProcessDragAndBubbleTelemetry(LiquidGlassHost host, System.Numerics.Vector2 displaySize)
    {
        var prev = host.LastFrameResult;
        var events = host.Events;
        List<string>? clickChain = null;

        for (var i = 0; i < events.Length; i++)
        {
            ref readonly var ev = ref events[i];

            if (ev.EventType == LGEventType.Drag && ev.BubblingPhase == LGBubblingPhase.Target)
            {
                if (ev.CurrentNodeId == IdHeaderDragZone)
                {
                    _winX = Math.Clamp(_winX + ev.DeltaX, 8.0f, Math.Max(8.0f, displaySize.X - _windowWidth - 8.0f));
                    _winY = Math.Clamp(_winY + ev.DeltaY, 8.0f, Math.Max(8.0f, displaySize.Y - 64.0f));
                }
                else if (ev.CurrentNodeId == IdFloatingDroplet)
                {
                    _dropletX = Math.Clamp(_dropletX + ev.DeltaX, 8.0f, Math.Max(8.0f, displaySize.X - 180.0f));
                    _dropletY = Math.Clamp(_dropletY + ev.DeltaY, 8.0f, Math.Max(8.0f, displaySize.Y - 180.0f));
                    _dropletDragTravel += MathF.Abs(ev.DeltaX) + MathF.Abs(ev.DeltaY);
                }
            }
            else if (ev.EventType == LGEventType.Click)
            {
                if (ev.CurrentNodeId == IdBubbleOuter) _outerBubbleClicks++;
                else if (ev.CurrentNodeId == IdBubbleMiddle) _middleBubbleClicks++;
                else if (ev.CurrentNodeId == IdBubbleAllowBtn) _allowBtnClicks++;
                else if (ev.CurrentNodeId == IdBubbleStopBtn) _stopBtnClicks++;

                if (ev.TargetNodeId is IdBubbleOuter or IdBubbleMiddle or IdBubbleAllowBtn or IdBubbleStopBtn)
                {
                    clickChain ??= new List<string>(4);
                    var tag = ev.BubblingPhase == LGBubblingPhase.Target ? "Target" : "Bubble↑";
                    clickChain.Add($"{DescribeNode(ev.CurrentNodeId)}[{tag}]");
                }
            }
        }

        if (clickChain is { Count: > 0 })
        {
            var stopped = prev.ClickedElementId == IdBubbleStopBtn;
            _lastBubbleTrace = string.Join(" -> ", clickChain) + (stopped ? " -> [StopPropagation 已截断]" : "");
        }

        if (prev.ActiveElementId != IdFloatingDroplet)
            _dropletDragTravel = 0.0f;

        if (_activeTab == 2)
        {
            var outer = host.GetNodeState(IdBubbleOuter);
            var mid   = host.GetNodeState(IdBubbleMiddle);
            var allow = host.GetNodeState(IdBubbleAllowBtn);
            var stop  = host.GetNodeState(IdBubbleStopBtn);

            if ((allow & LGNodeState.DirectHover) != 0)
                _lastHoverChain = "悬停链：L3 允许冒泡 [DirectHover] -> L2 子卡 [SubtreeHover] -> L1 外层 [SubtreeHover]";
            else if ((stop & LGNodeState.DirectHover) != 0)
                _lastHoverChain = "悬停链：L3 截断按钮 [DirectHover] -> L2 子卡 [SubtreeHover] -> L1 外层 [SubtreeHover]";
            else if ((mid & LGNodeState.DirectHover) != 0)
                _lastHoverChain = "悬停链：L2 中层战术子卡 [DirectHover] -> L1 外层容器 [SubtreeHover]";
            else if ((outer & LGNodeState.DirectHover) != 0)
                _lastHoverChain = "悬停链：L1 外层琉璃容器 [DirectHover]";
            else
                _lastHoverChain = "悬停链：(移入下方三层嵌套琉璃容器观察 DirectHover 与父链 SubtreeHover 边框点亮)";
        }
    }

    private static string DescribeNode(uint id) => id switch
    {
        IdBubbleOuter => "#3100 外层",
        IdBubbleMiddle => "#3200 中层",
        IdBubbleAllowBtn => "#3301 允许冒泡",
        IdBubbleStopBtn => "#3302 截断冒泡",
        IdWindowShell => "#1000 窗口壳",
        _ => $"#{id}",
    };

    // ========================================================================
    // 100% 声明式前端组件树构建 (零 ImGui 依赖！)
    // ========================================================================
    private void BuildDeclarativeStudio(UIContext ui)
    {
        var theme = ui.Theme;
        var c = theme.Colors;
        var o = theme.Optics;

        var shellHovered = (ui.Host.GetNodeState(IdWindowShell) & (LGNodeState.DirectHover | LGNodeState.SubtreeHover)) != 0;
        var shellOptics = ui.BuildThemeOptics();
        var shellVisual = Visual.Glass(
                c.GlassTintTop.WithAlpha(o.TintDensity * 0.55f),
                c.GlassTintBottom.WithAlpha(o.TintDensity * 1.15f),
                radius: theme.Radii.WindowRadius,
                in shellOptics,
                border: shellHovered ? 1.6f : 1.25f,
                borderColor: new LGColor(1f, 1f, 1f, shellHovered ? 0.92f : 0.68f))
            .WithShadow(32.0f, 16.0f, new LGColor(0.0f, 0.02f, 0.06f, 0.50f));

        var shellLayout = Flex.Column().Width(_windowWidth);
        if (_collapseVisibility < 0.995f)
        {
            shellLayout = shellLayout.Height(MathF.Round(56.0f + _lastExpandedBodyHeight * _collapseVisibility));
        }

        // Root 1: 主工作台（springDrag: true 开启 Q 弹欠阻尼窗口拖拽与急停微果冻回弹！）
        using (ui.RootWindow(RootMainWindow, _winX, _winY, availWidth: _windowWidth, availHeight: 0f, springDrag: true))
        {
            using (ui.Writer.Node(
                IdWindowShell,
                LGInteractiveFlags.BlockMouse | LGInteractiveFlags.Hoverable | LGInteractiveFlags.ClipChildren,
                in shellLayout,
                in shellVisual))
            {
                BuildTitleHeader(ui);

                if (_collapseVisibility > 0.005f)
                {
                    using (ui.FlexBox(Flex.Column().Shrink(0f), IdWindowBodyMeasure))
                    {
                        ui.Divider(horizontalMargin: 18.0f, alpha: 0.20f);

                        using (ui.FlexBox(Flex.Column().Padding(18.0f, 14.0f, 18.0f, 18.0f).Gap(12.0f)))
                        {
                            ui.SegmentedTabs(IdMainTabBar, TabTitles, ref _activeTab);

                            switch (_activeTab)
                            {
                                case 0: BuildTabFlexboxSpringLab(ui); break;
                                case 1: BuildTabFfxivComponentShowcase(ui); break;
                                case 2: BuildTabEventBubbling(ui); break;
                                case 3: BuildTabOpticsAndJsonTheme(ui); break;
                                case 4: BuildTabFullTelemetry(ui); break;
                            }

                            BuildFooterThemeBar(ui);
                        }
                    }
                }
            }
        }

        // Root 2: 独立悬浮纯净水滴折射透镜珠 (同样享受 Q 弹胡克弹簧拖拽与运动微果冻拉伸！)
        if (_showFloatingDroplet)
        {
            var dropW = _dropletCapsuleShape ? 236.0f : 164.0f;
            var dropH = _dropletCapsuleShape ? 128.0f : 164.0f;
            var dropR = Math.Min(dropW, dropH) * 0.5f;
            var dropHovered = ui.Host.GetNodeState(IdFloatingDroplet) != LGNodeState.None;

            if (ui.WasClicked(IdFloatingDroplet) && _dropletDragTravel < 6.0f)
            {
                _dropletCapsuleShape = !_dropletCapsuleShape;
            }

            var dropOptics = new LGGlassOptics
            {
                GlassOpacity = 1.0f,
                BlurAmount = 0.03f,
                RefractionStrength = 44.0f,
                BevelWidth = 46.0f,
                ChromaticDispersion = 0.30f,
                SpecularIntensity = dropHovered ? 1.72f : 1.48f,
                Vibrancy = 1.20f,
                NoiseIntensity = 0.004f,
            };

            var dropVis = Visual.Glass(
                    c.GlassTintTop.WithAlpha(0.05f),
                    c.AccentTop.WithAlpha(0.04f),
                    dropR,
                    in dropOptics,
                    border: dropHovered ? 1.8f : 1.3f,
                    borderColor: new LGColor(1f, 1f, 1f, dropHovered ? 0.96f : 0.78f))
                .WithShadow(26.0f, 12.0f, new LGColor(0f, 0.02f, 0.08f, 0.38f));

            using (ui.RootWindow(RootDropletWindow, _dropletX, _dropletY, springDrag: true))
            {
                using (ui.Writer.Node(
                    IdFloatingDroplet,
                    LGInteractiveFlags.BlockMouse | LGInteractiveFlags.Clickable | LGInteractiveFlags.Draggable,
                    Flex.Column().Width(dropW).Height(dropH).Justify(LGJustify.FlexEnd).AlignItems(LGAlign.Center).Padding(12.0f),
                    in dropVis,
                    LGNodeAnimFlags.SpringLayout))
                {
                    ui.Text("水滴透镜 (Q弹拖动 / 轻点变形)", size: 12.5f, weight: LGFontWeight.SemiBold, align: LGTextAlign.Center);
                }
            }
        }
    }

    private void BuildTitleHeader(UIContext ui)
    {
        var c = ui.Theme.Colors;
        var headerHi = (ui.Host.GetNodeState(IdHeaderDragZone) & (LGNodeState.DirectHover | LGNodeState.Active)) != 0;
        var r = ui.Theme.Radii.WindowRadius - 2.0f;
        var botR = _collapseVisibility < 0.08f ? r : 0.0f;

        var headerVis = Visual.Solid(
                new LGColor(1f, 1f, 1f, headerHi ? 0.14f : 0.07f),
                new LGColor(1f, 1f, 1f, 0.01f),
                radius: r)
            .WithRadii(r, r, botR, botR);

        using (ui.Writer.Node(
            IdHeaderDragZone,
            LGInteractiveFlags.BlockMouse | LGInteractiveFlags.Draggable,
            Flex.Row().Height(56.0f).Shrink(0f).Justify(LGJustify.SpaceBetween).AlignItems(LGAlign.Center).Padding(18.0f, 0.0f),
            in headerVis))
        {
            using (ui.Row(gap: 12.0f))
            {
                var pulse = 0.65f + 0.35f * MathF.Sin(_breathTime * 3.2f);
                var dotVis = Visual.Solid(c.AccentTop, c.AccentBottom, 6.0f, 1.2f, new LGColor(1f, 1f, 1f, 0.92f))
                    .WithShadow(12.0f * pulse, 0.0f, c.AccentGlow.WithAlpha(0.80f * pulse));
                ui.Writer.Leaf(0, LGInteractiveFlags.None, Flex.Size(12.0f, 12.0f).Shrink(0f), in dotVis);

                using (ui.Column(gap: 1.0f))
                {
                    using (ui.Row(gap: 8.0f))
                    {
                        ui.Heading("LIQUID GLASS ENGINE", size: 15.0f);
                        ui.Badge("Phase 4 终极版");
                    }
                    ui.MutedText("DirectWrite 原生中文图集  |  C++ 胡克弹簧 Q 弹拖拽  |  JSON 主题热重载", size: 12.0f);
                }
            }

            using (ui.Row(gap: 8.0f))
            {
                if (ui.IconButton(IdBtnReset, "R", new LGColor(1.00f, 0.78f, 0.28f, 0.85f), 23.0f))
                    ResetLayoutAndParams();

                if (ui.IconButton(IdBtnCollapse, _isCollapsed ? "+" : "-", new LGColor(0.30f, 0.80f, 1.00f, 0.85f), 23.0f))
                    _isCollapsed = !_isCollapsed;

                if (ui.IconButton(IdBtnClose, "×", new LGColor(1.00f, 0.36f, 0.44f, 0.85f), 23.0f))
                {
                    IsVisible = false;
                    _onUserHideRequested?.Invoke();
                }
            }
        }
    }

    // ========================================================================
    // 页签 1：Yoga Flexbox + C++ SpringLayout 自动重排弹簧实验室
    // ========================================================================
    private void BuildTabFlexboxSpringLab(UIContext ui)
    {
        using (ui.GlassCard(0, Flex.Column().Padding(14.0f, 12.0f).Gap(10.0f)))
        {
            ui.Slider(IdSliderWinWidth, "响应式窗口宽 Width", ref _windowWidth, 500.0f, 760.0f, $"{_windowWidth:F0} px",
                isSelfStretchingContainerWidth: true, currentContainerWidth: _windowWidth);

            ui.Slider(IdSliderFlexGap, "容器元素间距 Gap", ref _sandboxGap, 4.0f, 28.0f, $"{_sandboxGap:F1} px");

            using (ui.FlexBox(Flex.Row().Wrap().Gap(6.0f).Margin(0f, 2f, 0f, 0f)))
            {
                if (ui.SpringButton(IdFlexBtnDir, _sandboxDir == LGFlexDirection.Row ? "主轴: Row 横排" : "主轴: Column 竖排", GlassButtonVariant.Primary))
                    _sandboxDir = _sandboxDir == LGFlexDirection.Row ? LGFlexDirection.Column : LGFlexDirection.Row;

                if (ui.SpringButton(IdFlexBtnJustify, $"主轴对齐: {_sandboxJustify}"))
                    _sandboxJustify = (LGJustify)(((int)_sandboxJustify + 1) % 6);

                if (ui.SpringButton(IdFlexBtnAlign, $"交叉轴: {_sandboxAlign}"))
                {
                    _sandboxAlign = _sandboxAlign switch
                    {
                        LGAlign.Center => LGAlign.Stretch,
                        LGAlign.Stretch => LGAlign.FlexStart,
                        LGAlign.FlexStart => LGAlign.FlexEnd,
                        _ => LGAlign.Center,
                    };
                }

                if (ui.SpringButton(IdFlexBtnAddItem, "+ 新增卡片", GlassButtonVariant.Success))
                    _sandboxCardCount = Math.Min(8, _sandboxCardCount + 1);

                if (ui.SpringButton(IdFlexBtnRemItem, "- 移除", GlassButtonVariant.Danger))
                    _sandboxCardCount = Math.Max(2, _sandboxCardCount - 1);
            }
        }

        // 下方沙盒内所有子节点同时开启 SpringLayout | SpringScale | SpringOpacity：
        // 切换 Row/Column 或增删节点时，所有琉璃卡片在 C++ 端自动带 Q 弹物理轨迹飞向新的 Yoga 排版坐标！
        using (ui.GlassCard(
            IdSandboxContainer,
            Flex.Base(_sandboxDir)
                .Wrap(_sandboxDir == LGFlexDirection.Row ? LGWrap.Wrap : LGWrap.NoWrap)
                .Justify(_sandboxJustify)
                .AlignItems(_sandboxAlign)
                .Padding(14.0f)
                .Gap(_sandboxGap)
                .MinHeight(124.0f),
            interactiveHover: true,
            accentTint: true))
        {
            ReadOnlySpan<float> widths  = [98f, 118f, 90f, 128f, 106f, 114f, 94f, 122f];
            ReadOnlySpan<float> heights = [42f, 56f, 38f, 50f, 44f, 58f, 40f, 48f];

            for (var i = 0; i < _sandboxCardCount; i++)
            {
                var itemId = IdSandboxItemBase + (uint)i;
                if (ui.WasClicked(itemId))
                    _selectedSandboxCard = (_selectedSandboxCard == i) ? -1 : i;

                var selected = _selectedSandboxCard == i;
                var c = ui.Theme.Colors;
                var hovered = (ui.Host.GetNodeState(itemId) & LGNodeState.DirectHover) != 0;

                var itemOpt = LGGlassOptics.CreatePreset(blur: 0.14f, refraction: 26f, bevel: 16f, dispersion: 0.24f, specular: 1.50f);
                var itemVis = Visual.Glass(
                        selected ? c.SecondaryTop.WithAlpha(0.54f) : c.AccentTop.WithAlpha(hovered ? 0.40f : 0.24f),
                        selected ? c.SecondaryBottom.WithAlpha(0.62f) : c.AccentBottom.WithAlpha(hovered ? 0.48f : 0.30f),
                        radius: 14.0f,
                        in itemOpt,
                        border: (selected || hovered) ? 1.6f : 1.1f,
                        borderColor: new LGColor(1f, 1f, 1f, (selected || hovered) ? 0.95f : 0.55f))
                    .WithShadow(selected ? 12f : 6f, 3f, selected ? c.SecondaryTop.WithAlpha(0.45f) : new LGColor(0f, 0f, 0f, 0.25f));

                var itemLayout = Flex.Row().Shrink(0f).Center().Padding(10f, 6f);
                if (_sandboxDir == LGFlexDirection.Row)
                {
                    itemLayout = itemLayout.Width(widths[i]);
                    itemLayout = _sandboxAlign != LGAlign.Stretch
                        ? itemLayout.Height(heights[i])
                        : itemLayout.MinHeight(heights[i]);
                }
                else
                {
                    if (_sandboxAlign != LGAlign.Stretch)
                        itemLayout = itemLayout.Width(widths[i] + 64f);
                    itemLayout = itemLayout.Height(36f);
                }

                using (ui.Writer.Node(
                    itemId,
                    LGInteractiveFlags.BlockMouse | LGInteractiveFlags.Clickable | LGInteractiveFlags.Hoverable,
                    in itemLayout,
                    in itemVis,
                    LGNodeAnimFlags.SpringLayout | LGNodeAnimFlags.SpringScale | LGNodeAnimFlags.SpringOpacity))
                {
                    ui.Text($"琉璃节点 #{i + 1}", size: 13.0f, weight: LGFontWeight.SemiBold, align: LGTextAlign.Center);
                }
            }
        }
    }

    // ========================================================================
    // 页签 2：声明式前端组件展台 (FFXIV 贤者战术面板)
    // ========================================================================
    private void BuildTabFfxivComponentShowcase(UIContext ui)
    {
        var c = ui.Theme.Colors;

        using (ui.GlassCard(0, Flex.Column().Padding(18f, 16f).Gap(14f), interactiveHover: true))
        {
            using (ui.Row(justify: LGJustify.SpaceBetween))
            {
                using (ui.Row(gap: 12f))
                {
                    var badgeOpt = LGGlassOptics.CreatePreset(blur: 0.10f, refraction: 28f, bevel: 18f, dispersion: 0.25f, specular: 1.60f);
                    var badgeVis = Visual.Glass(c.AccentTop.WithAlpha(0.56f), c.AccentBottom.WithAlpha(0.66f), 15f, in badgeOpt, 1.5f, new LGColor(1f, 1f, 1f, 0.92f))
                        .WithShadow(14f, 0f, c.AccentGlow);

                    using (ui.Writer.Node(0, LGInteractiveFlags.None, Flex.Size(46f, 46f).Shrink(0f).Center(), in badgeVis))
                    {
                        ui.Text("SGE", size: 15.0f, weight: LGFontWeight.SemiBold, align: LGTextAlign.Center);
                    }

                    using (ui.Column(gap: 2f))
                    {
                        using (ui.Row(gap: 8f))
                        {
                            ui.Heading("贤者 · 声明式战术组件展台", size: 15.0f);
                            ui.Badge("UI.GlassCard");
                        }
                        ui.MutedText("右侧蛇胆晶石支持 Q 弹按压缩放；下方进度条由 SpringLayout 驱动", size: 12.0f);
                    }
                }

                // 3 枚 Q 弹蛇胆以太晶石
                using (ui.Row(gap: 8f))
                {
                    var orbOpt = LGGlassOptics.CreatePreset(blur: 0.08f, refraction: 20f, bevel: 10f, dispersion: 0.22f, specular: 1.55f);
                    for (var i = 0; i < 3; i++)
                    {
                        var orbId = IdOrbBase + (uint)i;
                        if (ui.WasClicked(orbId))
                            _aetherOrbs[i] = !_aetherOrbs[i];

                        var charged = _aetherOrbs[i];
                        var pulse = charged ? (0.75f + 0.25f * MathF.Sin(_hudAnimTime * 3.5f + i * 1.1f)) : 0.0f;
                        var orbVis = Visual.Glass(
                                charged ? c.SecondaryTop.WithAlpha(0.72f) : new LGColor(1f, 1f, 1f, 0.08f),
                                charged ? c.SecondaryBottom.WithAlpha(0.80f) : new LGColor(0.02f, 0.04f, 0.08f, 0.22f),
                                radius: 10.0f,
                                in orbOpt,
                                border: 1.3f,
                                borderColor: new LGColor(1f, 1f, 1f, charged ? 0.94f : 0.35f))
                            .WithShadow(charged ? 13f * pulse : 0f, 0f, c.SecondaryTop.WithAlpha(0.60f * pulse));

                        ui.Writer.Leaf(
                            orbId,
                            LGInteractiveFlags.BlockMouse | LGInteractiveFlags.Clickable | LGInteractiveFlags.Hoverable,
                            Flex.Size(38f, 20f).Shrink(0f),
                            in orbVis,
                            LGNodeAnimFlags.SpringScale);
                    }
                }
            }

            var hpRatio = Math.Clamp(0.78f + 0.10f * MathF.Sin(_hudAnimTime * 1.5f) + _shieldBonus * 0.22f, 0.05f, 1.0f);
            var mpRatio = 0.66f + 0.24f * MathF.Cos(_hudAnimTime * 0.95f);

            using (ui.Row(gap: 14f, align: LGAlign.Stretch))
            {
                using (ui.FlexBox(Flex.Column().Flex1().Gap(5f)))
                {
                    ui.Text($"HP  {(int)(82400 * hpRatio):N0} / 82,400", size: 13.0f, color: c.TextSecondary);
                    ui.ProgressBar(IdGaugeHp, hpRatio, height: 13f, fillTop: c.SecondaryTop, fillBottom: c.SecondaryBottom, springSmooth: true);
                }

                using (ui.FlexBox(Flex.Column().Flex1().Gap(5f)))
                {
                    ui.Text($"MP  {(int)(10000 * mpRatio):N0} / 10,000", size: 13.0f, color: c.TextSecondary);
                    ui.ProgressBar(IdGaugeMp, mpRatio, height: 13f, fillTop: c.AccentTop, fillBottom: c.AccentBottom);
                }
            }

            var castRatio = (_hudAnimTime * 0.42f) % 1.0f;
            using (ui.Column(gap: 5f))
            {
                using (ui.Row(justify: LGJustify.SpaceBetween))
                {
                    ui.Text("咏唱中：发炎 III (Dosis III)", size: 13.5f, weight: LGFontWeight.SemiBold);
                    ui.Text($"{castRatio * 2.5f:F2}s / 2.50s", size: 13.0f, color: c.TextSecondary);
                }
                ui.ProgressBar(IdGaugeCast, castRatio, height: 15f,
                    fillTop: new LGColor(1.00f, 0.80f, 0.32f, 0.88f),
                    fillBottom: new LGColor(0.94f, 0.50f, 0.16f, 0.92f));
            }
        }

        // 下方组件交互栏：SpringButton + ToggleSwitch
        using (ui.Row(gap: 12f, align: LGAlign.Stretch))
        {
            using (ui.GlassCard(0, Flex.Row().Flex1().Justify(LGJustify.SpaceBetween).AlignItems(LGAlign.Center).Padding(14f, 11f)))
            {
                using (ui.Column(gap: 2f))
                {
                    ui.Text("UI.SpringButton 弹性护盾", size: 13.5f, weight: LGFontWeight.SemiBold);
                    ui.MutedText("悬停放大 + 按下蓄力 + Q弹爆发", size: 12.0f);
                }
                if (ui.SpringButton(IdBtnBurstHeal, "整体论护盾 +HP", GlassButtonVariant.Success))
                {
                    _shieldBonus = 1.0f;
                }
            }

            using (ui.GlassCard(0, Flex.Row().Flex1().Justify(LGJustify.SpaceBetween).AlignItems(LGAlign.Center).Padding(14f, 11f)))
            {
                using (ui.Column(gap: 2f))
                {
                    ui.Text("UI.ToggleSwitch 动态读条", size: 13.5f, weight: LGFontWeight.SemiBold);
                    ui.MutedText("圆珠由 C++ 胡克弹簧驱动", size: 12.0f);
                }
                ui.ToggleSwitch(IdSwitchAnimateHud, ref _animateHud);
            }
        }
    }

    // ========================================================================
    // 页签 3：嵌套容器 DOM 风格事件冒泡监视器
    // ========================================================================
    private void BuildTabEventBubbling(UIContext ui)
    {
        var c = ui.Theme.Colors;

        using (ui.GlassCard(
            IdBubbleOuter,
            Flex.Column().Padding(16.0f).Gap(12.0f),
            interactiveHover: true,
            extraFlags: LGInteractiveFlags.BlockMouse | LGInteractiveFlags.Clickable))
        {
            using (ui.Row(justify: LGJustify.SpaceBetween))
            {
                ui.Text("L1 外层琉璃容器 (#3100 · 可接收冒泡点击)", size: 13.5f, weight: LGFontWeight.SemiBold);
                ui.Badge($"累计触发：{_outerBubbleClicks} 次", c.AccentTop);
            }

            using (ui.GlassCard(
                IdBubbleMiddle,
                Flex.Column().Padding(14.0f).Gap(12.0f),
                interactiveHover: true,
                accentTint: true,
                extraFlags: LGInteractiveFlags.BlockMouse | LGInteractiveFlags.Clickable))
            {
                using (ui.Row(justify: LGJustify.SpaceBetween))
                {
                    ui.Text("L2 中层战术子卡 (#3200 · 继续向 L1 冒泡)", size: 13.5f, weight: LGFontWeight.SemiBold);
                    ui.Badge($"累计触发：{_middleBubbleClicks} 次", c.SecondaryTop);
                }

                using (ui.Row(gap: 10.0f, align: LGAlign.Stretch))
                {
                    ui.SpringButton(
                        IdBubbleAllowBtn,
                        $"L3 允许冒泡 ↑ ({_allowBtnClicks} 次 -> L2/L1 同步+1)",
                        GlassButtonVariant.Success,
                        customLayout: Flex.Row().Flex1().Padding(12f, 12f).Center(),
                        stopPropagation: false);

                    ui.SpringButton(
                        IdBubbleStopBtn,
                        $"L3 StopPropagation ({_stopBtnClicks} 次 -> 截断传播)",
                        GlassButtonVariant.Danger,
                        customLayout: Flex.Row().Flex1().Padding(12f, 12f).Center(),
                        stopPropagation: true);
                }
            }
        }

        using (ui.GlassCard(0, Flex.Column().Padding(14f, 10f).Gap(6f)))
        {
            using (ui.Row(justify: LGJustify.SpaceBetween))
            {
                ui.Text(_lastHoverChain, size: 12.5f, color: c.TextWarning);
                if (ui.SpringButton(IdBubbleResetBtn, "清零计数", GlassButtonVariant.Ghost, fontSize: 12.5f))
                {
                    _outerBubbleClicks = 0;
                    _middleBubbleClicks = 0;
                    _allowBtnClicks = 0;
                    _stopBtnClicks = 0;
                    _lastBubbleTrace = "计数器已清零：请点击嵌套容器内任意层级观察事件冒泡路径";
                }
            }
            ui.Text($"最近点击冒泡栈：{_lastBubbleTrace}", size: 12.5f, wrap: true);
        }
    }

    // ========================================================================
    // 页签 4：液态光学、Q 弹物理阻尼调节与 JSON 主题热重载中心
    // ========================================================================
    private void BuildTabOpticsAndJsonTheme(UIContext ui)
    {
        var theme = ui.Theme;
        var o = theme.Optics;
        var s = theme.Springs;

        // 1. 4 套一键光学预设按钮 (全部带 Q 弹 SpringButton 手感)
        string[] presetNames = ["iOS 26 水晶", "visionOS 磨砂", "纯净水滴镜", "黑曜深冰晶"];
        using (ui.Row(gap: 8.0f))
        {
            for (var i = 0; i < 4; i++)
            {
                var pid = IdPresetBase + (uint)i;
                var variant = _materialPreset == i ? GlassButtonVariant.Primary : GlassButtonVariant.Default;
                if (ui.SpringButton(pid, presetNames[i], variant, customLayout: Flex.Row().Flex1().Height(34f).Center()))
                {
                    ApplyMaterialPreset(i);
                }
            }
        }

        // 2. 光学折射 + 窗口拖拽 Q 弹物理手感实时调参卡
        using (ui.GlassCard(0, Flex.Column().Padding(15f, 12f).Gap(10f)))
        {
            var blur = o.BlurAmount;
            if (ui.Slider(IdSliderBlur, "背景磨砂度 Frost", ref blur, 0.0f, 1.0f, $"{blur * 100f:F0}%"))
            {
                o.BlurAmount = blur;
                _materialPreset = -1;
            }

            var bend = o.RefractionStrength;
            if (ui.Slider(IdSliderRefraction, "边缘折射曲率 Bend", ref bend, 0.0f, 56.0f, $"{bend:F1} px"))
            {
                o.RefractionStrength = bend;
                _materialPreset = -1;
            }

            var prism = o.ChromaticDispersion;
            if (ui.Slider(IdSliderDispersion, "棱镜色散光谱 Prism", ref prism, 0.0f, 0.45f, $"{prism:F2}"))
            {
                o.ChromaticDispersion = prism;
                _materialPreset = -1;
            }

            // 窗口拖拽 Q 弹阻尼比调节：越小越 Q 弹果冻回弹 (0.35)，1.00 为无过冲临界阻尼
            var zeta = s.WindowDragZeta;
            if (ui.Slider(IdSliderBounceZeta, "窗口拖拽阻尼 Zeta", ref zeta, 0.34f, 1.00f, $"{zeta:F2} Q弹"))
            {
                s.WindowDragZeta = zeta;
            }

            var omega = s.WindowDragOmega;
            if (ui.Slider(IdSliderDragSpeed, "弹簧刚度响应 Omega", ref omega, 14.0f, 42.0f, $"{omega:F0} rad/s"))
            {
                s.WindowDragOmega = omega;
            }
        }

        // 3. 本地系统字体族即时切换 + JSON 主题热重载验证栏
        using (ui.GlassCard(0, Flex.Column().Padding(14f, 10f).Gap(8f), accentTint: true))
        {
            using (ui.Row(justify: LGJustify.SpaceBetween))
            {
                using (ui.Row(gap: 6f))
                {
                    ui.Text("本地系统字体：", size: 13.0f, weight: LGFontWeight.SemiBold);
                    if (ui.SpringButton(IdFontYaHei, "微软雅黑 UI",
                        theme.FontFamily.Contains("YaHei", StringComparison.OrdinalIgnoreCase) ? GlassButtonVariant.Primary : GlassButtonVariant.Default, fontSize: 12.5f))
                        theme.FontFamily = "Microsoft YaHei UI";

                    if (ui.SpringButton(IdFontDengXian, "等线 DengXian",
                        theme.FontFamily.Contains("DengXian", StringComparison.OrdinalIgnoreCase) ? GlassButtonVariant.Primary : GlassButtonVariant.Default, fontSize: 12.5f))
                        theme.FontFamily = "DengXian";

                    if (ui.SpringButton(IdFontSimHei, "黑体 SimHei",
                        theme.FontFamily.Contains("SimHei", StringComparison.OrdinalIgnoreCase) ? GlassButtonVariant.Primary : GlassButtonVariant.Default, fontSize: 12.5f))
                        theme.FontFamily = "SimHei";
                }

                using (ui.Row(gap: 8f))
                {
                    ui.Text("水滴透镜", size: 12.5f);
                    ui.ToggleSwitch(IdSwitchDroplet, ref _showFloatingDroplet);
                }
            }

            using (ui.Row(justify: LGJustify.SpaceBetween))
            {
                ui.MutedText($"JSON 热重载状态：{ui.ThemeManager.LastReloadEvent}", size: 12.0f);

                using (ui.Row(gap: 6f))
                {
                    if (ui.SpringButton(IdBtnSaveJson, "写盘并验证热重载", GlassButtonVariant.Success, fontSize: 12.5f))
                        ui.ThemeManager.SaveActiveThemeToDisk();

                    if (ui.SpringButton(IdBtnOpenJsonDir, "打开 JSON 目录", GlassButtonVariant.Default, fontSize: 12.5f))
                        ui.ThemeManager.OpenActiveThemeInExplorer();
                }
            }
        }
    }

    // ========================================================================
    // 页签 5：全链路 4 阶段架构遥测矩阵
    // ========================================================================
    private void BuildTabFullTelemetry(UIContext ui)
    {
        var res = ui.Host.LastFrameResult;
        var c = ui.Theme.Colors;

        using (ui.Row(gap: 12.0f, align: LGAlign.Stretch))
        {
            EmitBentoMetric(ui, false,
                "跨语言扁平指令流 (Command Buffer)",
                $"1 P/Invoke  ({ui.Host.LastCommandCount} Cmds / {ui.Host.LastCommandBufferBytes / 1024.0f:F1} KB)");

            EmitBentoMetric(ui, false,
                "DirectWrite 中文图集 & 胡克弹簧",
                $"{res.GlyphCount} 汉字实例  |  {res.ActiveSpringCount} 活跃物理弹簧");
        }

        using (ui.Row(gap: 12.0f, align: LGAlign.Stretch))
        {
            EmitBentoMetric(ui, res.WantsCaptureMouse != 0,
                "SDF 防穿透与 DOM 冒泡路由器",
                res.WantsCaptureMouse != 0
                    ? $"● 已精确拦截穿透  (Hover=#{res.HoveredElementId})"
                    : "○ 正常透传至游戏世界");

            EmitBentoMetric(ui, false,
                "DirectX 11 全管线渲染批次",
                $"Blur={res.BlurPassCount} Pass | UI={res.DrawCallCount} DrawCalls (玻璃+汉字)");
        }

        using (ui.GlassCard(0, Flex.Column().Padding(16f, 12f).Gap(8f), accentTint: true))
        {
            using (ui.Row(justify: LGJustify.SpaceBetween))
            {
                ui.Heading("四阶段全栈研发路线图已完成 [100%]", size: 14.5f);
                ui.Badge("0 ImGui 绘制依赖", c.SecondaryTop);
            }
            ui.MutedText("DX11 状态无损守护 + Dual-Kawase 液态玻璃折射 + Meta Yoga Flexbox 指令流 + DirectWrite 中文图集 + 胡克物理弹簧 + JSON 主题热重载", size: 12.0f, wrap: true);
            ui.ProgressBar(0, 1.0f, height: 12f, fillTop: c.SecondaryTop, fillBottom: c.SecondaryBottom);
        }
    }

    private static void EmitBentoMetric(UIContext ui, bool highlight, string label, string value)
    {
        var c = ui.Theme.Colors;
        using (ui.GlassCard(0, Flex.Column().Flex1().Padding(14f, 11f).Gap(5f), accentTint: highlight))
        {
            ui.MutedText(label, size: 12.0f);
            ui.Text(value, size: 13.5f, color: highlight ? c.TextSuccess : c.TextPrimary, weight: LGFontWeight.SemiBold);
        }
    }

    private static void BuildFooterThemeBar(UIContext ui)
    {
        var tm = ui.ThemeManager;
        var themes = tm.Themes;

        using (ui.GlassCard(0, Flex.Row().Justify(LGJustify.SpaceBetween).AlignItems(LGAlign.Center).Padding(16f, 9f)))
        {
            using (ui.Row(gap: 12.0f))
            {
                ui.Text($"当前 JSON 主题：{tm.Current.Name}", size: 13.5f, weight: LGFontWeight.SemiBold);

                using (ui.Row(gap: 10.0f))
                {
                    for (var i = 0; i < themes.Count; i++)
                    {
                        var swatchId = IdThemeBase + (uint)i;
                        if (ui.WasClicked(swatchId))
                            tm.SelectTheme(i);

                        var selected = tm.ActiveIndex == i;
                        var hovered = (ui.Host.GetNodeState(swatchId) & LGNodeState.DirectHover) != 0;
                        var tc = themes[i].Colors;

                        var swVis = Visual.Solid(
                                tc.AccentTop,
                                tc.AccentBottom,
                                radius: 11.0f,
                                border: selected ? 2.4f : (hovered ? 1.6f : 1.1f),
                                borderColor: new LGColor(1f, 1f, 1f, selected ? 1.0f : 0.45f))
                            .WithShadow(selected ? 10f : 0f, 0f, tc.AccentGlow);

                        ui.Writer.Leaf(
                            swatchId,
                            LGInteractiveFlags.BlockMouse | LGInteractiveFlags.Clickable | LGInteractiveFlags.Hoverable,
                            Flex.Size(22f, 22f).Shrink(0f),
                            in swVis,
                            LGNodeAnimFlags.SpringScale);
                    }
                }
            }

            ui.Badge($"字体: {tm.Current.FontFamily}");
        }
    }
}
