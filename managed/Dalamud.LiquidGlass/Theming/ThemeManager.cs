using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Text.Json;
using System.Threading;
using Dalamud.LiquidGlass.Interop;
using Dalamud.Plugin.Services;

namespace Dalamud.LiquidGlass.Theming;

/// <summary>
/// 支持 FileSystemWatcher 实时磁盘热重载的主题样式管理器：
/// 外部编辑器修改 themes/*.json 并按下 Ctrl+S 后，自动在下一渲染帧原子切换配色、光学折射、字体族与弹簧阻尼。
/// </summary>
public sealed class ThemeManager : IDisposable
{
    private readonly string _themesDir;
    private readonly IPluginLog _log;
    private readonly List<ThemeConfig> _themes = new(8);
    private readonly FileSystemWatcher _watcher;
    private readonly object _reloadLock = new();

    private int _activeIndex;
    private string? _pendingReloadFile;
    private long _pendingReloadDueTicks;
    private string _appliedFontFamily = string.Empty;

    public int HotReloadCount { get; private set; }
    public string LastReloadEvent { get; private set; } = "已就绪 (监听 themes/*.json 保存事件)";
    public string ThemesDirectory => _themesDir;
    public IReadOnlyList<ThemeConfig> Themes => _themes;
    public int ActiveIndex => _activeIndex;
    public ThemeConfig Current => _themes[_activeIndex];
    public string ActiveJsonFilePath => Path.Combine(_themesDir, $"{Current.Id}.json");

    public event Action<ThemeConfig>? ThemeHotReloaded;

    public ThemeManager(string configDirectory, IPluginLog log)
    {
        _log = log;
        _themesDir = Path.Combine(configDirectory, "themes");
        Directory.CreateDirectory(_themesDir);

        SeedAndLoadBuiltInThemes();

        _watcher = new FileSystemWatcher(_themesDir, "*.json")
        {
            NotifyFilter = NotifyFilters.LastWrite | NotifyFilters.FileName | NotifyFilters.Size,
            IncludeSubdirectories = false,
            EnableRaisingEvents = true,
        };
        _watcher.Changed += OnThemeFileTouched;
        _watcher.Created += OnThemeFileTouched;
        _watcher.Renamed += OnThemeFileTouched;
    }

    private void SeedAndLoadBuiltInThemes()
    {
        _themes.Clear();
        var presets = ThemeConfig.CreateBuiltInPresets();

        foreach (var preset in presets)
        {
            var path = Path.Combine(_themesDir, $"{preset.Id}.json");
            if (!File.Exists(path))
            {
                try
                {
                    File.WriteAllText(path, JsonSerializer.Serialize(preset, ThemeJsonContext.Options));
                }
                catch (Exception ex)
                {
                    _log.Warning($"[LiquidGlass] Failed to write default theme '{path}': {ex.Message}");
                }
            }

            if (TryReadThemeFile(path, out var loaded) && loaded != null)
            {
                _themes.Add(loaded);
            }
            else
            {
                _themes.Add(preset);
            }
        }
    }

    public void SelectTheme(int index)
    {
        if (index < 0 || index >= _themes.Count)
            return;

        _activeIndex = index;
    }

    private void OnThemeFileTouched(object sender, FileSystemEventArgs e)
    {
        lock (_reloadLock)
        {
            _pendingReloadFile = e.FullPath;
            // 80ms 防抖等待编辑器完成写盘刷入
            _pendingReloadDueTicks = Environment.TickCount64 + 80;
        }
    }

    /// <summary>在每帧渲染入口安全轮询并应用热重载（保证在主渲染线程无锁竞争切换）。</summary>
    public void PollHotReloadOnRenderThread(LiquidGlassHost host)
    {
        string? fileToReload = null;
        lock (_reloadLock)
        {
            if (_pendingReloadFile != null && Environment.TickCount64 >= _pendingReloadDueTicks)
            {
                fileToReload = _pendingReloadFile;
                _pendingReloadFile = null;
            }
        }

        if (fileToReload != null && File.Exists(fileToReload))
        {
            if (TryReadThemeFile(fileToReload, out var reloaded) && reloaded != null)
            {
                var fileId = Path.GetFileNameWithoutExtension(fileToReload);
                if (string.IsNullOrWhiteSpace(reloaded.Id))
                    reloaded.Id = fileId;

                var existingIdx = _themes.FindIndex(t => string.Equals(t.Id, reloaded.Id, StringComparison.OrdinalIgnoreCase) ||
                                                         string.Equals(t.Id, fileId, StringComparison.OrdinalIgnoreCase));
                if (existingIdx >= 0)
                {
                    _themes[existingIdx] = reloaded;
                }
                else
                {
                    _themes.Add(reloaded);
                    existingIdx = _themes.Count - 1;
                }

                _activeIndex = existingIdx;
                HotReloadCount++;
                LastReloadEvent = $"#{HotReloadCount} 已热重载 {Path.GetFileName(fileToReload)} ({DateTime.Now:HH:mm:ss})";
                _log.Information($"[LiquidGlass] Hot-reloaded theme JSON: {fileToReload}");
                ThemeHotReloaded?.Invoke(reloaded);
            }
        }

        // 若主题声明的本地系统字体族变化，自动通知 C++ DirectWrite 图集切换字体
        var desiredFont = Current.FontFamily;
        if (host.IsEngineReady &&
            !string.IsNullOrWhiteSpace(desiredFont) &&
            !string.Equals(_appliedFontFamily, desiredFont, StringComparison.Ordinal))
        {
            host.SetFontFamily(desiredFont);
            _appliedFontFamily = desiredFont;
        }
    }

    /// <summary>将当前运行时调整的光学/弹簧属性写回当前激活的 JSON 文件（同时可验证磁盘 FileSystemWatcher 热重载闭环）。</summary>
    public void SaveActiveThemeToDisk()
    {
        try
        {
            var path = ActiveJsonFilePath;
            var json = JsonSerializer.Serialize(Current, ThemeJsonContext.Options);
            File.WriteAllText(path, json);
        }
        catch (Exception ex)
        {
            _log.Error($"[LiquidGlass] Failed to save active theme JSON: {ex.Message}");
        }
    }

    public void OpenActiveThemeInExplorer()
    {
        try
        {
            Process.Start(new ProcessStartInfo
            {
                FileName = "explorer.exe",
                Arguments = $"/select,\"{ActiveJsonFilePath}\"",
                UseShellExecute = true,
            });
        }
        catch (Exception ex)
        {
            _log.Warning($"[LiquidGlass] Could not open Explorer: {ex.Message}");
        }
    }

    private bool TryReadThemeFile(string path, out ThemeConfig? config)
    {
        config = null;
        for (var attempt = 0; attempt < 3; attempt++)
        {
            try
            {
                using var fs = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.ReadWrite);
                config = JsonSerializer.Deserialize<ThemeConfig>(fs, ThemeJsonContext.Options);
                return config != null;
            }
            catch (IOException)
            {
                Thread.Sleep(15);
            }
            catch (JsonException ex)
            {
                LastReloadEvent = $"JSON 语法错误已安全忽略: {ex.Message}";
                _log.Warning($"[LiquidGlass] Theme JSON syntax error in '{path}': {ex.Message}");
                return false;
            }
        }
        return false;
    }

    public void Dispose()
    {
        _watcher.EnableRaisingEvents = false;
        _watcher.Dispose();
    }
}
