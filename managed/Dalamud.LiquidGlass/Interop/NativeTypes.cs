using System;
using System.Globalization;
using System.Runtime.InteropServices;

namespace Dalamud.LiquidGlass.Interop;

public static class LiquidGlassConstants
{
    public const uint AbiVersion = 0x00040000u;
    public const uint CommandBufferMagic = 0x4C474342u; // 'LGCB'
    public const string NativeDllName = "LiquidGlassEngine.dll";
}

public enum LGResult : int
{
    Ok                   = 0,
    ErrInvalidArg        = -1,
    ErrAbiMismatch       = -2,
    ErrDeviceQuery       = -3,
    ErrShaderCompile     = -4,
    ErrResourceCreation  = -5,
    ErrNotInitialized    = -6,
    ErrMalformedCmdBuf   = -7,
    ErrInternalException = -99,
}

[Flags]
public enum LGInteractiveFlags : uint
{
    None            = 0u,
    BlockMouse      = 1u << 0,
    Clickable       = 1u << 1,
    Draggable       = 1u << 2,
    Hoverable       = 1u << 3,
    StopPropagation = 1u << 4,
    ClipChildren    = 1u << 5,
}

[Flags]
public enum LGRootFlags : ushort
{
    None       = 0,
    SpringDrag = 1 << 0, // 开启根窗口拖拽 Q 弹胡克弹簧跟随与急停果冻回弹
}

[Flags]
public enum LGNodeAnimFlags : ushort
{
    None          = 0,
    SpringScale   = 1 << 0, // 悬停放大 + 按下微缩 + 释放 Q 弹回弹
    SpringLayout  = 1 << 1, // Flexbox 排版重排弹簧平滑过渡
    SpringOpacity = 1 << 2, // 首次挂载柔和渐显
}

[StructLayout(LayoutKind.Sequential, Pack = 8)]
public struct LGVec4
{
    public float X;
    public float Y;
    public float Z;
    public float W;

    public LGVec4(float uniform)
    {
        X = uniform;
        Y = uniform;
        Z = uniform;
        W = uniform;
    }

    public LGVec4(float topLeft, float topRight, float bottomRight, float bottomLeft)
    {
        X = topLeft;
        Y = topRight;
        Z = bottomRight;
        W = bottomLeft;
    }
}

[StructLayout(LayoutKind.Sequential, Pack = 8)]
public struct LGColor
{
    public float R;
    public float G;
    public float B;
    public float A;

    public LGColor(float r, float g, float b, float a = 1.0f)
    {
        R = r;
        G = g;
        B = b;
        A = a;
    }

    public readonly LGColor WithAlpha(float alpha) => new(R, G, B, Math.Clamp(alpha, 0.0f, 1.0f));

    public static LGColor FromHex(ReadOnlySpan<char> hex, float fallbackAlpha = 1.0f)
    {
        var s = hex.Trim();
        if (!s.IsEmpty && s[0] == '#')
            s = s[1..];

        if (s.Length == 6 &&
            uint.TryParse(s, NumberStyles.HexNumber, CultureInfo.InvariantCulture, out var rgb))
        {
            return new LGColor(
                ((rgb >> 16) & 0xFF) / 255.0f,
                ((rgb >> 8) & 0xFF) / 255.0f,
                (rgb & 0xFF) / 255.0f,
                fallbackAlpha);
        }

        if (s.Length == 8 &&
            uint.TryParse(s, NumberStyles.HexNumber, CultureInfo.InvariantCulture, out var rgba))
        {
            return new LGColor(
                ((rgba >> 24) & 0xFF) / 255.0f,
                ((rgba >> 16) & 0xFF) / 255.0f,
                ((rgba >> 8) & 0xFF) / 255.0f,
                (rgba & 0xFF) / 255.0f);
        }

        return new LGColor(1f, 1f, 1f, fallbackAlpha);
    }

    public readonly string ToHex()
    {
        var r = (byte)Math.Clamp((int)MathF.Round(R * 255.0f), 0, 255);
        var g = (byte)Math.Clamp((int)MathF.Round(G * 255.0f), 0, 255);
        var b = (byte)Math.Clamp((int)MathF.Round(B * 255.0f), 0, 255);
        var a = (byte)Math.Clamp((int)MathF.Round(A * 255.0f), 0, 255);
        return $"#{r:X2}{g:X2}{b:X2}{a:X2}";
    }
}

[StructLayout(LayoutKind.Sequential, Pack = 8)]
public struct LGInitDesc
{
    public nint D3D11Device;
    public nint DxgiSwapChain;
    public nint GameWindowHwnd;
    public uint AbiVersion;
    public uint Flags;
}

