using System;
using System.IO;
using Dalamud.Game.Command;
using Dalamud.IoC;
using Dalamud.LiquidGlass.Interop;
using Dalamud.LiquidGlass.Showcase;
using Dalamud.LiquidGlass.Theming;
using Dalamud.Plugin;
using Dalamud.Plugin.Services;

namespace Dalamud.LiquidGlass;

/// <summary>
/// 阶段 4 完整版卫月插件主入口：
/// 整合底层 C++20 DirectX 11 (LiquidGlass + Yoga + SpringSystem + DirectWrite 中文图集) 与 C# 声明式组件库及 JSON 主题热重载系统。
/// </summary>
public sealed class Plugin : IDalamudPlugin
{
    private const string CommandName = "/lg";

    [PluginService]
    internal static IDalamudPluginInterface PluginInterface { get; private set; } = null!;

    [PluginService]
    internal static ICommandManager CommandManager { get; private set; } = null!;

    [PluginService]
    internal static IChatGui ChatGui { get; private set; } = null!;

    [PluginService]
    internal static IPluginLog Log { get; private set; } = null!;

    private readonly LiquidGlassHost _host;
    private readonly ThemeManager _themeManager;
    private readonly LiquidGlassStudioDashboard _dashboard;

    public Plugin()
    {
        _host = new LiquidGlassHost(PluginInterface, Log);

        var configDir = PluginInterface.GetPluginConfigDirectory();
        Directory.CreateDirectory(configDir);
        _themeManager = new ThemeManager(configDir, Log);

        _dashboard = new LiquidGlassStudioDashboard(
            _host,
            _themeManager,
            onUserHideRequested: () => ChatGui.Print("[LiquidGlass] 液态玻璃工作台已隐藏，输入 /lg 可重新唤出。"));

        CommandManager.AddHandler(CommandName, new CommandInfo(OnCommand)
        {
            HelpMessage = "切换 LiquidGlass 引擎工作台显示 (/lg reset 重置位置与参数 | /lg theme 打开 JSON 主题目录)",
        });

        PluginInterface.UiBuilder.Draw += OnDraw;
        PluginInterface.UiBuilder.OpenMainUi += OnToggleUi;
        PluginInterface.UiBuilder.OpenConfigUi += OnToggleUi;

        Log.Information($"[LiquidGlass] Phase 4 Complete Engine loaded. Themes watched at: {_themeManager.ThemesDirectory}");
    }

    private void OnToggleUi() => _dashboard.IsVisible = !_dashboard.IsVisible;

    private void OnCommand(string command, string args)
    {
        var trimmed = args.Trim();
        if (string.Equals(trimmed, "reset", StringComparison.OrdinalIgnoreCase))
        {
            _dashboard.ResetLayoutAndParams();
            ChatGui.Print("[LiquidGlass] 已重置工作台位置、Q 弹物理阻尼及光学参数。");
            return;
        }

        if (string.Equals(trimmed, "theme", StringComparison.OrdinalIgnoreCase))
        {
            _themeManager.OpenActiveThemeInExplorer();
            ChatGui.Print($"[LiquidGlass] 已打开 JSON 主题热重载目录：{_themeManager.ThemesDirectory}");
            return;
        }

        _dashboard.IsVisible = !_dashboard.IsVisible;
        ChatGui.Print($"[LiquidGlass] 液态玻璃工作台已{(_dashboard.IsVisible ? "显示" : "隐藏")}。");
    }

    private void OnDraw()
    {
        _dashboard.UpdateAndRender();
    }

    public void Dispose()
    {
        PluginInterface.UiBuilder.Draw -= OnDraw;
        PluginInterface.UiBuilder.OpenMainUi -= OnToggleUi;
        PluginInterface.UiBuilder.OpenConfigUi -= OnToggleUi;
        CommandManager.RemoveHandler(CommandName);

        _themeManager.Dispose();
        _host.Dispose();
    }
}
