using System;
using System.IO;
using System.Reflection;
using System.Runtime.InteropServices;

namespace Dalamud.LiquidGlass.Interop;

internal static unsafe partial class NativeMethods
{
    private static nint s_loadedHandle;
    private static string? s_loadedShadowPath;
    private static string? s_pluginDirectory;
    private static bool s_resolverRegistered;
    private static readonly object s_syncRoot = new();

    public static void ConfigureSearchDirectory(string? pluginDirectory)
    {
        lock (s_syncRoot)
        {
            s_pluginDirectory = pluginDirectory;
            if (!s_resolverRegistered)
            {
                NativeLibrary.SetDllImportResolver(typeof(NativeMethods).Assembly, ResolveLibrary);
                s_resolverRegistered = true;
            }
        }
    }

    public static bool TryPreload(out string errorDetail)
    {
        lock (s_syncRoot)
        {
            if (s_loadedHandle != 0)
            {
                errorDetail = string.Empty;
                return true;
            }

            if (string.IsNullOrWhiteSpace(s_pluginDirectory))
            {
                errorDetail = "Plugin directory was not configured before preloading LiquidGlassEngine.dll.";
                return false;
            }

            var sourceDll = Path.Combine(s_pluginDirectory, LiquidGlassConstants.NativeDllName);
            if (!File.Exists(sourceDll))
            {
                errorDetail = $"Native DLL not found at '{sourceDll}'. Please build LiquidGlassEngine.dll via build.ps1.";
                return false;
            }

            // 采用与卫月 C# 插件一致的 Shadow-Copy 机制：
            // 将原生 DLL 拷贝至插件子目录 .native_shadow 下独立实例加载，永不锁死编译输出目录的 LiquidGlassEngine.dll，
            // 支持游戏运行期间随时执行 build.ps1 无感热重载 C++ 与 HLSL 着色器！
            var shadowDir = Path.Combine(s_pluginDirectory, ".native_shadow");
            Directory.CreateDirectory(shadowDir);
            CleanupStaleShadows(shadowDir);

            var shadowDll = Path.Combine(shadowDir, $"LiquidGlassEngine_{Environment.TickCount64}_{Guid.NewGuid():N}.dll");
            File.Copy(sourceDll, shadowDll, overwrite: true);

            if (NativeLibrary.TryLoad(shadowDll, out s_loadedHandle))
            {
                s_loadedShadowPath = shadowDll;
                errorDetail = string.Empty;
                return true;
            }

            errorDetail = $"Shadow copy created at '{shadowDll}', but NativeLibrary.TryLoad failed.";
            return false;
        }
    }

    public static void UnloadIfLoaded()
    {
        lock (s_syncRoot)
        {
            if (s_loadedHandle != 0)
            {
                NativeLibrary.Free(s_loadedHandle);
                s_loadedHandle = 0;
            }

            if (!string.IsNullOrEmpty(s_loadedShadowPath))
            {
                try { File.Delete(s_loadedShadowPath); } catch { /* 待下次 GC 释放后由 CleanupStaleShadows 清理 */ }
                s_loadedShadowPath = null;
            }

            if (!string.IsNullOrWhiteSpace(s_pluginDirectory))
            {
                var shadowDir = Path.Combine(s_pluginDirectory, ".native_shadow");
                CleanupStaleShadows(shadowDir);
            }
        }
    }

    private static void CleanupStaleShadows(string shadowDir)
    {
        if (!Directory.Exists(shadowDir))
            return;

        foreach (var file in Directory.GetFiles(shadowDir, "*.dll"))
        {
            try { File.Delete(file); } catch { /* 仍被待回收 ALC 占用的旧副本忽略，下次自动清理 */ }
        }
    }

    private static nint ResolveLibrary(string libraryName, Assembly assembly, DllImportSearchPath? searchPath)
    {
        if (!string.Equals(libraryName, LiquidGlassConstants.NativeDllName, StringComparison.OrdinalIgnoreCase))
            return 0;

        if (s_loadedHandle != 0)
            return s_loadedHandle;

        return TryPreload(out _) ? s_loadedHandle : 0;
    }