[StructLayout(LayoutKind.Sequential, Pack = 8)]
public unsafe struct LGInputState
{
    public float DisplayWidth;
    public float DisplayHeight;
    public float DeltaTime;
    public float MouseX;
    public float MouseY;
    public float MouseWheel;
    public float MouseWheelH;
    public fixed byte MouseDown[5];
    public fixed byte MouseClicked[5];
    public fixed byte MouseReleased[5];
    public byte ExternalMouseCaptured;
    public byte ExternalKeyboardCaptured;
    public fixed byte Reserved[3];
}

[StructLayout(LayoutKind.Sequential, Pack = 8)]
public unsafe struct LGSdfRectPrimitive
{
    public uint ElementId;
    public LGInteractiveFlags InteractiveFlags;
    public float X;
    public float Y;
    public float Width;
    public float Height;
    public float BorderThickness;
    public float ShadowSoftness;
    public float ShadowOffsetX;
    public float ShadowOffsetY;
    public fixed float Pad0[2];
    public LGVec4 CornerRadii;
    public LGColor FillColorTop;
    public LGColor FillColorBottom;
    public LGColor BorderColor;
    public LGColor ShadowColor;
}

[StructLayout(LayoutKind.Sequential, Pack = 8)]
public struct LGGlassOptics
{
    public float GlassOpacity;
    public float BlurAmount;
    public float RefractionStrength;
    public float BevelWidth;
    public float ChromaticDispersion;
    public float SpecularIntensity;
    public float Vibrancy;
    public float NoiseIntensity;

    public static LGGlassOptics CreatePreset(
        float blur = 0.55f,
        float refraction = 26.0f,
        float bevel = 26.0f,
        float dispersion = 0.18f,
        float specular = 1.25f,
        float vibrancy = 1.22f,
        float noise = 0.016f) => new()
    {
        GlassOpacity = 1.0f,
        BlurAmount = blur,
        RefractionStrength = refraction,
        BevelWidth = bevel,
        ChromaticDispersion = dispersion,
        SpecularIntensity = specular,
        Vibrancy = vibrancy,
        NoiseIntensity = noise,
    };
}

[StructLayout(LayoutKind.Sequential, Pack = 8)]
public struct LGGlassRectPrimitive
{
    public LGSdfRectPrimitive Sdf;
    public LGGlassOptics Optics;
}

[StructLayout(LayoutKind.Sequential, Pack = 8)]
public unsafe struct LGFrameResult
{
    public byte WantsCaptureMouse;
    public byte WantsCaptureKeyboard;
    public fixed byte Pad0[2];
    public uint HoveredElementId;
    public uint ActiveElementId;
    public uint ClickedElementId;
    public float DragDeltaX;
    public float DragDeltaY;
    public uint DrawCallCount;
    public uint PrimitiveCount;
    public uint BlurPassCount;
    public uint LayoutNodeCount;
    public uint EventCount;
    public uint ComputedLayoutCount;
    public uint GlyphCount;
    public uint ActiveSpringCount;
}

public static unsafe class AbiLayoutValidator
{
    public static void ThrowIfMismatch()
    {
        if (IntPtr.Size != 8)
            throw new PlatformNotSupportedException("Dalamud.LiquidGlass strictly requires an x64 runtime.");

        VerifySize<LGVec4>(16);
        VerifySize<LGColor>(16);
        VerifySize<LGInitDesc>(32);
        VerifySize<LGInputState>(48);
        VerifySize<LGSdfRectPrimitive>(128);
        VerifySize<LGGlassOptics>(32);
        VerifySize<LGGlassRectPrimitive>(160);
        VerifySize<LGFlexStyle>(112);
        VerifySize<LGVisualStyle>(144);
        VerifySize<LGCommandBufferHeader>(16);
        VerifySize<LGCmdHeader>(8);
        VerifySize<LGCmdBeginRoot>(32);
        VerifySize<LGCmdBeginNode>(272);
        VerifySize<LGCmdSetGlobalBlur>(16);
        VerifySize<LGCmdSetSpringConfig>(32);
        VerifySize<LGCmdText>(40);
        VerifySize<LGEventRecord>(32);
        VerifySize<LGComputedNodeLayout>(24);
        VerifySize<LGFrameResult>(56);
    }

    private static void VerifySize<T>(int expectedBytes) where T : unmanaged
    {
        var actual = sizeof(T);
        if (actual != expectedBytes)
        {
            throw new InvalidOperationException(
                $"ABI struct layout mismatch for {typeof(T).Name}: expected {expectedBytes} bytes, got {actual} bytes.");
        }
    }
}
