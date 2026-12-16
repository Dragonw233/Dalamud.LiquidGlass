using System;
using System.Collections.Generic;
using Dalamud.Bindings.ImGui;
using Dalamud.LiquidGlass.Protocol;
using Dalamud.Plugin;
using Dalamud.Plugin.Services;
using FFXIVClientStructs.FFXIV.Client.Graphics.Kernel;

namespace Dalamud.LiquidGlass.Interop;

public sealed unsafe class LiquidGlassHost : IDisposable
{
    private readonly IDalamudPluginInterface _pluginInterface;
    private readonly IPluginLog _log;

    private bool _nativeDllAvailable;
    private bool _nativeLoadAttempted;
    private bool _engineInitialized;
    private bool _initFailedPermanently;
    private bool _disposed;

    private LGFrameResult _lastFrameResult;

    // 阶段 3：指令缓冲区 / 事件 / 布局回写常驻缓冲 (初始化时一次分配，渲染循环零 GC)
    public const int MaxEvents = 256;
    public const int MaxLayouts = 4096;

    private readonly CommandWriter _writer = new();
    private readonly LGEventRecord[] _events = new LGEventRecord[MaxEvents];
    private readonly LGComputedNodeLayout[] _layouts = new LGComputedNodeLayout[MaxLayouts];
    private readonly Dictionary<uint, LGComputedNodeLayout> _layoutById = new(512);
    private int _eventCount;

    /// <summary>本帧 (最近一次 ExecuteFrame) 产生的全部冒泡事件。</summary>
    public ReadOnlySpan<LGEventRecord> Events => new(_events, 0, _eventCount);

    /// <summary>按节点 ID 查询 Yoga 计算后的屏幕矩形与交互状态。构建阶段读取到的是上一帧结果。</summary>
    public bool TryGetLayout(uint nodeId, out LGComputedNodeLayout layout) => _layoutById.TryGetValue(nodeId, out layout);

    public LGNodeState GetNodeState(uint nodeId) =>
        _layoutById.TryGetValue(nodeId, out var l) ? l.StateFlags : LGNodeState.None;

    public int LastCommandBufferBytes { get; private set; }
    public uint LastCommandCount { get; private set; }

    public LGFrameResult LastFrameResult => _lastFrameResult;
    public bool IsEngineReady => _engineInitialized;

    public LiquidGlassHost(IDalamudPluginInterface pluginInterface, IPluginLog log)
    {
        _pluginInterface = pluginInterface;
        _log = log;

        AbiLayoutValidator.ThrowIfMismatch();

        var pluginDir = _pluginInterface.AssemblyLocation.DirectoryName;
        NativeMethods.ConfigureSearchDirectory(pluginDir);

        _pluginInterface.UiBuilder.ResizeBuffers += OnResizeBuffers;
    }

    private void OnResizeBuffers()
    {
        if (_disposed || !_engineInitialized)
            return;

        NativeMethods.LG_OnBeforeResize();
    }

    private bool EnsureInitializedOnRenderThread()
    {
        if (_engineInitialized)
            return true;

        if (_initFailedPermanently)
            return false;

        if (!_nativeLoadAttempted)
        {
            _nativeLoadAttempted = true;
            if (!NativeMethods.TryPreload(out var loadError))
            {
                _initFailedPermanently = true;
                _log.Error($"[LiquidGlass] {loadError}");
                return false;
            }
            _nativeDllAvailable = true;
        }

        if (!_nativeDllAvailable)
            return false;

        var deviceHandle = _pluginInterface.UiBuilder.DeviceHandle;
        if (deviceHandle == 0)
            return false;

        nint swapChainPtr = 0;
        var kernelDevice = Device.Instance();
        if (kernelDevice != null && kernelDevice->SwapChain != null && kernelDevice->SwapChain->DXGISwapChain != null)
        {
            swapChainPtr = (nint)kernelDevice->SwapChain->DXGISwapChain;
        }

        var initDesc = new LGInitDesc
        {
            D3D11Device = deviceHandle,
            DxgiSwapChain = swapChainPtr,
            GameWindowHwnd = _pluginInterface.UiBuilder.WindowHandlePtr,
            AbiVersion = LiquidGlassConstants.AbiVersion,
            Flags = 0u,
        };

        var result = NativeMethods.LG_Initialize(in initDesc);
        if (result != LGResult.Ok)
        {
            _initFailedPermanently = true;
            var nativeErr = NativeMethods.GetLastNativeError();
            _log.Error($"[LiquidGlass] LG_Initialize failed with {result}: {nativeErr}");
            return false;
        }

        _engineInitialized = true;
        _log.Information($"[LiquidGlass] Phase 2 LiquidGlass DX11 Engine initialized (Device=0x{deviceHandle:X}, SwapChain=0x{swapChainPtr:X}).");
        return true;
    }

    public void SetGlobalBlurRadius(float radiusMultiplier)
    {
        if (_engineInitialized)
        {
            NativeMethods.LG_SetGlobalBlurRadius(radiusMultiplier);
        }
    }

    public bool SetFontFamily(string familyName)
    {
        if (!_engineInitialized || string.IsNullOrWhiteSpace(familyName))
            return false;

        return NativeMethods.LG_SetFontFamily(familyName) == LGResult.Ok;
    }