    [LibraryImport(LiquidGlassConstants.NativeDllName, EntryPoint = "LG_Initialize")]
    [UnmanagedCallConv(CallConvs = [typeof(System.Runtime.CompilerServices.CallConvCdecl)])]
    public static partial LGResult LG_Initialize(in LGInitDesc desc);

    [LibraryImport(LiquidGlassConstants.NativeDllName, EntryPoint = "LG_Shutdown")]
    [UnmanagedCallConv(CallConvs = [typeof(System.Runtime.CompilerServices.CallConvCdecl)])]
    public static partial void LG_Shutdown();

    [LibraryImport(LiquidGlassConstants.NativeDllName, EntryPoint = "LG_OnBeforeResize")]
    [UnmanagedCallConv(CallConvs = [typeof(System.Runtime.CompilerServices.CallConvCdecl)])]
    public static partial void LG_OnBeforeResize();

    [LibraryImport(LiquidGlassConstants.NativeDllName, EntryPoint = "LG_SetFontFamily", StringMarshalling = StringMarshalling.Utf16)]
    [UnmanagedCallConv(CallConvs = [typeof(System.Runtime.CompilerServices.CallConvCdecl)])]
    public static partial LGResult LG_SetFontFamily(string familyNameUtf16);

    [LibraryImport(LiquidGlassConstants.NativeDllName, EntryPoint = "LG_SetGlobalBlurRadius")]
    [UnmanagedCallConv(CallConvs = [typeof(System.Runtime.CompilerServices.CallConvCdecl)])]
    public static partial void LG_SetGlobalBlurRadius(float radiusMultiplier);

    [LibraryImport(LiquidGlassConstants.NativeDllName, EntryPoint = "LG_BeginFrame")]
    [UnmanagedCallConv(CallConvs = [typeof(System.Runtime.CompilerServices.CallConvCdecl)])]
    public static partial void LG_BeginFrame(in LGInputState input);

    [LibraryImport(LiquidGlassConstants.NativeDllName, EntryPoint = "LG_SubmitSdfRect")]
    [UnmanagedCallConv(CallConvs = [typeof(System.Runtime.CompilerServices.CallConvCdecl)])]
    public static partial void LG_SubmitSdfRect(in LGSdfRectPrimitive primitive);

    [LibraryImport(LiquidGlassConstants.NativeDllName, EntryPoint = "LG_SubmitGlassRect")]
    [UnmanagedCallConv(CallConvs = [typeof(System.Runtime.CompilerServices.CallConvCdecl)])]
    public static partial void LG_SubmitGlassRect(in LGGlassRectPrimitive primitive);

    [LibraryImport(LiquidGlassConstants.NativeDllName, EntryPoint = "LG_EndFrame")]
    [UnmanagedCallConv(CallConvs = [typeof(System.Runtime.CompilerServices.CallConvCdecl)])]
    public static partial LGResult LG_EndFrame(out LGFrameResult outResult);

    [LibraryImport(LiquidGlassConstants.NativeDllName, EntryPoint = "LG_ExecuteCommandBuffer")]
    [UnmanagedCallConv(CallConvs = [typeof(System.Runtime.CompilerServices.CallConvCdecl)])]
    public static partial LGResult LG_ExecuteCommandBuffer(
        LGInputState* input,
        byte* commandBuffer,
        uint commandBufferBytes,
        LGEventRecord* outEvents,
        uint maxEvents,
        LGComputedNodeLayout* outLayouts,
        uint maxLayouts,
        LGFrameResult* outResult);

    [LibraryImport(LiquidGlassConstants.NativeDllName, EntryPoint = "LG_IsInitialized")]
    [UnmanagedCallConv(CallConvs = [typeof(System.Runtime.CompilerServices.CallConvCdecl)])]
    public static partial int LG_IsInitialized();

    [LibraryImport(LiquidGlassConstants.NativeDllName, EntryPoint = "LG_GetLastError")]
    [UnmanagedCallConv(CallConvs = [typeof(System.Runtime.CompilerServices.CallConvCdecl)])]
    private static partial nint LG_GetLastErrorPtr();

    public static string GetLastNativeError()
    {
        var ptr = LG_GetLastErrorPtr();
        return ptr == 0 ? string.Empty : (Marshal.PtrToStringUTF8(ptr) ?? string.Empty);
    }
}