    public void RenderFrame(Action<LiquidGlassHost> buildPrimitives)
    {
        if (!TryBuildInput(out var input))
            return;

        NativeMethods.LG_BeginFrame(in input);

        buildPrimitives(this);

        var endRes = NativeMethods.LG_EndFrame(out _lastFrameResult);
        if (endRes != LGResult.Ok)
        {
            _log.Error($"[LiquidGlass] LG_EndFrame error ({endRes}): {NativeMethods.GetLastNativeError()}");
            return;
        }

        ApplyInputCapture();
    }

    /// <summary>
    /// 阶段 3 主入口：声明式构建整棵 Flexbox UI 树到扁平指令缓冲区，
    /// 仅一次 P/Invoke 即完成 Yoga 排版 + 命中测试 + 事件冒泡 + 背景模糊 + 液态玻璃合批渲染。
    /// </summary>
    public void ExecuteFrame(Action<CommandWriter> buildTree)
    {
        _eventCount = 0;

        if (!TryBuildInput(out var input))
            return;

        _writer.Reset();
        buildTree(_writer);
        var bytes = _writer.Finish();

        LGResult res;
        LGFrameResult frame;
        fixed (byte* pCmd = bytes)
        fixed (LGEventRecord* pEvents = _events)
        fixed (LGComputedNodeLayout* pLayouts = _layouts)
        {
            res = NativeMethods.LG_ExecuteCommandBuffer(
                &input,
                pCmd,
                (uint)bytes.Length,
                pEvents,
                MaxEvents,
                pLayouts,
                MaxLayouts,
                &frame);
        }

        LastCommandBufferBytes = bytes.Length;
        LastCommandCount = _writer.CommandCount;

        if (res != LGResult.Ok)
        {
            _log.Error($"[LiquidGlass] LG_ExecuteCommandBuffer error ({res}): {NativeMethods.GetLastNativeError()}");
            return;
        }

        _lastFrameResult = frame;
        _eventCount = (int)Math.Min(frame.EventCount, (uint)MaxEvents);

        _layoutById.Clear();
        var layoutCount = (int)Math.Min(frame.ComputedLayoutCount, (uint)MaxLayouts);
        for (var i = 0; i < layoutCount; i++)
        {
            _layoutById[_layouts[i].NodeId] = _layouts[i];
        }

        ApplyInputCapture();
    }

    private bool TryBuildInput(out LGInputState input)
    {
        input = default;

        if (_disposed)
            return false;

        if (!_pluginInterface.UiBuilder.ShouldModifyUi)
            return false;

        if (!EnsureInitializedOnRenderThread())
            return false;

        var io = ImGui.GetIO();
        var displaySize = io.DisplaySize;
        if (displaySize.X <= 1.0f || displaySize.Y <= 1.0f)
            return false;

        var otherImGuiOwnsMouse =
            ImGui.IsWindowHovered(ImGuiHoveredFlags.AnyWindow) ||
            ImGui.IsAnyItemActive();

        input = new LGInputState
        {
            DisplayWidth = displaySize.X,
            DisplayHeight = displaySize.Y,
            DeltaTime = io.DeltaTime,
            MouseX = io.MousePos.X,
            MouseY = io.MousePos.Y,
            MouseWheel = io.MouseWheel,
            MouseWheelH = io.MouseWheelH,
            ExternalMouseCaptured = otherImGuiOwnsMouse ? (byte)1 : (byte)0,
            ExternalKeyboardCaptured = io.WantCaptureKeyboard ? (byte)1 : (byte)0,
        };

        var mouseDown = io.MouseDown;
        var mouseClicked = io.MouseClicked;
        var mouseReleased = io.MouseReleased;
        var buttonCount = Math.Min(5, mouseDown.Length);

        for (var i = 0; i < buttonCount; i++)
        {
            input.MouseDown[i] = mouseDown[i] ? (byte)1 : (byte)0;
            input.MouseClicked[i] = mouseClicked[i] ? (byte)1 : (byte)0;
            input.MouseReleased[i] = mouseReleased[i] ? (byte)1 : (byte)0;
        }

        return true;
    }

    private void ApplyInputCapture()
    {
        var io = ImGui.GetIO();
        if (_lastFrameResult.WantsCaptureMouse != 0)
        {
            io.WantCaptureMouse = true;
            ImGui.SetNextFrameWantCaptureMouse(true);
        }

        if (_lastFrameResult.WantsCaptureKeyboard != 0)
        {
            io.WantCaptureKeyboard = true;
            ImGui.SetNextFrameWantCaptureKeyboard(true);
        }
    }

    public void SubmitSdfRect(in LGSdfRectPrimitive primitive)
    {
        if (_engineInitialized)
        {
            NativeMethods.LG_SubmitSdfRect(in primitive);
        }
    }

    public void SubmitGlassRect(in LGGlassRectPrimitive primitive)
    {
        if (_engineInitialized)
        {
            NativeMethods.LG_SubmitGlassRect(in primitive);
        }
    }

    public void Dispose()
    {
        if (_disposed)
            return;

        _disposed = true;
        _pluginInterface.UiBuilder.ResizeBuffers -= OnResizeBuffers;

        if (_engineInitialized)
        {
            NativeMethods.LG_Shutdown();
            _engineInitialized = false;
        }

        NativeMethods.UnloadIfLoaded();
    }
}
